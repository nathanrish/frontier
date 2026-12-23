#pragma once

#include "frontier/core/error.h"
#include "frontier/platform/input.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace frontier {

/// Drawable size in physical pixels. Zero in either dimension means nothing can be presented.
struct SurfaceExtent {
    std::uint32_t width{0};
    std::uint32_t height{0};
    friend bool operator==(const SurfaceExtent&, const SurfaceExtent&) = default;
};

struct PlatformMemory {
    std::size_t reservedBytes{0}; ///< Address space committed to the process or WASM heap.
    std::size_t limitBytes{0};    ///< Hard ceiling; 0 when the platform has none.
};

/// Operating system or browser integration. Owned by the application entry point, outlives the
/// engine, and is used from the main thread only.
class IPlatform {
public:
    IPlatform() = default;
    IPlatform(const IPlatform&) = delete;
    IPlatform& operator=(const IPlatform&) = delete;
    virtual ~IPlatform() = default;

    [[nodiscard]] virtual std::string_view Name() const noexcept = 0;
    [[nodiscard]] virtual Result<void> Initialize() = 0;
    virtual void Shutdown() noexcept = 0;

    /// Monotonic time in seconds from an arbitrary origin.
    [[nodiscard]] virtual double NowSeconds() const noexcept = 0;
    [[nodiscard]] virtual SurfaceExtent GetSurfaceExtent() const noexcept = 0;
    /// Returns input gathered since the last call and resets the deltas.
    [[nodiscard]] virtual InputState SampleInput() noexcept = 0;
    [[nodiscard]] virtual PlatformMemory Memory() const noexcept = 0;
};

} // namespace frontier
