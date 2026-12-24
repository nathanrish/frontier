#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace frontier {

/// Physical keys, independent of keyboard layout.
enum class Key : std::uint8_t {
    W,
    A,
    S,
    D,
    Q,
    E,
    F,
    G,
    H,
    R,
    T,
    Space,
    Shift,
    Up,
    Down,
    Left,
    Right,
    Count
};

/// Input sampled once per frame. Deltas cover the time since the previous sample.
struct InputState {
    std::array<bool, static_cast<std::size_t>(Key::Count)> keys{};
    /// Went down since the previous sample, even if it is already up again.
    std::array<bool, static_cast<std::size_t>(Key::Count)> pressed{};
    bool pointerDown{false};
    bool secondaryDown{false}; ///< The right button.
    /// Clicked since the previous sample, while the view already had the mouse. The click that
    /// hands the mouse over does not count.
    bool clicked{false};
    float pointerDeltaX{0.0F}; ///< CSS pixels, only while the pointer is held or locked.
    float pointerDeltaY{0.0F};
    float wheelDelta{0.0F};      ///< Positive scrolls down, in notches.
    std::uint64_t eventCount{0}; ///< Total input events accepted since startup.

    [[nodiscard]] bool IsDown(Key key) const noexcept {
        return keys[static_cast<std::size_t>(key)];
    }
    [[nodiscard]] bool WasPressed(Key key) const noexcept {
        return pressed[static_cast<std::size_t>(key)];
    }
    void Set(Key key, bool down) noexcept {
        const auto index = static_cast<std::size_t>(key);
        pressed[index] = pressed[index] || (down && !keys[index]);
        keys[index] = down;
    }
    void ClearDeltas() noexcept {
        pointerDeltaX = pointerDeltaY = wheelDelta = 0.0F;
        clicked = false;
        pressed.fill(false);
    }
    /// Releases everything, for example on focus loss, when key-up events will never arrive.
    void ReleaseAll() noexcept {
        keys.fill(false);
        pointerDown = secondaryDown = false;
        ClearDeltas();
    }
};

} // namespace frontier
