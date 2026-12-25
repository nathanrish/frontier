#include "frontier/webgpu/webgpu_device.h"

#include <webgpu/webgpu_cpp.h>

#include <array>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

namespace frontier::rhi {

namespace {

constexpr std::uint32_t kTimestampCount = 4;
constexpr std::uint64_t kTimestampBytes = kTimestampCount * sizeof(std::uint64_t);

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
    std::uint32_t pendingPipelines{0};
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
            state->logger->Write(LogLevel::Info, "webgpu", "device granted");
            wgpu::Limits limits;
            device.GetLimits(&limits);
            state->info.maxTextureDimension2D = limits.maxTextureDimension2D;
            state->device = std::move(device);
            state->state = DeviceState::Ready;
        });
}

wgpu::VertexFormat Convert(VertexFormat format) {
    switch (format) {
    case VertexFormat::Float32x3: return wgpu::VertexFormat::Float32x3;
    case VertexFormat::Float32x4: return wgpu::VertexFormat::Float32x4;
    case VertexFormat::Unorm8x4: return wgpu::VertexFormat::Unorm8x4;
    case VertexFormat::Snorm8x4: return wgpu::VertexFormat::Snorm8x4;
    case VertexFormat::Unorm16x2: return wgpu::VertexFormat::Unorm16x2;
    case VertexFormat::Uint8x4: return wgpu::VertexFormat::Uint8x4;
    case VertexFormat::Uint32: return wgpu::VertexFormat::Uint32;
    }
    return wgpu::VertexFormat::Float32x3;
}

wgpu::TextureFormat Convert(TextureFormat format) {
    switch (format) {
    case TextureFormat::Rgba16Float: return wgpu::TextureFormat::RGBA16Float;
    case TextureFormat::Depth32Float: return wgpu::TextureFormat::Depth32Float;
    case TextureFormat::Rgba8Unorm: return wgpu::TextureFormat::RGBA8Unorm;
    case TextureFormat::Rgba8Srgb: return wgpu::TextureFormat::RGBA8UnormSrgb;
    }
    return wgpu::TextureFormat::RGBA16Float;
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
                state->logger->Write(LogLevel::Info, "webgpu", "adapter granted");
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
    [[nodiscard]] std::uint32_t PendingPipelines() const noexcept override {
        return state_->pendingPipelines;
    }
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
        bytes_ += desc.data.size();
        return buffers_.Insert(buffer);
    }

    [[nodiscard]] Result<TextureHandle> CreateTexture(const TextureDesc& desc) override {
        if (!IsValid(desc, state_->info.maxTextureDimension2D)) {
            return std::unexpected(MakeError(ErrorCode::InvalidArgument,
                                             "texture description is not valid", desc.label));
        }
        wgpu::TextureDescriptor descriptor;
        descriptor.label = View(desc.label);
        descriptor.size = {desc.extent.width, desc.extent.height, desc.layers};
        descriptor.mipLevelCount = desc.mips;
        descriptor.format = Convert(desc.format);
        descriptor.usage = wgpu::TextureUsage::TextureBinding |
                           (IsImage(desc.format) ? wgpu::TextureUsage::CopyDst
                                                 : wgpu::TextureUsage::RenderAttachment);
        const wgpu::Texture texture = Gpu().CreateTexture(&descriptor);
        if (!texture) {
            return std::unexpected(
                MakeError(ErrorCode::GpuResourceCreation, "texture creation failed", desc.label));
        }
        const std::uint64_t bytes = TextureBytes(desc);
        bytes_ += bytes;
        return textures_.Insert({texture, texture.CreateView(), bytes});
    }

    [[nodiscard]] Result<void> WriteTexture(TextureHandle handle, std::uint32_t layer,
                                            std::uint32_t mip,
                                            std::span<const std::byte> pixels) override {
        const Texture* texture = textures_.Get(handle);
        if (texture == nullptr) {
            return std::unexpected(MakeError(ErrorCode::StaleHandle, "written texture is stale"));
        }
        const SurfaceExtent extent =
            MipExtent({texture->texture.GetWidth(), texture->texture.GetHeight()}, mip);
        if (layer >= texture->texture.GetDepthOrArrayLayers() ||
            mip >= texture->texture.GetMipLevelCount() ||
            pixels.size() != std::size_t{4} * extent.width * extent.height) {
            return std::unexpected(
                MakeError(ErrorCode::InvalidArgument, "pixels do not fit the texture"));
        }
        wgpu::TexelCopyTextureInfo target;
        target.texture = texture->texture;
        target.mipLevel = mip;
        target.origin = {0, 0, layer};
        wgpu::TexelCopyBufferLayout layout;
        layout.bytesPerRow = extent.width * 4;
        layout.rowsPerImage = extent.height;
        const wgpu::Extent3D size{extent.width, extent.height, 1};
        Gpu().GetQueue().WriteTexture(&target, pixels.data(), pixels.size(), &layout, &size);
        return {};
    }

    [[nodiscard]] Result<TextureSetHandle>
    CreateTextureSet(std::span<const TextureBinding> bindings) override;
    [[nodiscard]] Result<PipelineHandle> CreatePipeline(const PipelineDesc& desc) override;

    void Destroy(BufferHandle handle) override {
        if (const wgpu::Buffer* buffer = buffers_.Get(handle)) {
            bytes_ -= buffer->GetSize();
            buffer->Destroy();
            buffers_.Remove(handle);
        }
    }
    void Destroy(TextureHandle handle) override {
        if (const Texture* texture = textures_.Get(handle)) {
            bytes_ -= texture->bytes;
            texture->texture.Destroy();
            textures_.Remove(handle);
        }
    }
    void Destroy(TextureSetHandle handle) override { sets_.Remove(handle); }
    void Destroy(PipelineHandle handle) override { pipelines_.Remove(handle); }
    [[nodiscard]] std::uint64_t ResourceBytes() const noexcept override { return bytes_; }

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

    [[nodiscard]] Result<void> BeginFrame() override;
    [[nodiscard]] Result<TransientSlice> PushUniforms(std::span<const std::byte> data) override;
    [[nodiscard]] Result<TransientSlice> PushVertices(std::span<const std::byte> data) override;
    [[nodiscard]] Result<TransientSlice> PushStorage(std::span<const std::byte> data) override;
    [[nodiscard]] Result<void> BeginPass(const PassDesc& pass) override;
    void SetViewport(std::uint32_t x, std::uint32_t y, std::uint32_t width,
                     std::uint32_t height) override {
        pass_.SetViewport(static_cast<float>(x), static_cast<float>(y), static_cast<float>(width),
                          static_cast<float>(height), 0.0F, 1.0F);
    }
    [[nodiscard]] Result<void> Draw(const DrawDesc& draw) override;
    void EndPass() override {
        if (pass_) {
            pass_.End();
            pass_ = nullptr;
        }
    }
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
        std::uint64_t bytes{0};
    };
    struct Pipeline {
        std::shared_ptr<wgpu::RenderPipeline> pipeline; ///< Holds null until the GPU is done.
        wgpu::BindGroup uniforms;
        std::uint32_t uniformSize{0};
        std::size_t streams{0};
        bool textures{false};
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
    [[nodiscard]] wgpu::BindGroupLayout TextureLayout(std::span<const TextureSlot> slots) const;
    static Result<TransientSlice> Push(std::vector<std::byte>& staging,
                                       std::span<const std::byte> data, std::uint32_t alignment,
                                       std::uint32_t budget);

    std::shared_ptr<SharedState> state_;
    std::string canvasSelector_;
    wgpu::Instance instance_;
    wgpu::Surface surface_;
    wgpu::TextureFormat surfaceFormat_{wgpu::TextureFormat::Undefined};
    bool configured_{false};

    HandlePool<wgpu::Buffer, BufferTag> buffers_;
    HandlePool<Texture, TextureTag> textures_;
    HandlePool<wgpu::BindGroup, TextureSetTag> sets_;
    HandlePool<Pipeline, PipelineTag> pipelines_;
    std::uint64_t bytes_{0};

    wgpu::Sampler linearSampler_;
    wgpu::Sampler shadowSampler_;
    wgpu::Sampler imageSampler_;
    wgpu::Buffer uniformRing_;
    wgpu::Buffer vertexRing_;
    wgpu::Buffer storageRing_;
    std::uint32_t uniformAlignment_{256};
    std::vector<std::byte> uniformStaging_;
    std::vector<std::byte> vertexStaging_;
    std::vector<std::byte> storageStaging_;

    wgpu::QuerySet timestamps_;
    wgpu::Buffer timestampResolve_;
    wgpu::Buffer timestampReadback_;
    bool measuring_{false};
    bool firstPass_{true};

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
    uniformRing_ =
        MakeBuffer("uniform-ring", wgpu::BufferUsage::Uniform | wgpu::BufferUsage::CopyDst,
                   kUniformBudgetBytes);
    vertexRing_ = MakeBuffer("vertex-ring", wgpu::BufferUsage::Vertex | wgpu::BufferUsage::CopyDst,
                             kTransientVertexBudgetBytes);
    storageRing_ =
        MakeBuffer("storage-ring", wgpu::BufferUsage::Storage | wgpu::BufferUsage::CopyDst,
                   kStorageBudgetBytes);
    uniformStaging_.reserve(kUniformBudgetBytes);
    vertexStaging_.reserve(kTransientVertexBudgetBytes);
    storageStaging_.reserve(kStorageBudgetBytes);

    wgpu::SamplerDescriptor linear;
    linear.magFilter = wgpu::FilterMode::Linear;
    linear.minFilter = wgpu::FilterMode::Linear;
    linearSampler_ = Gpu().CreateSampler(&linear);
    wgpu::SamplerDescriptor shadow = linear;
    shadow.compare = wgpu::CompareFunction::LessEqual;
    shadowSampler_ = Gpu().CreateSampler(&shadow);
    wgpu::SamplerDescriptor image = linear;
    image.mipmapFilter = wgpu::MipmapFilterMode::Linear;
    image.addressModeU = wgpu::AddressMode::Repeat;
    image.addressModeV = wgpu::AddressMode::Repeat;
    image.maxAnisotropy = 4;
    imageSampler_ = Gpu().CreateSampler(&image);

    if (state_->info.gpuTiming) {
        wgpu::QuerySetDescriptor descriptor;
        descriptor.label = "frame-timestamps";
        descriptor.type = wgpu::QueryType::Timestamp;
        descriptor.count = kTimestampCount;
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
    if (desc.wgsl.empty() || desc.uniformSize == 0 || desc.streams.size() > kMaxStreams) {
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

    std::array<wgpu::BindGroupLayoutEntry, 2> layoutEntries;
    layoutEntries[0].binding = 0;
    layoutEntries[0].visibility = wgpu::ShaderStage::Vertex | wgpu::ShaderStage::Fragment;
    layoutEntries[0].buffer.type = wgpu::BufferBindingType::Uniform;
    layoutEntries[0].buffer.hasDynamicOffset = true;
    layoutEntries[0].buffer.minBindingSize = desc.uniformSize;
    layoutEntries[1].binding = 1;
    layoutEntries[1].visibility = wgpu::ShaderStage::Vertex;
    layoutEntries[1].buffer.type = wgpu::BufferBindingType::ReadOnlyStorage;
    const std::size_t entryCount = desc.storage ? 2 : 1;
    wgpu::BindGroupLayoutDescriptor layoutDescriptor;
    layoutDescriptor.entryCount = entryCount;
    layoutDescriptor.entries = layoutEntries.data();
    const wgpu::BindGroupLayout bindLayout = Gpu().CreateBindGroupLayout(&layoutDescriptor);

    std::array<wgpu::BindGroupEntry, 2> bindEntries;
    bindEntries[0].binding = 0;
    bindEntries[0].buffer = uniformRing_;
    bindEntries[0].size = desc.uniformSize;
    bindEntries[1].binding = 1;
    bindEntries[1].buffer = storageRing_;
    wgpu::BindGroupDescriptor bindDescriptor;
    bindDescriptor.layout = bindLayout;
    bindDescriptor.entryCount = entryCount;
    bindDescriptor.entries = bindEntries.data();

    std::vector<wgpu::BindGroupLayout> groupLayouts{bindLayout};
    if (!desc.textures.empty()) {
        groupLayouts.push_back(TextureLayout(desc.textures));
    }
    wgpu::PipelineLayoutDescriptor pipelineLayout;
    pipelineLayout.bindGroupLayoutCount = groupLayouts.size();
    pipelineLayout.bindGroupLayouts = groupLayouts.data();

    std::array<std::vector<wgpu::VertexAttribute>, kMaxStreams> attributes;
    std::array<wgpu::VertexBufferLayout, kMaxStreams> vertexLayouts;
    for (std::size_t i = 0; i < desc.streams.size(); ++i) {
        for (const VertexAttribute& attribute : desc.streams[i].attributes) {
            wgpu::VertexAttribute converted;
            converted.format = Convert(attribute.format);
            converted.offset = attribute.offset;
            converted.shaderLocation = attribute.location;
            attributes[i].push_back(converted);
        }
        vertexLayouts[i].stepMode = desc.streams[i].perInstance ? wgpu::VertexStepMode::Instance
                                                                : wgpu::VertexStepMode::Vertex;
        vertexLayouts[i].arrayStride = desc.streams[i].stride;
        vertexLayouts[i].attributeCount = attributes[i].size();
        vertexLayouts[i].attributes = attributes[i].data();
    }

    wgpu::BlendState blend;
    blend.color.srcFactor = wgpu::BlendFactor::SrcAlpha;
    blend.color.dstFactor = wgpu::BlendFactor::OneMinusSrcAlpha;
    blend.color.operation = wgpu::BlendOperation::Add;
    blend.alpha.srcFactor = wgpu::BlendFactor::One;
    blend.alpha.dstFactor = wgpu::BlendFactor::OneMinusSrcAlpha;
    blend.alpha.operation = wgpu::BlendOperation::Add;
    wgpu::ColorTargetState target;
    target.format =
        desc.color == ColorTarget::Surface ? SurfaceFormat() : wgpu::TextureFormat::RGBA16Float;
    target.blend = desc.alphaBlend ? &blend : nullptr;
    wgpu::FragmentState fragment;
    fragment.module = module;
    fragment.entryPoint = View(desc.fragmentEntry);
    const bool painted = desc.color != ColorTarget::None;
    fragment.targetCount = painted ? 1 : 0;
    fragment.targets = painted ? &target : nullptr;
    wgpu::DepthStencilState depth;
    depth.format = wgpu::TextureFormat::Depth32Float;
    depth.depthWriteEnabled = desc.depth == DepthMode::TestAndWrite;
    depth.depthCompare = wgpu::CompareFunction::LessEqual;
    if (desc.shadowBias) {
        depth.depthBias = 2;
        depth.depthBiasSlopeScale = 2.0F;
    }

    wgpu::RenderPipelineDescriptor descriptor;
    descriptor.label = View(desc.label);
    descriptor.layout = Gpu().CreatePipelineLayout(&pipelineLayout);
    descriptor.vertex.module = module;
    descriptor.vertex.entryPoint = View(desc.vertexEntry);
    descriptor.vertex.bufferCount = desc.streams.size();
    descriptor.vertex.buffers = vertexLayouts.data();
    descriptor.primitive.topology = wgpu::PrimitiveTopology::TriangleList;
    descriptor.primitive.cullMode = desc.cullBack ? wgpu::CullMode::Back : wgpu::CullMode::None;
    descriptor.depthStencil = desc.depth == DepthMode::None ? nullptr : &depth;
    descriptor.fragment = painted || desc.cutout ? &fragment : nullptr;

    // Compiling takes seconds in all, and a synchronous call would stall the first frame for it.
    const auto compiled = std::make_shared<wgpu::RenderPipeline>();
    ++state_->pendingPipelines;
    Gpu().CreateRenderPipelineAsync(
        &descriptor, wgpu::CallbackMode::AllowSpontaneous,
        [state = state_, compiled,
         label = std::string(desc.label)](wgpu::CreatePipelineAsyncStatus status,
                                          wgpu::RenderPipeline result, wgpu::StringView message) {
            if (state->abandoned) {
                return;
            }
            --state->pendingPipelines;
            if (status == wgpu::CreatePipelineAsyncStatus::Success) {
                *compiled = std::move(result);
                return;
            }
            state->ReportError(MakeError(ErrorCode::GpuResourceCreation, ToString(message), label));
            if (state->state == DeviceState::Ready) {
                // A bad shader stays bad. Anything else may be the device going away: rebuild it.
                state->state = status == wgpu::CreatePipelineAsyncStatus::ValidationError
                                   ? DeviceState::Failed
                                   : DeviceState::Lost;
            }
        });

    Pipeline pipeline{compiled, Gpu().CreateBindGroup(&bindDescriptor), desc.uniformSize,
                      desc.streams.size(), !desc.textures.empty()};
    if (!pipeline.uniforms) {
        return std::unexpected(
            MakeError(ErrorCode::GpuResourceCreation, "pipeline creation failed", desc.label));
    }
    return pipelines_.Insert(std::move(pipeline));
}

wgpu::BindGroupLayout WebGpuDevice::TextureLayout(std::span<const TextureSlot> slots) const {
    std::vector<wgpu::BindGroupLayoutEntry> entries;
    for (const TextureSlot slot : slots) {
        const bool shadow = slot == TextureSlot::ShadowMap;
        const bool depth = shadow || slot == TextureSlot::Depth;
        wgpu::BindGroupLayoutEntry texture;
        texture.binding = static_cast<std::uint32_t>(entries.size());
        texture.visibility = wgpu::ShaderStage::Fragment;
        texture.texture.sampleType =
            depth ? wgpu::TextureSampleType::Depth : wgpu::TextureSampleType::Float;
        texture.texture.viewDimension = slot == TextureSlot::ImageArray
                                            ? wgpu::TextureViewDimension::e2DArray
                                            : wgpu::TextureViewDimension::e2D;
        entries.push_back(texture);
        wgpu::BindGroupLayoutEntry sampler;
        sampler.binding = static_cast<std::uint32_t>(entries.size());
        sampler.visibility = wgpu::ShaderStage::Fragment;
        sampler.sampler.type =
            shadow ? wgpu::SamplerBindingType::Comparison : wgpu::SamplerBindingType::Filtering;
        entries.push_back(sampler);
    }
    wgpu::BindGroupLayoutDescriptor descriptor;
    descriptor.entryCount = entries.size();
    descriptor.entries = entries.data();
    return Gpu().CreateBindGroupLayout(&descriptor);
}

Result<TextureSetHandle> WebGpuDevice::CreateTextureSet(std::span<const TextureBinding> bindings) {
    CreateFrameResources();
    std::vector<TextureSlot> slots;
    std::vector<wgpu::BindGroupEntry> entries;
    for (const TextureBinding& binding : bindings) {
        const Texture* texture = textures_.Get(binding.texture);
        if (texture == nullptr) {
            return std::unexpected(
                MakeError(ErrorCode::StaleHandle, "texture set uses a stale texture"));
        }
        slots.push_back(binding.slot);
        wgpu::BindGroupEntry view;
        view.binding = static_cast<std::uint32_t>(entries.size());
        view.textureView = texture->view;
        entries.push_back(view);
        wgpu::BindGroupEntry sampler;
        sampler.binding = static_cast<std::uint32_t>(entries.size());
        sampler.sampler = binding.slot == TextureSlot::ShadowMap    ? shadowSampler_
                          : binding.slot == TextureSlot::ImageArray ? imageSampler_
                                                                    : linearSampler_;
        entries.push_back(sampler);
    }
    wgpu::BindGroupDescriptor descriptor;
    descriptor.layout = TextureLayout(slots);
    descriptor.entryCount = entries.size();
    descriptor.entries = entries.data();
    return sets_.Insert(Gpu().CreateBindGroup(&descriptor));
}

Result<void> WebGpuDevice::BeginFrame() {
    if (state_->state != DeviceState::Ready || !configured_ || encoder_) {
        return std::unexpected(MakeError(ErrorCode::InvalidState, "device cannot begin a frame"));
    }
    CreateFrameResources();
    uniformStaging_.clear();
    vertexStaging_.clear();
    storageStaging_.clear();
    measuring_ = timestamps_ && !state_->readbackBusy;
    firstPass_ = true;
    encoder_ = Gpu().CreateCommandEncoder();
    return {};
}

Result<TransientSlice> WebGpuDevice::Push(std::vector<std::byte>& staging,
                                          std::span<const std::byte> data, std::uint32_t alignment,
                                          std::uint32_t budget) {
    const std::size_t offset = (staging.size() + alignment - 1) / alignment * alignment;
    if (data.size() % 4 != 0 || offset + data.size() > budget) {
        return std::unexpected(
            MakeError(ErrorCode::OutOfMemory, "transient memory budget exceeded"));
    }
    staging.resize(offset + data.size());
    std::memcpy(staging.data() + offset, data.data(), data.size());
    return TransientSlice{static_cast<std::uint32_t>(offset),
                          static_cast<std::uint32_t>(data.size())};
}

Result<TransientSlice> WebGpuDevice::PushUniforms(std::span<const std::byte> data) {
    return Push(uniformStaging_, data, uniformAlignment_, kUniformBudgetBytes);
}

Result<TransientSlice> WebGpuDevice::PushVertices(std::span<const std::byte> data) {
    return Push(vertexStaging_, data, 4, kTransientVertexBudgetBytes);
}

Result<TransientSlice> WebGpuDevice::PushStorage(std::span<const std::byte> data) {
    return Push(storageStaging_, data, 16, kStorageBudgetBytes);
}

Result<void> WebGpuDevice::BeginPass(const PassDesc& pass) {
    if (!encoder_ || pass_) {
        return std::unexpected(
            MakeError(ErrorCode::InvalidState, "pass begun outside a frame or inside a pass"));
    }
    wgpu::RenderPassColorAttachment color;
    if (pass.color == ColorTarget::Surface) {
        wgpu::SurfaceTexture target;
        surface_.GetCurrentTexture(&target);
        if (!target.texture) {
            return std::unexpected(
                MakeError(ErrorCode::GpuResourceCreation, "no surface texture is available"));
        }
        color.view = target.texture.CreateView();
    } else if (pass.color == ColorTarget::Hdr) {
        const Texture* target = textures_.Get(pass.colorTexture);
        if (target == nullptr) {
            return std::unexpected(
                MakeError(ErrorCode::StaleHandle, "color texture is stale", pass.label));
        }
        color.view = target->view;
    }
    color.loadOp = wgpu::LoadOp::Clear;
    color.storeOp = wgpu::StoreOp::Store;
    color.clearValue = {
        static_cast<double>(pass.clearColor[0]), static_cast<double>(pass.clearColor[1]),
        static_cast<double>(pass.clearColor[2]), static_cast<double>(pass.clearColor[3])};

    wgpu::RenderPassDepthStencilAttachment depthAttachment;
    if (pass.depth) {
        const Texture* depth = textures_.Get(pass.depth);
        if (depth == nullptr) {
            return std::unexpected(
                MakeError(ErrorCode::StaleHandle, "depth texture is stale", pass.label));
        }
        depthAttachment.view = depth->view;
        depthAttachment.depthLoadOp = wgpu::LoadOp::Clear;
        depthAttachment.depthStoreOp = wgpu::StoreOp::Store;
        depthAttachment.depthClearValue = 1.0F;
    }

    wgpu::RenderPassDescriptor descriptor;
    descriptor.label = View(pass.label);
    descriptor.colorAttachmentCount = pass.color == ColorTarget::None ? 0 : 1;
    descriptor.colorAttachments = &color;
    descriptor.depthStencilAttachment = pass.depth ? &depthAttachment : nullptr;

    // The frame's GPU time runs from the start of its first pass to the end of the surface pass.
    wgpu::PassTimestampWrites timing;
    const bool last = pass.color == ColorTarget::Surface;
    if (measuring_ && (firstPass_ || last)) {
        // Both indices are always set, because the browser binding rejects an omitted one. Slots 1
        // and 2 are never read.
        timing.querySet = timestamps_;
        timing.beginningOfPassWriteIndex = firstPass_ ? 0 : 2;
        timing.endOfPassWriteIndex = last ? 3 : 1;
        descriptor.timestampWrites = &timing;
    }
    firstPass_ = false;
    pass_ = encoder_.BeginRenderPass(&descriptor);
    return {};
}

Result<void> WebGpuDevice::Draw(const DrawDesc& draw) {
    if (!pass_) {
        return std::unexpected(MakeError(ErrorCode::InvalidState, "draw outside a pass"));
    }
    const Pipeline* pipeline = pipelines_.Get(draw.pipeline);
    if (pipeline == nullptr) {
        return std::unexpected(MakeError(ErrorCode::StaleHandle, "pipeline is stale"));
    }
    if (!*pipeline->pipeline) {
        return std::unexpected(MakeError(ErrorCode::InvalidState, "pipeline is not ready"));
    }
    if (draw.uniforms.size != pipeline->uniformSize) {
        return std::unexpected(
            MakeError(ErrorCode::InvalidArgument, "uniform size does not match the pipeline"));
    }
    pass_.SetPipeline(*pipeline->pipeline);
    pass_.SetBindGroup(0, pipeline->uniforms, 1, &draw.uniforms.offset);
    if (pipeline->textures) {
        const wgpu::BindGroup* set = sets_.Get(draw.textures);
        if (set == nullptr) {
            return std::unexpected(MakeError(ErrorCode::StaleHandle, "texture set is stale"));
        }
        pass_.SetBindGroup(1, *set);
    }
    for (std::size_t i = 0; i < pipeline->streams; ++i) {
        const StreamBinding& stream = draw.streams[i];
        const auto slot = static_cast<std::uint32_t>(i);
        if (!stream.buffer) {
            pass_.SetVertexBuffer(slot, vertexRing_, stream.transient.offset,
                                  stream.transient.size);
            continue;
        }
        const wgpu::Buffer* buffer = buffers_.Get(stream.buffer);
        if (buffer == nullptr) {
            return std::unexpected(MakeError(ErrorCode::StaleHandle, "vertex buffer is stale"));
        }
        pass_.SetVertexBuffer(slot, *buffer, stream.offset);
    }
    if (!draw.indices) {
        pass_.Draw(draw.count, draw.instances);
        return {};
    }
    const wgpu::Buffer* indices = buffers_.Get(draw.indices);
    if (indices == nullptr) {
        return std::unexpected(MakeError(ErrorCode::StaleHandle, "index buffer is stale"));
    }
    pass_.SetIndexBuffer(*indices, wgpu::IndexFormat::Uint32);
    pass_.DrawIndexed(draw.count, draw.instances);
    return {};
}

void WebGpuDevice::EndFrame() {
    if (!encoder_) {
        return;
    }
    EndPass();
    if (measuring_) {
        encoder_.ResolveQuerySet(timestamps_, 0, kTimestampCount, timestampResolve_, 0);
        encoder_.CopyBufferToBuffer(timestampResolve_, 0, timestampReadback_, 0, kTimestampBytes);
    }
    const wgpu::Queue queue = Gpu().GetQueue();
    if (!uniformStaging_.empty()) {
        queue.WriteBuffer(uniformRing_, 0, uniformStaging_.data(), uniformStaging_.size());
    }
    if (!vertexStaging_.empty()) {
        queue.WriteBuffer(vertexRing_, 0, vertexStaging_.data(), vertexStaging_.size());
    }
    if (!storageStaging_.empty()) {
        queue.WriteBuffer(storageRing_, 0, storageStaging_.data(), storageStaging_.size());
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
            std::array<std::uint64_t, kTimestampCount> ticks{};
            if (const void* mapped = buffer.GetConstMappedRange(0, kTimestampBytes)) {
                std::memcpy(ticks.data(), mapped, sizeof ticks);
            }
            buffer.Unmap();
            if (ticks[3] >= ticks[0]) {
                state->gpuFrameMs = static_cast<double>(ticks[3] - ticks[0]) / 1.0e6;
            }
        });
}

} // namespace

std::unique_ptr<IDevice> CreateWebGpuDevice(Logger& logger, std::string canvasSelector) {
    return std::make_unique<WebGpuDevice>(logger, std::move(canvasSelector));
}

} // namespace frontier::rhi
