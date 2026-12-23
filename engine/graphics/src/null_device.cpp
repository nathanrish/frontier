#include "frontier/graphics/null_device.h"

namespace frontier::rhi {

namespace {

Error MakeError(ErrorCode code, std::string_view message, std::string_view resource = {}) {
    return {.code = code,
            .subsystem = "rhi-null",
            .message = std::string(message),
            .recoverability = Recoverability::Recoverable,
            .resource = std::string(resource),
            .context = {}};
}

} // namespace

NullDevice::NullDevice(DeviceState initial) : state_(initial) {
    info_.backend = "null";
    info_.description = "No rendering";
    info_.maxTextureDimension2D = 8192;
}

Result<BufferHandle> NullDevice::CreateBuffer(const BufferDesc& desc) {
    if (desc.data.empty() || desc.data.size() % 4 != 0) {
        return std::unexpected(MakeError(ErrorCode::InvalidArgument,
                                         "buffer size must be a non-zero multiple of 4",
                                         desc.label));
    }
    return buffers_.Insert(desc.data.size());
}

Result<TextureHandle> NullDevice::CreateTexture(const TextureDesc& desc) {
    if (desc.extent.width == 0 || desc.extent.height == 0) {
        return std::unexpected(
            MakeError(ErrorCode::InvalidArgument, "texture extent is empty", desc.label));
    }
    return textures_.Insert(desc.extent);
}

Result<PipelineHandle> NullDevice::CreatePipeline(const PipelineDesc& desc) {
    if (desc.wgsl.empty() || desc.vertexStride == 0 || desc.uniformSize == 0) {
        return std::unexpected(
            MakeError(ErrorCode::InvalidArgument, "incomplete pipeline description", desc.label));
    }
    return pipelines_.Insert({desc.uniformSize});
}

void NullDevice::Destroy(BufferHandle handle) {
    buffers_.Remove(handle);
}
void NullDevice::Destroy(TextureHandle handle) {
    textures_.Remove(handle);
}
void NullDevice::Destroy(PipelineHandle handle) {
    pipelines_.Remove(handle);
}

Result<void> NullDevice::ConfigureSurface(SurfaceExtent extent) {
    if (extent.width == 0 || extent.height == 0) {
        return std::unexpected(MakeError(ErrorCode::InvalidArgument, "surface extent is empty"));
    }
    surface_ = extent;
    return {};
}

Result<void> NullDevice::BeginFrame(const PassDesc& pass) {
    if (state_ != DeviceState::Ready || inFrame_) {
        return std::unexpected(MakeError(ErrorCode::InvalidState, "device cannot begin a frame"));
    }
    const SurfaceExtent* depth = textures_.Get(pass.depth);
    if (depth == nullptr) {
        return std::unexpected(MakeError(ErrorCode::StaleHandle, "depth texture is stale"));
    }
    if (*depth != surface_) {
        return std::unexpected(
            MakeError(ErrorCode::InvalidArgument, "depth texture does not match the surface"));
    }
    inFrame_ = true;
    return {};
}

Result<void> NullDevice::DrawIndexed(const DrawDesc& draw) {
    if (!inFrame_) {
        return std::unexpected(MakeError(ErrorCode::InvalidState, "draw outside a frame"));
    }
    const Pipeline* pipeline = pipelines_.Get(draw.pipeline);
    const std::size_t* indices = buffers_.Get(draw.indices);
    if (pipeline == nullptr || indices == nullptr || buffers_.Get(draw.vertices) == nullptr) {
        return std::unexpected(MakeError(ErrorCode::StaleHandle, "draw uses a stale handle"));
    }
    if (draw.uniforms.size() != pipeline->uniformSize ||
        draw.indexCount * sizeof(std::uint32_t) > *indices) {
        return std::unexpected(
            MakeError(ErrorCode::InvalidArgument, "draw does not match its resources"));
    }
    return {};
}

void NullDevice::EndFrame() {
    if (inFrame_) {
        inFrame_ = false;
        ++frames_;
    }
}

void NullDevice::SimulateLoss() {
    state_ = DeviceState::Lost;
    lastError_ = MakeError(ErrorCode::GpuDeviceLost, "simulated device loss");
}

std::size_t NullDevice::LiveResources() const noexcept {
    return buffers_.Size() + textures_.Size() + pipelines_.Size();
}

} // namespace frontier::rhi
