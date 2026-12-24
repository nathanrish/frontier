#include "frontier/browser/browser_platform.h"

#include <emscripten/emscripten.h>
#include <emscripten/heap.h>
#include <emscripten/html5.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

namespace frontier {

namespace {

std::optional<Key> ToKey(std::string_view code) {
    constexpr std::array<std::pair<std::string_view, Key>, 18> kKeys{{{"KeyW", Key::W},
                                                                      {"KeyA", Key::A},
                                                                      {"KeyS", Key::S},
                                                                      {"KeyD", Key::D},
                                                                      {"KeyQ", Key::Q},
                                                                      {"KeyE", Key::E},
                                                                      {"KeyF", Key::F},
                                                                      {"KeyG", Key::G},
                                                                      {"KeyH", Key::H},
                                                                      {"KeyR", Key::R},
                                                                      {"KeyT", Key::T},
                                                                      {"Space", Key::Space},
                                                                      {"ShiftLeft", Key::Shift},
                                                                      {"ShiftRight", Key::Shift},
                                                                      {"ArrowUp", Key::Up},
                                                                      {"ArrowDown", Key::Down},
                                                                      {"ArrowLeft", Key::Left},
                                                                      {"ArrowRight", Key::Right}}};
    for (const auto& [name, key] : kKeys) {
        if (name == code) {
            return key;
        }
    }
    return std::nullopt;
}

} // namespace

BrowserPlatform::BrowserPlatform(std::string canvasSelector) : canvas_(std::move(canvasSelector)) {}

BrowserPlatform::~BrowserPlatform() {
    Shutdown();
}

void BrowserPlatform::SetVisibilityListener(std::function<void(bool)> listener) {
    visibilityListener_ = std::move(listener);
}

Result<void> BrowserPlatform::Initialize() {
    double width = 0.0;
    double height = 0.0;
    if (emscripten_get_element_css_size(canvas_.c_str(), &width, &height) !=
        EMSCRIPTEN_RESULT_SUCCESS) {
        return std::unexpected(Error{.code = ErrorCode::PlatformFailure,
                                     .subsystem = "browser",
                                     .message = "canvas not found",
                                     .recoverability = Recoverability::Fatal,
                                     .resource = canvas_,
                                     .context = {}});
    }
    initialized_ = true;

    const auto onKeyDown = [](int, const EmscriptenKeyboardEvent* event, void* self) {
        return static_cast<BrowserPlatform*>(self)->OnKey(*event, true);
    };
    const auto onKeyUp = [](int, const EmscriptenKeyboardEvent* event, void* self) {
        return static_cast<BrowserPlatform*>(self)->OnKey(*event, false);
    };
    const auto onMouse = [](int type, const EmscriptenMouseEvent* event, void* self) {
        return static_cast<BrowserPlatform*>(self)->OnMouse(type, *event);
    };
    const auto onWheel = [](int, const EmscriptenWheelEvent* event, void* self) {
        return static_cast<BrowserPlatform*>(self)->OnWheel(*event);
    };
    const auto onBlur = [](int, const EmscriptenFocusEvent*, void* self) {
        static_cast<BrowserPlatform*>(self)->input_.ReleaseAll();
        return false;
    };
    const auto onVisibility = [](int, const EmscriptenVisibilityChangeEvent* event, void* raw) {
        auto* self = static_cast<BrowserPlatform*>(raw);
        self->input_.ReleaseAll();
        if (self->visibilityListener_) {
            self->visibilityListener_(!event->hidden);
        }
        return false;
    };

    const auto onLock = [](int, const EmscriptenPointerlockChangeEvent* event, void* self) {
        static_cast<BrowserPlatform*>(self)->pointerLocked_ = event->isActive;
        return false;
    };

    // Release events are taken from the window, so a drag that ends outside the canvas still ends.
    const char* window = EMSCRIPTEN_EVENT_TARGET_WINDOW;
    emscripten_set_keydown_callback(window, this, false, onKeyDown);
    emscripten_set_keyup_callback(window, this, false, onKeyUp);
    emscripten_set_mousedown_callback(canvas_.c_str(), this, false, onMouse);
    emscripten_set_mouseup_callback(window, this, false, onMouse);
    emscripten_set_mousemove_callback(window, this, false, onMouse);
    emscripten_set_wheel_callback(canvas_.c_str(), this, false, onWheel);
    emscripten_set_blur_callback(window, this, false, onBlur);
    emscripten_set_visibilitychange_callback(this, false, onVisibility);
    emscripten_set_pointerlockchange_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, this, false,
                                              onLock);
    return {};
}

void BrowserPlatform::Shutdown() noexcept {
    if (!initialized_) {
        return;
    }
    initialized_ = false;
    const char* window = EMSCRIPTEN_EVENT_TARGET_WINDOW;
    emscripten_set_keydown_callback(window, nullptr, false, nullptr);
    emscripten_set_keyup_callback(window, nullptr, false, nullptr);
    emscripten_set_mousedown_callback(canvas_.c_str(), nullptr, false, nullptr);
    emscripten_set_mouseup_callback(window, nullptr, false, nullptr);
    emscripten_set_mousemove_callback(window, nullptr, false, nullptr);
    emscripten_set_wheel_callback(canvas_.c_str(), nullptr, false, nullptr);
    emscripten_set_blur_callback(window, nullptr, false, nullptr);
    emscripten_set_visibilitychange_callback(nullptr, false, nullptr);
    emscripten_set_pointerlockchange_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, nullptr, false,
                                              nullptr);
}

double BrowserPlatform::NowSeconds() const noexcept {
    return emscripten_get_now() / 1000.0;
}

SurfaceExtent BrowserPlatform::GetSurfaceExtent() const noexcept {
    double width = 0.0;
    double height = 0.0;
    if (emscripten_get_element_css_size(canvas_.c_str(), &width, &height) !=
        EMSCRIPTEN_RESULT_SUCCESS) {
        return {};
    }
    const double scale = emscripten_get_device_pixel_ratio();
    return {static_cast<std::uint32_t>(std::max(0.0, std::round(width * scale))),
            static_cast<std::uint32_t>(std::max(0.0, std::round(height * scale)))};
}

InputState BrowserPlatform::SampleInput() noexcept {
    const InputState sampled = input_;
    input_.ClearDeltas();
    return sampled;
}

PlatformMemory BrowserPlatform::Memory() const noexcept {
    return {emscripten_get_heap_size(), emscripten_get_heap_max()};
}

bool BrowserPlatform::OnKey(const EmscriptenKeyboardEvent& event, bool down) {
    const auto key = ToKey(event.code);
    if (!key) {
        return false;
    }
    // Leave browser shortcuts such as Ctrl+W alone, but never miss a release.
    if (down && (event.ctrlKey || event.metaKey || event.altKey)) {
        return false;
    }
    if (input_.IsDown(*key) != down) {
        input_.Set(*key, down);
        ++input_.eventCount;
    }
    return true;
}

bool BrowserPlatform::OnMouse(int type, const EmscriptenMouseEvent& event) {
    if (type == EMSCRIPTEN_EVENT_MOUSEMOVE) {
        if (input_.pointerDown || pointerLocked_) {
            input_.pointerDeltaX += static_cast<float>(event.movementX);
            input_.pointerDeltaY += static_cast<float>(event.movementY);
            ++input_.eventCount;
        }
        return false;
    }
    const bool down = type == EMSCRIPTEN_EVENT_MOUSEDOWN;
    if (event.button == 2 && input_.secondaryDown != down) {
        input_.secondaryDown = down;
        ++input_.eventCount;
    }
    if (event.button != 0) {
        return false;
    }
    input_.clicked = input_.clicked || (down && pointerLocked_);
    if (down && lockPointer_ && !pointerLocked_) {
        // The browser may refuse; dragging still turns the camera then.
        emscripten_request_pointerlock(canvas_.c_str(), false);
    }
    if (input_.pointerDown != down) {
        input_.pointerDown = down;
        ++input_.eventCount;
    }
    return false;
}

bool BrowserPlatform::OnWheel(const EmscriptenWheelEvent& event) {
    // Browsers report wheel movement in pixels, lines or pages; normalise to about one per notch.
    const double unit = event.deltaMode == DOM_DELTA_PIXEL  ? 100.0
                        : event.deltaMode == DOM_DELTA_LINE ? 3.0
                                                            : 1.0;
    input_.wheelDelta += static_cast<float>(event.deltaY / unit);
    ++input_.eventCount;
    return true;
}

} // namespace frontier
