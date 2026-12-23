#pragma once

#include "frontier/platform/platform.h"

namespace frontier {

/// Native platform without a window. The native build does not render in M0 (ADR-017).
class HeadlessPlatform final : public IPlatform {
public:
    explicit HeadlessPlatform(SurfaceExtent extent = {1280, 720}) : extent_(extent) {}

    [[nodiscard]] std::string_view Name() const noexcept override { return "native-headless"; }
    [[nodiscard]] Result<void> Initialize() override { return {}; }
    void Shutdown() noexcept override {}
    [[nodiscard]] double NowSeconds() const noexcept override;
    [[nodiscard]] SurfaceExtent GetSurfaceExtent() const noexcept override { return extent_; }
    [[nodiscard]] InputState SampleInput() noexcept override { return {}; }
    [[nodiscard]] PlatformMemory Memory() const noexcept override { return {}; }

private:
    SurfaceExtent extent_;
};

} // namespace frontier
