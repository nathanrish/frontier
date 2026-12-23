#pragma once

#include "frontier/platform/platform.h"

#include <functional>
#include <string>

struct EmscriptenKeyboardEvent;
struct EmscriptenMouseEvent;
struct EmscriptenWheelEvent;

namespace frontier {

/// Browser integration over Emscripten's HTML5 API. Callbacks arrive on the main thread, between
/// frames. The object must not move while initialized, because the browser holds its address.
class BrowserPlatform final : public IPlatform {
public:
    explicit BrowserPlatform(std::string canvasSelector);
    ~BrowserPlatform() override;

    /// Called when the page is hidden (false) or shown again (true).
    void SetVisibilityListener(std::function<void(bool)> listener);

    /// Hides the pointer and reads its raw movement after a click on the canvas.
    void SetPointerLock(bool enabled) noexcept { lockPointer_ = enabled; }

    [[nodiscard]] std::string_view Name() const noexcept override { return "browser"; }
    [[nodiscard]] Result<void> Initialize() override;
    void Shutdown() noexcept override;
    [[nodiscard]] double NowSeconds() const noexcept override;
    [[nodiscard]] SurfaceExtent GetSurfaceExtent() const noexcept override;
    [[nodiscard]] InputState SampleInput() noexcept override;
    [[nodiscard]] PlatformMemory Memory() const noexcept override;

private:
    bool OnKey(const EmscriptenKeyboardEvent& event, bool down);
    bool OnMouse(int type, const EmscriptenMouseEvent& event);
    bool OnWheel(const EmscriptenWheelEvent& event);

    std::string canvas_;
    std::function<void(bool)> visibilityListener_;
    InputState input_;
    bool initialized_{false};
    bool lockPointer_{false};
    bool pointerLocked_{false};
};

} // namespace frontier
