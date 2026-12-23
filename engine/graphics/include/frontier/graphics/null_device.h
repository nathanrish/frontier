#pragma once

#include "frontier/graphics/rhi.h"

namespace frontier::rhi {

/// Device that validates calls and handles but draws nothing. Used by the native build, which does
/// not render in M0, and by unit tests.
class NullDevice final : public IDevice {
public:
    explicit NullDevice(DeviceState initial = DeviceState::Ready);

    [[nodiscard]] DeviceState GetState() const noexcept override { return state_; }
    [[nodiscard]] const Error& LastError() const noexcept override { return lastError_; }
    [[nodiscard]] std::uint32_t ErrorCount() const noexcept override { return 0; }
    [[nodiscard]] const DeviceInfo& Info() const noexcept override { return info_; }

    [[nodiscard]] Result<BufferHandle> CreateBuffer(const BufferDesc& desc) override;
    [[nodiscard]] Result<TextureHandle> CreateTexture(const TextureDesc& desc) override;
    [[nodiscard]] Result<PipelineHandle> CreatePipeline(const PipelineDesc& desc) override;
    void Destroy(BufferHandle handle) override;
    void Destroy(TextureHandle handle) override;
    void Destroy(PipelineHandle handle) override;
    [[nodiscard]] Result<void> ConfigureSurface(SurfaceExtent extent) override;
    [[nodiscard]] Result<void> BeginFrame(const PassDesc& pass) override;
    [[nodiscard]] Result<void> DrawIndexed(const DrawDesc& draw) override;
    void EndFrame() override;
    [[nodiscard]] double LastGpuFrameMs() const noexcept override { return -1.0; }
    void SimulateLoss() override;

    void SetState(DeviceState state) noexcept { state_ = state; }
    [[nodiscard]] std::size_t LiveResources() const noexcept;
    [[nodiscard]] std::uint64_t FramesPresented() const noexcept { return frames_; }
    [[nodiscard]] SurfaceExtent Surface() const noexcept { return surface_; }

private:
    struct Pipeline {
        std::uint32_t uniformSize;
    };

    DeviceState state_;
    Error lastError_;
    DeviceInfo info_;
    HandlePool<std::size_t, BufferTag> buffers_;
    HandlePool<SurfaceExtent, TextureTag> textures_;
    HandlePool<Pipeline, PipelineTag> pipelines_;
    SurfaceExtent surface_;
    bool inFrame_{false};
    std::uint64_t frames_{0};
};

} // namespace frontier::rhi
