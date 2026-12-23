#include "frontier/webgpu/webgpu_device.h"

#include <webgpu/webgpu_cpp.h>

#include <algorithm>
#include <cstring>
#include <utility>
#include <vector>

namespace frontier::rhi {

namespace {

constexpr std::uint32_t kUniformRingBytes = 256U * 1024U;
constexpr std::uint64_t kTimestampBytes = 2 * sizeof(std::uint64_t);

std::string ToString(wgpu::StringView view) {
    return std::string(std::string_view(view));
}

wgpu::StringView View(std::string_view text) {
    return {text.data(), text.size()};
}

Error MakeError(ErrorCode code, std::string message, std::string_view resource = {}) {
    return {.code = code,
            .subsystem = "webgpu",
            .message = std::move(message),
            .recoverability = Recoverability::Recoverable,
            .resource = std::string(resource),
            .context = {}};
}

/// Everything an asynchronous WebGPU callback may touch. Callbacks hold it by shared_ptr, so they
/// stay valid after the device object is gone; `abandoned` tells them to do nothing.
struct SharedState {
    explicit SharedState(Logger& log) : logger(&log) {}

    void Fail(DeviceState newState, Error error) {
        state = newState;
        lastError = std::move(error);
    }
    void ReportError(Error error) {
        ++errorCount;
        logger->Write(LogLevel::Error, error.subsystem, error.message,
                      {{"code", frontier::ToString(error.code)}, {"resource", error.resource}});
        lastError = std::move(error);
    }

    Logger* logger;
    bool abandoned{false};
    DeviceState state{DeviceState::Pending};
    Error lastError;
    std::uint32_t errorCount{0};
    DeviceInfo info;
    wgpu::Adapter adapter;
    wgpu::Device device;
    double gpuFrameMs{-1.0};
    bool readbackBusy{false};
};

void RequestDevice(const std::shared_ptr<SharedState>& state) {
    wgpu::AdapterInfo adapterInfo;
    state->adapter.GetInfo(&adapterInfo);
    state->info.backend = "webgpu";
    state->info.vendor = ToString(adapterInfo.vendor);
    state->info.architecture = ToString(adapterInfo.architecture);
    state->info.description = ToString(adapterInfo.description);

    wgpu::DeviceDescriptor descriptor;
    descriptor.label = "frontier-device";
    const wgpu::FeatureName timestamp = wgpu::FeatureName::TimestampQuery;
    if (state->adapter.HasFeature(timestamp)) {
        descriptor.requiredFeatureCount = 1;
        descriptor.requiredFeatures = &timestamp;
        state->info.gpuTiming = true;
    }
    descriptor.SetDeviceLostCallback(
        wgpu::CallbackMode::AllowSpontaneous,
        [state](const wgpu::Device&, wgpu::DeviceLostReason, wgpu::StringView message) {
            if (!state->abandoned && state->state != DeviceState::Failed) {
                state->Fail(DeviceState::Lost,
                            MakeError(ErrorCode::GpuDeviceLost, ToString(message)));
            }
        });
    descriptor.SetUncapturedErrorCallback(
        [](const wgpu::Device&, wgpu::ErrorType type, wgpu::StringView message, SharedState* raw) {
            if (!raw->abandoned) {
                const bool memory = type == wgpu::ErrorType::OutOfMemory;
                raw->ReportError(MakeError(
                    memory ? ErrorCode::OutOfMemory : ErrorCode::GpuValidation, ToString(message)));
            }
        },
        state.get());

    state->adapter.RequestDevice(
        &descriptor, wgpu::CallbackMode::AllowSpontaneous,
        [state](wgpu::RequestDeviceStatus status, wgpu::Device device, wgpu::StringView message) {
            if (state->abandoned) {
                return;
            }
            if (status != wgpu::RequestDeviceStatus::Success) {
                state->Fail(DeviceState::Failed,
                            MakeError(ErrorCode::GpuDeviceRequestFailed, ToString(message)));
                return;
            }
            wgpu::Limits limits;
            device.GetLimits(&limits);
            state->info.maxTextureDimension2D = limits.maxTextureDimension2D;
            state->device = std::move(device);
            state->state = DeviceState::Ready;
        });
}

wgpu::VertexFormat Convert(VertexFormat format) {
    switch (format) {
    case VertexFormat::Float32x2: return wgpu::VertexFormat::Float32x2;
    case VertexFormat::Float32x3: return wgpu::VertexFormat::Float32x3;
    case VertexFormat::Float32x4: return wgpu::VertexFormat::Float32x4;
    }
    return wgpu::VertexFormat::Float32x3;
}

class WebGpuDevice final : public IDevice {
public:
    WebGpuDevice(Logger& logger, std::string canvasSelector)
        : state_(std::make_shared<SharedState>(logger)),
          canvasSelector_(std::move(canvasSelector)) {
        instance_ = wgpu::CreateInstance();
        wgpu::RequestAdapterOptions options;
        options.powerPreference = wgpu::PowerPreference::HighPerformance;
        instance_.RequestAdapter(
            &options, wgpu::CallbackMode::AllowSpontaneous,
            [state = state_](wgpu::RequestAdapterStatus status, wgpu::Adapter adapter,
                             wgpu::StringView message) {
                if (state->abandoned) {
                    return;
                }
                if (status != wgpu::RequestAdapterStatus::Success) {
                    state->Fail(DeviceState::Failed,
                                MakeError(ErrorCode::GpuUnavailable, ToString(message)));
                    return;
                }
                state->adapter = std::move(adapter);
                RequestDevice(state);
            });
    }

    ~WebGpuDevice() override {
        state_->abandoned = true;
        if (configured_) {
            surface_.Unconfigure();
        }
        if (state_->device) {
            state_->device.Destroy();
        }
        state_->device = nullptr;
        state_->adapter = nullptr;
    }

    [[nodiscard]] DeviceState GetState() const noexcept override { return state_->state; }
    [[nodiscard]] const Error& LastError() const noexcept override { return state_->lastError; }
    [[nodiscard]] std::uint32_t ErrorCount() const noexcept override { return state_->errorCount; }
    [[nodiscard]] const DeviceInfo& Info() const noexcept override { return state_->info; }
    [[nodiscard]] double LastGpuFrameMs() const noexcept override { return state_->gpuFrameMs; }

    [[nodiscard]] Result<BufferHandle> CreateBuffer(const BufferDesc& desc) override {
        if (desc.data.empty() || desc.data.size() % 4 != 0) {
            return std::unexpected(MakeError(ErrorCode::InvalidArgument,
                                             "buffer size must be a non-zero multiple of 4",
                                             desc.label));
        }
        const wgpu::BufferUsage usage = desc.usage == BufferUsage::Vertex
                                            ? wgpu::BufferUsage::Vertex
                                            : wgpu::BufferUsage::Index;
        const wgpu::Buffer buffer =
            MakeBuffer(desc.label, usage | wgpu::BufferUsage::CopyDst, desc.data.size());
        if (!buffer) {
            return std::unexpected(
                MakeError(ErrorCode::GpuResourceCreation, "buffer creation failed", desc.label));
        }
        Gpu().GetQueue().WriteBuffer(buffer, 0, desc.data.data(), desc.data.size());
        return buffers_.Insert(buffer);
    }

    [[nodiscard]] Result<TextureHandle> CreateTexture(const TextureDesc& desc) override {
        if (desc.extent.width == 0 || desc.extent.height == 0) {
            return std::unexpected(
                MakeError(ErrorCode::InvalidArgument, "texture extent is empty", desc.label));
        }
        const bool depth = desc.format == TextureFormat::Depth24Plus;
        wgpu::TextureDescriptor descriptor;
        descriptor.label = View(desc.label);
        descriptor.size = {desc.extent.width, desc.extent.height, 1};
        descriptor.format =
            depth ? wgpu::TextureFormat::Depth24Plus : wgpu::TextureFormat::RGBA8Unorm;
        descriptor.usage = depth ? wgpu::TextureUsage::RenderAttachment
                                 : wgpu::TextureUsage::TextureBinding | wgpu::TextureUsage::CopyDst;
        const wgpu::Texture texture = Gpu().CreateTexture(&descriptor);
        if (!texture) {
            return std::unexpected(
                MakeError(ErrorCode::GpuResourceCreation, "texture creation failed", desc.label));
        }
        return textures_.Insert({texture, texture.CreateView()});
    }

    [[nodiscard]] Result<PipelineHandle> CreatePipeline(const PipelineDesc& desc) override;

    void Destroy(BufferHandle handle) override {
        if (const wgpu::Buffer* buffer = buffers_.Get(handle)) {
            buffer->Destroy();
            buffers_.Remove(handle);
        }
    }
    void Destroy(TextureHandle handle) override {
        if (const Texture* texture = textures_.Get(handle)) {
            texture->texture.Destroy();
            textures_.Remove(handle);
        }
    }
    void Destroy(PipelineHandle handle) override { pipelines_.Remove(handle); }

    [[nodiscard]] Result<void> ConfigureSurface(SurfaceExtent extent) override {
        if (extent.width == 0 || extent.height == 0) {
            return std::unexpected(
                MakeError(ErrorCode::InvalidArgument, "surface extent is empty"));
        }
        wgpu::SurfaceConfiguration configuration;
        configuration.device = Gpu();
        configuration.format = SurfaceFormat();
        configuration.width = extent.width;
        configuration.height = extent.height;
        configuration.alphaMode = wgpu::CompositeAlphaMode::Opaque;
        Surface().Configure(&configuration);
        configured_ = true;
        return {};
    }

    [[nodiscard]] Result<void> BeginFrame(const PassDesc& pass) override;
    [[nodiscard]] Result<void> DrawIndexed(const DrawDesc& draw) override;
    void EndFrame() override;

    void SimulateLoss() override {
        if (state_->device) {
            state_->device.Destroy();
        }
    }

private:
    struct Texture {
        wgpu::Texture texture;
        wgpu::TextureView view;
    };
    struct Pipeline {
        wgpu::RenderPipeline pipeline;
        wgpu::BindGroup uniforms;
        std::uint32_t uniformSize{0};
    };

    [[nodiscard]] const wgpu::Device& Gpu() const { return state_->device; }

    [[nodiscard]] wgpu::Buffer MakeBuffer(std::string_view label, wgpu::BufferUsage usage,
                                          std::uint64_t size) const {
        wgpu::BufferDescriptor descriptor;
        descriptor.label = View(label);
        descriptor.usage = usage;
        descriptor.size = size;
        return Gpu().CreateBuffer(&descriptor);
    }

    /// Created on first use, once an adapter exists: Firefox has no WebGPU canvas context before
    /// that when WebGPU is switched off or blocked, and we want a readable error in that case.
    const wgpu::Surface& Surface() {
        if (!surface_) {
            wgpu::EmscriptenSurfaceSourceCanvasHTMLSelector canvas;
            canvas.selector = View(canvasSelector_);
            wgpu::SurfaceDescriptor descriptor;
            descriptor.nextInChain = &canvas;
            surface_ = instance_.CreateSurface(&descriptor);
        }
        return surface_;
    }

    wgpu::TextureFormat SurfaceFormat() {
        if (surfaceFormat_ == wgpu::TextureFormat::Undefined) {
            wgpu::SurfaceCapabilities capabilities;
            Surface().GetCapabilities(state_->adapter, &capabilities);
            surfaceFormat_ = capabilities.formatCount > 0 ? capabilities.formats[0]
                                                          : wgpu::TextureFormat::BGRA8Unorm;
        }
        return surfaceFormat_;
    }

    void CreateFrameResources();
    void ReadTimestamps();

    std::shared_ptr<SharedState> state_;
    std::string canvasSelector_;
    wgpu::Instance instance_;
    wgpu::Surface surface_;
    wgpu::TextureFormat surfaceFormat_{wgpu::TextureFormat::Undefined};
    bool configured_{false};

    HandlePool<wgpu::Buffer, BufferTag> buffers_;
    HandlePool<Texture, TextureTag> textures_;
    HandlePool<Pipeline, PipelineTag> pipelines_;

    wgpu::Buffer uniformRing_;
    std::uint32_t uniformAlignment_{256};
    std::vector<std::byte> uniformStaging_;

    wgpu::QuerySet timestamps_;
    wgpu::Buffer timestampResolve_;
    wgpu::Buffer timestampReadback_;
    bool measuring_{false};

    wgpu::CommandEncoder encoder_;
    wgpu::RenderPassEncoder pass_;
};

void WebGpuDevice::CreateFrameResources() {
    if (uniformRing_) {
        return;
    }
    wgpu::Limits limits;
    Gpu().GetLimits(&limits);
    uniformAlignment_ = limits.minUniformBufferOffsetAlignment;
    uniformRing_ = MakeBuffer(
        "uniform-ring", wgpu::BufferUsage::Uniform | wgpu::BufferUsage::CopyDst, kUniformRingBytes);
    uniformStaging_.reserve(kUniformRingBytes);

    if (state_->info.gpuTiming) {
        wgpu::QuerySetDescriptor descriptor;
        descriptor.label = "frame-timestamps";
        descriptor.type = wgpu::QueryType::Timestamp;
        descriptor.count = 2;
        timestamps_ = Gpu().CreateQuerySet(&descriptor);
        timestampResolve_ = MakeBuffer("timestamp-resolve",
                                       wgpu::BufferUsage::QueryResolve | wgpu::BufferUsage::CopySrc,
                                       kTimestampBytes);
        timestampReadback_ =
            MakeBuffer("timestamp-readback",
                       wgpu::BufferUsage::MapRead | wgpu::BufferUsage::CopyDst, kTimestampBytes);
    }
}

Result<PipelineHandle> WebGpuDevice::CreatePipeline(const PipelineDesc& desc) {
    if (desc.wgsl.empty() || desc.vertexStride == 0 || desc.uniformSize == 0) {
        return std::unexpected(
            MakeError(ErrorCode::InvalidArgument, "incomplete pipeline description", desc.label));
    }
    CreateFrameResources();

    wgpu::ShaderSourceWGSL source;
    source.code = View(desc.wgsl);
    wgpu::ShaderModuleDescriptor moduleDescriptor;
    moduleDescriptor.nextInChain = &source;
    moduleDescriptor.label = View(desc.label);
    const wgpu::ShaderModule module = Gpu().CreateShaderModule(&moduleDescriptor);
    module.GetCompilationInfo(
        wgpu::CallbackMode::AllowSpontaneous,
        [state = state_, label = std::string(desc.label)](wgpu::CompilationInfoRequestStatus,
                                                          const wgpu::CompilationInfo* info) {
            if (state->abandoned || info == nullptr) {
                return;
            }
            for (std::size_t i = 0; i < info->messageCount; ++i) {
                const wgpu::CompilationMessage& message = info->messages[i];
                if (message.type == wgpu::CompilationMessageType::Error) {
                    state->ReportError(MakeError(ErrorCode::ShaderCompilation,
                                                 "line " + std::to_string(message.lineNum) + ": " +
                                                     ToString(message.message),
                                                 label));
                }
            }
        });

    wgpu::BindGroupLayoutEntry layoutEntry;
    layoutEntry.binding = 0;
    layoutEntry.visibility = wgpu::ShaderStage::Vertex | wgpu::ShaderStage::Fragment;
    layoutEntry.buffer.type = wgpu::BufferBindingType::Uniform;
    layoutEntry.buffer.hasDynamicOffset = true;
    layoutEntry.buffer.minBindingSize = desc.uniformSize;
    wgpu::BindGroupLayoutDescriptor layoutDescriptor;
    layoutDescriptor.entryCount = 1;
    layoutDescriptor.entries = &layoutEntry;
    const wgpu::BindGroupLayout bindLayout = Gpu().CreateBindGroupLayout(&layoutDescriptor);

    wgpu::BindGroupEntry bindEntry;
    bindEntry.binding = 0;
    bindEntry.buffer = uniformRing_;
    bindEntry.size = desc.uniformSize;
    wgpu::BindGroupDescriptor bindDescriptor;
    bindDescriptor.layout = bindLayout;
    bindDescriptor.entryCount = 1;
    bindDescriptor.entries = &bindEntry;

    wgpu::PipelineLayoutDescriptor pipelineLayout;
    pipelineLayout.bindGroupLayoutCount = 1;
    pipelineLayout.bindGroupLayouts = &bindLayout;

    std::vector<wgpu::VertexAttribute> attributes;
    attributes.reserve(desc.attributes.size());
    for (const VertexAttribute& attribute : desc.attributes) {
        wgpu::VertexAttribute converted;
        converted.format = Convert(attribute.format);
        converted.offset = attribute.offset;
        converted.shaderLocation = attribute.location;
        attributes.push_back(converted);
    }
    wgpu::VertexBufferLayout vertexLayout;
    vertexLayout.stepMode = wgpu::VertexStepMode::Vertex;
    vertexLayout.arrayStride = desc.vertexStride;
    vertexLayout.attributeCount = attributes.size();
    vertexLayout.attributes = attributes.data();

    wgpu::ColorTargetState target;
    target.format = SurfaceFormat();
    wgpu::FragmentState fragment;
    fragment.module = module;
    fragment.entryPoint = "fs_main";
    fragment.targetCount = 1;
    fragment.targets = &target;
    wgpu::DepthStencilState depth;
    depth.format = wgpu::TextureFormat::Depth24Plus;
    depth.depthWriteEnabled = true;
    depth.depthCompare = wgpu::CompareFunction::Less;

    wgpu::RenderPipelineDescriptor descriptor;
    descriptor.label = View(desc.label);
    descriptor.layout = Gpu().CreatePipelineLayout(&pipelineLayout);
    descriptor.vertex.module = module;
    descriptor.vertex.entryPoint = "vs_main";
    descriptor.vertex.bufferCount = 1;
    descriptor.vertex.buffers = &vertexLayout;
    descriptor.primitive.topology = wgpu::PrimitiveTopology::TriangleList;
    descriptor.primitive.cullMode = wgpu::CullMode::Back;
    descriptor.depthStencil = &depth;
    descriptor.fragment = &fragment;

    // Validation failures arrive later through the uncaptured-error callback and ErrorCount.
    Pipeline pipeline{Gpu().CreateRenderPipeline(&descriptor),
                      Gpu().CreateBindGroup(&bindDescriptor), desc.uniformSize};
    if (!pipeline.pipeline || !pipeline.uniforms) {
        return std::unexpected(
            MakeError(ErrorCode::GpuResourceCreation, "pipeline creation failed", desc.label));
    }
    return pipelines_.Insert(std::move(pipeline));
}

Result<void> WebGpuDevice::BeginFrame(const PassDesc& pass) {
    if (state_->state != DeviceState::Ready || !configured_ || pass_) {
        return std::unexpected(MakeError(ErrorCode::InvalidState, "device cannot begin a frame"));
    }
    const Texture* depth = textures_.Get(pass.depth);
    if (depth == nullptr) {
        return std::unexpected(MakeError(ErrorCode::StaleHandle, "depth texture is stale"));
    }
    wgpu::SurfaceTexture target;
    surface_.GetCurrentTexture(&target);
    if (!target.texture) {
        return std::unexpected(
            MakeError(ErrorCode::GpuResourceCreation, "no surface texture is available"));
    }

    wgpu::RenderPassColorAttachment color;
    color.view = target.texture.CreateView();
    color.loadOp = wgpu::LoadOp::Clear;
    color.storeOp = wgpu::StoreOp::Store;
    color.clearValue = {
        static_cast<double>(pass.clearColor[0]), static_cast<double>(pass.clearColor[1]),
        static_cast<double>(pass.clearColor[2]), static_cast<double>(pass.clearColor[3])};
    wgpu::RenderPassDepthStencilAttachment depthAttachment;
    depthAttachment.view = depth->view;
    depthAttachment.depthLoadOp = wgpu::LoadOp::Clear;
    depthAttachment.depthStoreOp = wgpu::StoreOp::Discard;
    depthAttachment.depthClearValue = 1.0F;

    wgpu::RenderPassDescriptor descriptor;
    descriptor.label = "main-pass";
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;
    descriptor.depthStencilAttachment = &depthAttachment;

    wgpu::PassTimestampWrites timing;
    measuring_ = timestamps_ && !state_->readbackBusy;
    if (measuring_) {
        timing.querySet = timestamps_;
        timing.beginningOfPassWriteIndex = 0;
        timing.endOfPassWriteIndex = 1;
        descriptor.timestampWrites = &timing;
    }

    uniformStaging_.clear();
    encoder_ = Gpu().CreateCommandEncoder();
    pass_ = encoder_.BeginRenderPass(&descriptor);
    return {};
}

Result<void> WebGpuDevice::DrawIndexed(const DrawDesc& draw) {
    if (!pass_) {
        return std::unexpected(MakeError(ErrorCode::InvalidState, "draw outside a frame"));
    }
    const Pipeline* pipeline = pipelines_.Get(draw.pipeline);
    const wgpu::Buffer* vertices = buffers_.Get(draw.vertices);
    const wgpu::Buffer* indices = buffers_.Get(draw.indices);
    if (pipeline == nullptr || vertices == nullptr || indices == nullptr) {
        return std::unexpected(MakeError(ErrorCode::StaleHandle, "draw uses a stale handle"));
    }
    if (draw.uniforms.size() != pipeline->uniformSize) {
        return std::unexpected(
            MakeError(ErrorCode::InvalidArgument, "uniform size does not match the pipeline"));
    }
    const auto offset = static_cast<std::uint32_t>(uniformStaging_.size());
    const std::uint32_t stride =
        (pipeline->uniformSize + uniformAlignment_ - 1) / uniformAlignment_ * uniformAlignment_;
    if (offset + stride > kUniformRingBytes) {
        return std::unexpected(MakeError(ErrorCode::OutOfMemory, "uniform ring is full"));
    }
    uniformStaging_.resize(offset + stride);
    std::memcpy(uniformStaging_.data() + offset, draw.uniforms.data(), draw.uniforms.size());

    pass_.SetPipeline(pipeline->pipeline);
    pass_.SetBindGroup(0, pipeline->uniforms, 1, &offset);
    pass_.SetVertexBuffer(0, *vertices);
    pass_.SetIndexBuffer(*indices, wgpu::IndexFormat::Uint32);
    pass_.DrawIndexed(draw.indexCount);
    return {};
}

void WebGpuDevice::EndFrame() {
    if (!pass_) {
        return;
    }
    pass_.End();
    pass_ = nullptr;
    if (measuring_) {
        encoder_.ResolveQuerySet(timestamps_, 0, 2, timestampResolve_, 0);
        encoder_.CopyBufferToBuffer(timestampResolve_, 0, timestampReadback_, 0, kTimestampBytes);
    }
    const wgpu::Queue queue = Gpu().GetQueue();
    if (!uniformStaging_.empty()) {
        queue.WriteBuffer(uniformRing_, 0, uniformStaging_.data(), uniformStaging_.size());
    }
    const wgpu::CommandBuffer commands = encoder_.Finish();
    encoder_ = nullptr;
    queue.Submit(1, &commands);
    if (measuring_) {
        ReadTimestamps();
    }
}

void WebGpuDevice::ReadTimestamps() {
    state_->readbackBusy = true;
    timestampReadback_.MapAsync(
        wgpu::MapMode::Read, 0, kTimestampBytes, wgpu::CallbackMode::AllowSpontaneous,
        [state = state_, buffer = timestampReadback_](wgpu::MapAsyncStatus status,
                                                      wgpu::StringView) {
            if (state->abandoned) {
                return;
            }
            state->readbackBusy = false;
            if (status != wgpu::MapAsyncStatus::Success) {
                return;
            }
            std::uint64_t ticks[2]{};
            if (const void* mapped = buffer.GetConstMappedRange(0, kTimestampBytes)) {
                std::memcpy(ticks, mapped, sizeof ticks);
            }
            buffer.Unmap();
            if (ticks[1] >= ticks[0]) {
                state->gpuFrameMs = static_cast<double>(ticks[1] - ticks[0]) / 1.0e6;
            }
        });
}

} // namespace

std::unique_ptr<IDevice> CreateWebGpuDevice(Logger& logger, std::string canvasSelector) {
    return std::make_unique<WebGpuDevice>(logger, std::move(canvasSelector));
}

} // namespace frontier::rhi
