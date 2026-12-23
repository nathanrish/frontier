#pragma once

#include "frontier/core/error.h"
#include "frontier/core/handle.h"
#include "frontier/platform/platform.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

/// FRONTIER rendering hardware interface (ADR-009). No backend types appear here.
namespace frontier::rhi {

using BufferHandle = Handle<struct BufferTag>;
using TextureHandle = Handle<struct TextureTag>;
using PipelineHandle = Handle<struct PipelineTag>;

enum class BufferUsage : std::uint8_t { Vertex, Index };

struct BufferDesc {
    std::string_view label;
    BufferUsage usage{BufferUsage::Vertex};
    std::span<const std::byte> data; ///< Copied during creation. Size must be a multiple of 4.
};

enum class TextureFormat : std::uint8_t { Rgba8Unorm, Depth24Plus };

struct TextureDesc {
    std::string_view label;
    TextureFormat format{TextureFormat::Depth24Plus};
    SurfaceExtent extent;
};

enum class VertexFormat : std::uint8_t { Float32x2, Float32x3, Float32x4 };

struct VertexAttribute {
    VertexFormat format{VertexFormat::Float32x3};
    std::uint32_t offset{0};
    std::uint32_t location{0};
};

/// Pipelines draw indexed triangle lists into the surface with a depth buffer. The shader must
/// export `vs_main` and `fs_main`, and read uniforms from group 0, binding 0.
struct PipelineDesc {
    std::string_view label;
    std::string_view wgsl;
    std::uint32_t vertexStride{0};
    std::span<const VertexAttribute> attributes;
    std::uint32_t uniformSize{0}; ///< Bytes passed to each DrawIndexed call.
};

struct PassDesc {
    std::array<float, 4> clearColor{0.0F, 0.0F, 0.0F, 1.0F};
    TextureHandle depth;
};

struct DrawDesc {
    PipelineHandle pipeline;
    BufferHandle vertices;
    BufferHandle indices; ///< 32-bit indices.
    std::uint32_t indexCount{0};
    std::span<const std::byte> uniforms;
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
/// still alive at destruction are released with the device.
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
    [[nodiscard]] virtual Result<PipelineHandle> CreatePipeline(const PipelineDesc& desc) = 0;
    virtual void Destroy(BufferHandle handle) = 0;
    virtual void Destroy(TextureHandle handle) = 0;
    virtual void Destroy(PipelineHandle handle) = 0;

    [[nodiscard]] virtual Result<void> ConfigureSurface(SurfaceExtent extent) = 0;

    /// Frame order: BeginFrame, any number of DrawIndexed, EndFrame. When BeginFrame fails the
    /// frame is skipped and EndFrame must not be called.
    [[nodiscard]] virtual Result<void> BeginFrame(const PassDesc& pass) = 0;
    [[nodiscard]] virtual Result<void> DrawIndexed(const DrawDesc& draw) = 0;
    virtual void EndFrame() = 0;

    /// GPU time of the most recently measured frame in milliseconds, or a negative value when
    /// unsupported or not yet available.
    [[nodiscard]] virtual double LastGpuFrameMs() const noexcept = 0;

    /// Test hook: forces device loss so the recovery path can be exercised.
    virtual void SimulateLoss() = 0;
};

using DeviceFactory = std::function<std::unique_ptr<IDevice>()>;

} // namespace frontier::rhi
