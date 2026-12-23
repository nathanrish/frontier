#include "frontier/graphics/null_device.h"

namespace frontier::rhi {

namespace {

std::unexpected<Error> Fail(ErrorCode code, std::string_view message,
                            std::string_view resource = {}) {
    return std::unexpected(Error{.code = code,
                                 .subsystem = "rhi-null",
                                 .message = std::string(message),
                                 .recoverability = Recoverability::Recoverable,
                                 .resource = std::string(resource),
                                 .context = {}});
}

constexpr std::uint32_t kUniformAlignment = 256;

std::uint32_t Align(std::uint32_t value, std::uint32_t alignment) {
    return (value + alignment - 1) / alignment * alignment;
}

} // namespace

NullDevice::NullDevice(DeviceState initial) : state_(initial) {
    info_.backend = "null";
    info_.description = "No rendering";
    info_.maxTextureDimension2D = 8192;
}

Result<BufferHandle> NullDevice::CreateBuffer(const BufferDesc& desc) {
    if (desc.data.empty() || desc.data.size() % 4 != 0) {
        return Fail(ErrorCode::InvalidArgument, "buffer size must be a non-zero multiple of 4",
                    desc.label);
    }
    bytes_ += desc.data.size();
    return buffers_.Insert(desc.data.size());
}

Result<TextureHandle> NullDevice::CreateTexture(const TextureDesc& desc) {
    if (desc.extent.width == 0 || desc.extent.height == 0 ||
        desc.extent.width > info_.maxTextureDimension2D ||
        desc.extent.height > info_.maxTextureDimension2D) {
        return Fail(ErrorCode::InvalidArgument, "texture extent is out of range", desc.label);
    }
    bytes_ += std::uint64_t{desc.extent.width} * desc.extent.height * BytesPerPixel(desc.format);
    return textures_.Insert({desc.format, desc.extent});
}

Result<TextureSetHandle> NullDevice::CreateTextureSet(std::span<const TextureBinding> bindings) {
    std::vector<TextureSlot> slots;
    for (const TextureBinding& binding : bindings) {
        const Texture* texture = textures_.Get(binding.texture);
        if (texture == nullptr) {
            return Fail(ErrorCode::StaleHandle, "texture set uses a stale texture");
        }
        if ((binding.slot == TextureSlot::ShadowMap) !=
            (texture->format == TextureFormat::Depth32Float)) {
            return Fail(ErrorCode::InvalidArgument, "texture format does not fit its slot");
        }
        slots.push_back(binding.slot);
    }
    return sets_.Insert(std::move(slots));
}

Result<PipelineHandle> NullDevice::CreatePipeline(const PipelineDesc& desc) {
    if (desc.wgsl.empty() || desc.uniformSize == 0 || desc.streams.size() > 2) {
        return Fail(ErrorCode::InvalidArgument, "bad pipeline description", desc.label);
    }
    // Catches entry points that were renamed on one side only, which no other native check sees.
    if (desc.wgsl.find("fn " + std::string(desc.vertexEntry) + "(") == std::string_view::npos ||
        (desc.color != ColorTarget::None &&
         desc.wgsl.find("fn " + std::string(desc.fragmentEntry) + "(") == std::string_view::npos)) {
        return Fail(ErrorCode::ShaderCompilation, "shader entry point not found", desc.label);
    }
    Pipeline pipeline{
        desc.uniformSize, {desc.textures.begin(), desc.textures.end()}, {}, desc.color, desc.depth};
    for (const VertexStream& stream : desc.streams) {
        pipeline.strides.push_back(stream.stride);
    }
    return pipelines_.Insert(std::move(pipeline));
}

void NullDevice::Destroy(BufferHandle handle) {
    if (const std::size_t* size = buffers_.Get(handle)) {
        bytes_ -= *size;
        buffers_.Remove(handle);
    }
}

void NullDevice::Destroy(TextureHandle handle) {
    if (const Texture* texture = textures_.Get(handle)) {
        bytes_ -= std::uint64_t{texture->extent.width} * texture->extent.height *
                  BytesPerPixel(texture->format);
        textures_.Remove(handle);
    }
}

void NullDevice::Destroy(TextureSetHandle handle) {
    sets_.Remove(handle);
}
void NullDevice::Destroy(PipelineHandle handle) {
    pipelines_.Remove(handle);
}

Result<void> NullDevice::ConfigureSurface(SurfaceExtent extent) {
    if (extent.width == 0 || extent.height == 0) {
        return Fail(ErrorCode::InvalidArgument, "surface extent is empty");
    }
    surface_ = extent;
    return {};
}

Result<void> NullDevice::BeginFrame() {
    if (state_ != DeviceState::Ready || inFrame_ || surface_.width == 0) {
        return Fail(ErrorCode::InvalidState, "device cannot begin a frame");
    }
    inFrame_ = true;
    uniformBytes_ = 0;
    vertexBytes_ = 0;
    return {};
}

Result<TransientSlice> NullDevice::PushUniforms(std::span<const std::byte> data) {
    const auto size = static_cast<std::uint32_t>(data.size());
    if (!inFrame_ || uniformBytes_ + size > kUniformBudgetBytes) {
        return Fail(ErrorCode::OutOfMemory, "uniform budget exceeded");
    }
    const TransientSlice slice{uniformBytes_, size};
    uniformBytes_ = Align(uniformBytes_ + size, kUniformAlignment);
    return slice;
}

Result<TransientSlice> NullDevice::PushVertices(std::span<const std::byte> data) {
    const auto size = static_cast<std::uint32_t>(data.size());
    if (!inFrame_ || size % 4 != 0 || vertexBytes_ + size > kTransientVertexBudgetBytes) {
        return Fail(ErrorCode::OutOfMemory, "transient vertex budget exceeded");
    }
    const TransientSlice slice{vertexBytes_, size};
    vertexBytes_ += size;
    return slice;
}

Result<void> NullDevice::BeginPass(const PassDesc& pass) {
    if (!inFrame_ || inPass_) {
        return Fail(ErrorCode::InvalidState, "pass begun outside a frame or inside a pass");
    }
    const Texture* depth = textures_.Get(pass.depth);
    if (pass.depth && (depth == nullptr || depth->format != TextureFormat::Depth32Float)) {
        return Fail(ErrorCode::StaleHandle, "depth texture is stale", pass.label);
    }
    if (pass.color == ColorTarget::Hdr) {
        const Texture* color = textures_.Get(pass.colorTexture);
        if (color == nullptr || color->format != TextureFormat::Rgba16Float) {
            return Fail(ErrorCode::StaleHandle, "color texture is stale", pass.label);
        }
        if (depth != nullptr && depth->extent != color->extent) {
            return Fail(ErrorCode::InvalidArgument, "depth and color sizes differ", pass.label);
        }
    }
    inPass_ = true;
    passColor_ = pass.color;
    passDepth_ = depth != nullptr;
    return {};
}

void NullDevice::SetViewport(std::uint32_t /*x*/, std::uint32_t /*y*/, std::uint32_t /*width*/,
                             std::uint32_t /*height*/) {}

Result<void> NullDevice::Draw(const DrawDesc& draw) {
    if (!inPass_) {
        return Fail(ErrorCode::InvalidState, "draw outside a pass");
    }
    const Pipeline* pipeline = pipelines_.Get(draw.pipeline);
    if (pipeline == nullptr) {
        return Fail(ErrorCode::StaleHandle, "pipeline is stale");
    }
    if (pipeline->color != passColor_ || (pipeline->depth != DepthMode::None) != passDepth_) {
        return Fail(ErrorCode::InvalidArgument, "pipeline does not match the pass");
    }
    if (draw.uniforms.size != pipeline->uniformSize) {
        return Fail(ErrorCode::InvalidArgument, "uniform size does not match the pipeline");
    }
    if (!pipeline->textures.empty()) {
        const std::vector<TextureSlot>* set = sets_.Get(draw.textures);
        if (set == nullptr || *set != pipeline->textures) {
            return Fail(ErrorCode::StaleHandle, "texture set does not match the pipeline");
        }
    }
    for (std::size_t i = 0; i < pipeline->strides.size(); ++i) {
        const StreamBinding& stream = draw.streams[i];
        const std::size_t* size = buffers_.Get(stream.buffer);
        if (stream.buffer && size == nullptr) {
            return Fail(ErrorCode::StaleHandle, "vertex buffer is stale");
        }
        const std::size_t available = size != nullptr ? *size : stream.transient.size;
        const std::size_t needed =
            i == 1 ? std::size_t{draw.instances} * pipeline->strides[i] : pipeline->strides[i];
        if (available < needed) {
            return Fail(ErrorCode::InvalidArgument, "vertex stream is too small");
        }
    }
    if (draw.indices) {
        const std::size_t* size = buffers_.Get(draw.indices);
        if (size == nullptr) {
            return Fail(ErrorCode::StaleHandle, "index buffer is stale");
        }
        if (draw.count * sizeof(std::uint32_t) > *size) {
            return Fail(ErrorCode::InvalidArgument, "index buffer is too small");
        }
    }
    return {};
}

void NullDevice::EndPass() {
    inPass_ = false;
}

void NullDevice::EndFrame() {
    if (inFrame_) {
        inFrame_ = false;
        inPass_ = false;
        ++frames_;
    }
}

void NullDevice::SimulateLoss() {
    state_ = DeviceState::Lost;
    lastError_ = Fail(ErrorCode::GpuDeviceLost, "simulated device loss").error();
}

std::size_t NullDevice::LiveResources() const noexcept {
    return buffers_.Size() + textures_.Size() + sets_.Size() + pipelines_.Size();
}

} // namespace frontier::rhi
