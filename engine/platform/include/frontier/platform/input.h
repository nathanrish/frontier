#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace frontier {

/// Physical keys, independent of keyboard layout.
enum class Key : std::uint8_t { W, A, S, D, Q, E, Shift, Up, Down, Left, Right, Count };

/// Input sampled once per frame. Deltas cover the time since the previous sample.
struct InputState {
    std::array<bool, static_cast<std::size_t>(Key::Count)> keys{};
    bool pointerDown{false};
    float pointerDeltaX{0.0F}; ///< CSS pixels, only while the pointer is held.
    float pointerDeltaY{0.0F};
    float wheelDelta{0.0F};      ///< Positive scrolls down, in notches.
    std::uint64_t eventCount{0}; ///< Total input events accepted since startup.

    [[nodiscard]] bool IsDown(Key key) const noexcept {
        return keys[static_cast<std::size_t>(key)];
    }
    void Set(Key key, bool down) noexcept { keys[static_cast<std::size_t>(key)] = down; }
    void ClearDeltas() noexcept { pointerDeltaX = pointerDeltaY = wheelDelta = 0.0F; }
    /// Releases everything, for example on focus loss, when key-up events will never arrive.
    void ReleaseAll() noexcept {
        keys.fill(false);
        pointerDown = false;
        ClearDeltas();
    }
};

} // namespace frontier
