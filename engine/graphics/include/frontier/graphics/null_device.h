#pragma once

#include "frontier/graphics/rhi.h"

#include <vector>

namespace frontier::rhi {

/// Device that validates calls and handles but draws nothing. Used by the native build, which does
/// not render yet (ADR-017), and by unit tests.
class NullDevice final : public IDevice {
public:
    explicit NullDevice(DeviceState initial = DeviceState::Ready);

    [[nodiscard]] DeviceState GetState() const noexcept override { return state_; }
    [[nodiscard]] const Error& LastError() const noexcept override { return lastError_; }
    [[nodiscard]] std::uint32_t ErrorCount() const noexcept override { return 0; }
    [[nodiscard]] const DeviceInfo& Info() const noexcept override { return info_; }

    [[nodiscard]] Result<BufferHandle> CreateBuffer(const BufferDesc& desc) override;
    [[nodiscard]] Result<TextureHandle> CreateTexture(const TextureDesc& desc) override;
    [[nodiscard]] Result<void> WriteTexture(TextureHandle handle, std::uint32_t layer,
                                            std::uint32_t mip,
                                            std::span<const std::byte> pixels) override;
    [[nodiscard]] Result<TextureSetHandle>
    CreateTextureSet(std::span<const TextureBinding> bindings) override;
    [[nodiscard]] Result<PipelineHandle> CreatePipeline(const PipelineDesc& desc) override;
    [[nodiscard]] std::uint32_t PendingPipelines() const noexcept override { return pending_; }
    void Destroy(BufferHandle handle) override;
    void Destroy(TextureHandle handle) override;
    void Destroy(TextureSetHandle handle) override;
    void Destroy(PipelineHandle handle) override;
    [[nodiscard]] std::uint64_t ResourceBytes() const noexcept override { return bytes_; }

    [[nodiscard]] Result<void> ConfigureSurface(SurfaceExtent extent) override;
    [[nodiscard]] Result<void> BeginFrame() override;
    [[nodiscard]] Result<TransientSlice> PushUniforms(std::span<const std::byte> data) override;
    [[nodiscard]] Result<TransientSlice> PushVertices(std::span<const std::byte> data) override;
    [[nodiscard]] Result<TransientSlice> PushStorage(std::span<const std::byte> data) override;
    [[nodiscard]] Result<void> BeginPass(const PassDesc& pass) override;
    void SetViewport(std::uint32_t x, std::uint32_t y, std::uint32_t width,
                     std::uint32_t height) override;
    [[nodiscard]] Result<void> Draw(const DrawDesc& draw) override;
    void EndPass() override;
    void EndFrame() override;
    [[nodiscard]] double LastGpuFrameMs() const noexcept override { return -1.0; }
    void SimulateLoss() override;

    void SetState(DeviceState state) noexcept { state_ = state; }
    void SetPendingPipelines(std::uint32_t count) noexcept { pending_ = count; }
    [[nodiscard]] std::size_t LiveResources() const noexcept;
    [[nodiscard]] std::uint64_t FramesPresented() const noexcept { return frames_; }
    [[nodiscard]] SurfaceExtent Surface() const noexcept { return surface_; }

private:
    struct Texture {
        TextureFormat format;
        SurfaceExtent extent;
        std::uint32_t layers;
        std::uint32_t mips;
        std::uint64_t bytes;
    };
    struct Stream {
        std::uint32_t stride;
        bool perInstance;
    };
    struct Pipeline {
        std::uint32_t uniformSize;
        std::vector<TextureSlot> textures;
        std::vector<Stream> streams;
        ColorTarget color;
        DepthMode depth;
    };

    DeviceState state_;
    Error lastError_;
    DeviceInfo info_;
    HandlePool<std::size_t, BufferTag> buffers_;
    HandlePool<Texture, TextureTag> textures_;
    HandlePool<std::vector<TextureSlot>, TextureSetTag> sets_;
    HandlePool<Pipeline, PipelineTag> pipelines_;
    std::uint64_t bytes_{0};
    SurfaceExtent surface_;
    std::uint32_t uniformBytes_{0};
    std::uint32_t vertexBytes_{0};
    std::uint32_t storageBytes_{0};
    bool inFrame_{false};
    bool inPass_{false};
    ColorTarget passColor_{ColorTarget::None};
    bool passDepth_{false};
    std::uint64_t frames_{0};
    std::uint32_t pending_{0};
};

} // namespace frontier::rhi
