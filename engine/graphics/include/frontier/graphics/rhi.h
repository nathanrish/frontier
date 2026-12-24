#pragma once

#include "frontier/core/error.h"
#include "frontier/core/handle.h"
#include "frontier/platform/platform.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

/// FRONTIER rendering hardware interface (ADR-009). No backend types appear here.
namespace frontier::rhi {

using BufferHandle = Handle<struct BufferTag>;
using TextureHandle = Handle<struct TextureTag>;
using TextureSetHandle = Handle<struct TextureSetTag>;
using PipelineHandle = Handle<struct PipelineTag>;

enum class BufferUsage : std::uint8_t { Vertex, Index };

struct BufferDesc {
    std::string_view label;
    BufferUsage usage{BufferUsage::Vertex};
    std::span<const std::byte> data; ///< Copied during creation. Size must be a multiple of 4.
};

/// The first two can be rendered to and sampled. The others hold images filled by WriteTexture.
enum class TextureFormat : std::uint8_t { Rgba16Float, Depth32Float, Rgba8Unorm, Rgba8Srgb };

[[nodiscard]] constexpr bool IsImage(TextureFormat format) noexcept {
    return format == TextureFormat::Rgba8Unorm || format == TextureFormat::Rgba8Srgb;
}

struct TextureDesc {
    std::string_view label;
    TextureFormat format{TextureFormat::Rgba16Float};
    SurfaceExtent extent;
    std::uint32_t layers{1}; ///< Above 1 only for images, which then form a texture array.
    std::uint32_t mips{1};   ///< Above 1 only for images.
};

/// How a shader reads a texture. Slot i uses group 1, binding 2i for the texture and 2i+1 for its
/// sampler: linear clamping for Color, less-equal comparison for ShadowMap. Depth is read with
/// textureLoad, so its sampler must not be used. ImageArray is a texture array whose sampler
/// repeats and filters across mips.
enum class TextureSlot : std::uint8_t { Color, ShadowMap, Depth, ImageArray };

struct TextureBinding {
    TextureHandle texture;
    TextureSlot slot{TextureSlot::Color};
};

enum class VertexFormat : std::uint8_t {
    Float32x3,
    Float32x4,
    Unorm8x4,
    Snorm8x4,
    Unorm16x2,
    Uint8x4,
    Uint32
};

inline constexpr std::size_t kMaxStreams = 3;

struct VertexAttribute {
    VertexFormat format{VertexFormat::Float32x3};
    std::uint32_t offset{0};
    std::uint32_t location{0};
};

struct VertexStream {
    std::uint32_t stride{0};
    bool perInstance{false};
    std::span<const VertexAttribute> attributes;
};

enum class ColorTarget : std::uint8_t { None, Surface, Hdr };
enum class DepthMode : std::uint8_t { None, TestOnly, TestAndWrite };

/// Triangle-list pipeline. Uniforms are read from group 0, binding 0. Depth uses less-equal.
struct PipelineDesc {
    std::string_view label;
    std::string_view wgsl;
    std::string_view vertexEntry{"vs_main"};
    std::string_view fragmentEntry{"fs_main"}; ///< Ignored when color is None, unless cutout.
    std::span<const VertexStream> streams;     ///< At most kMaxStreams.
    std::span<const TextureSlot> textures;
    std::uint32_t uniformSize{0};
    ColorTarget color{ColorTarget::Hdr};
    DepthMode depth{DepthMode::TestAndWrite};
    bool storage{false}; ///< Vertex shaders read this frame's storage from group 0, binding 1.
    bool cullBack{true};
    bool alphaBlend{false};
    bool cutout{false};     ///< Runs the fragment entry without a colour target, to discard.
    bool shadowBias{false}; ///< Applies a slope-scaled bias, for shadow map passes.
};

struct PassDesc {
    std::string_view label;
    ColorTarget color{ColorTarget::Hdr};
    TextureHandle colorTexture; ///< Used when color is Hdr.
    std::array<float, 4> clearColor{0.0F, 0.0F, 0.0F, 1.0F};
    TextureHandle depth; ///< Invalid for no depth buffer.
};

/// A piece of per-frame memory, valid until EndFrame.
struct TransientSlice {
    std::uint32_t offset{0};
    std::uint32_t size{0};
};

struct StreamBinding {
    BufferHandle buffer;     ///< When invalid, the transient slice is used instead.
    std::uint32_t offset{0}; ///< Bytes to skip in the buffer.
    TransientSlice transient;
};

struct DrawDesc {
    PipelineHandle pipeline;
    TransientSlice uniforms;
    TextureSetHandle textures; ///< Required when the pipeline declares textures.
    std::array<StreamBinding, kMaxStreams> streams{};
    BufferHandle indices;   ///< 32-bit indices; invalid for a non-indexed draw.
    std::uint32_t count{0}; ///< Indices, or vertices for a non-indexed draw.
    std::uint32_t instances{1};
};

enum class DeviceState : std::uint8_t { Pending, Ready, Lost, Failed };

struct DeviceInfo {
    std::string backend;
    std::string vendor;
    std::string architecture;
    std::string description;
    std::uint32_t maxTextureDimension2D{0};
    bool gpuTiming{false};
};

/// GPU device. Main thread only. Creation is asynchronous: poll GetState until it leaves Pending.
/// After Lost or Failed every handle is dead, and the owner must discard the device. Resources
/// still alive at destruction are released with the device. Destroying a resource that the current
/// frame already uses is not allowed.
class IDevice {
public:
    IDevice() = default;
    IDevice(const IDevice&) = delete;
    IDevice& operator=(const IDevice&) = delete;
    virtual ~IDevice() = default;

    [[nodiscard]] virtual DeviceState GetState() const noexcept = 0;
    /// Most recent error; meaningful in Lost and Failed, and after a validation error.
    [[nodiscard]] virtual const Error& LastError() const noexcept = 0;
    /// Errors reported by the GPU since creation. Anything above zero is a defect.
    [[nodiscard]] virtual std::uint32_t ErrorCount() const noexcept = 0;
    [[nodiscard]] virtual const DeviceInfo& Info() const noexcept = 0;

    [[nodiscard]] virtual Result<BufferHandle> CreateBuffer(const BufferDesc& desc) = 0;
    [[nodiscard]] virtual Result<TextureHandle> CreateTexture(const TextureDesc& desc) = 0;
    /// Fills one mip of one layer of an image. Rows are tightly packed, four bytes per pixel.
    [[nodiscard]] virtual Result<void> WriteTexture(TextureHandle handle, std::uint32_t layer,
                                                    std::uint32_t mip,
                                                    std::span<const std::byte> pixels) = 0;
    [[nodiscard]] virtual Result<TextureSetHandle>
    CreateTextureSet(std::span<const TextureBinding> bindings) = 0;
    /// Compiles in the background. Do not draw until PendingPipelines is zero. A pipeline that
    /// cannot be compiled moves the device to Failed.
    [[nodiscard]] virtual Result<PipelineHandle> CreatePipeline(const PipelineDesc& desc) = 0;
    [[nodiscard]] virtual std::uint32_t PendingPipelines() const noexcept = 0;
    virtual void Destroy(BufferHandle handle) = 0;
    virtual void Destroy(TextureHandle handle) = 0;
    virtual void Destroy(TextureSetHandle handle) = 0;
    virtual void Destroy(PipelineHandle handle) = 0;
    /// Bytes held by live buffers and textures, not counting the surface.
    [[nodiscard]] virtual std::uint64_t ResourceBytes() const noexcept = 0;

    [[nodiscard]] virtual Result<void> ConfigureSurface(SurfaceExtent extent) = 0;

    /// Frame order: BeginFrame, then passes (BeginPass, draws, EndPass), then EndFrame. The last
    /// pass must be the only one that targets the surface. When BeginFrame fails, the frame is
    /// skipped and EndFrame must not be called.
    [[nodiscard]] virtual Result<void> BeginFrame() = 0;
    [[nodiscard]] virtual Result<TransientSlice> PushUniforms(std::span<const std::byte> data) = 0;
    [[nodiscard]] virtual Result<TransientSlice> PushVertices(std::span<const std::byte> data) = 0;
    /// Offsets are multiples of 16 bytes into one array that every shader sees whole.
    [[nodiscard]] virtual Result<TransientSlice> PushStorage(std::span<const std::byte> data) = 0;
    [[nodiscard]] virtual Result<void> BeginPass(const PassDesc& pass) = 0;
    virtual void SetViewport(std::uint32_t x, std::uint32_t y, std::uint32_t width,
                             std::uint32_t height) = 0;
    [[nodiscard]] virtual Result<void> Draw(const DrawDesc& draw) = 0;
    virtual void EndPass() = 0;
    virtual void EndFrame() = 0;

    /// GPU time of the most recently measured frame in milliseconds, or a negative value when
    /// unsupported or not yet available.
    [[nodiscard]] virtual double LastGpuFrameMs() const noexcept = 0;

    /// Test hook: forces device loss so the recovery path can be exercised.
    virtual void SimulateLoss() = 0;
};

using DeviceFactory = std::function<std::unique_ptr<IDevice>()>;

[[nodiscard]] constexpr std::uint32_t BytesPerPixel(TextureFormat format) noexcept {
    return format == TextureFormat::Rgba16Float ? 8U : 4U;
}

[[nodiscard]] constexpr SurfaceExtent MipExtent(SurfaceExtent extent, std::uint32_t mip) noexcept {
    return {std::max(1U, extent.width >> mip), std::max(1U, extent.height >> mip)};
}

[[nodiscard]] constexpr std::uint64_t TextureBytes(const TextureDesc& desc) noexcept {
    std::uint64_t pixels = 0;
    for (std::uint32_t mip = 0; mip < desc.mips; ++mip) {
        const SurfaceExtent extent = MipExtent(desc.extent, mip);
        pixels += std::uint64_t{extent.width} * extent.height;
    }
    return pixels * desc.layers * BytesPerPixel(desc.format);
}

/// Whether a description asks for something every backend supports.
[[nodiscard]] constexpr bool IsValid(const TextureDesc& desc, std::uint32_t maxSize) noexcept {
    const std::uint32_t longest = std::max(desc.extent.width, desc.extent.height);
    return desc.extent.width > 0 && desc.extent.height > 0 && longest <= maxSize &&
           desc.layers > 0 && desc.mips > 0 &&
           std::cmp_less_equal(desc.mips, std::bit_width(longest)) &&
           (IsImage(desc.format) || (desc.layers == 1 && desc.mips == 1));
}

inline constexpr std::uint32_t kUniformBudgetBytes = 128U * 1024U;
inline constexpr std::uint32_t kTransientVertexBudgetBytes = 4U * 1024U * 1024U;
inline constexpr std::uint32_t kStorageBudgetBytes = 1024U * 1024U;

} // namespace frontier::rhi
