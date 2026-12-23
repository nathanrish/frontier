#pragma once

#include "frontier/gameplay/sky.h"

#include <cstdint>
#include <optional>
#include <string_view>

namespace frontier {

/// Decides what the weather does: holds one kind for a few minutes, then drifts to the next.
class WeatherDirector {
public:
    /// "auto" changes over time; any preset name fixes the weather.
    explicit WeatherDirector(std::string_view setting, std::uint64_t seed = 11);

    void Step(float stepSeconds);
    /// Jumps straight to a preset, for loading a saved game. Ignored when the weather is fixed.
    void Restore(std::size_t preset);

    [[nodiscard]] const Weather& Current() const noexcept { return current_; }
    [[nodiscard]] float Wetness() const noexcept { return wetness_; }
    [[nodiscard]] float Flash() const noexcept { return flash_; } ///< Lightning, 0 to 1.
    [[nodiscard]] std::uint32_t Thunderclaps() const noexcept { return thunderclaps_; }
    [[nodiscard]] std::size_t Preset() const noexcept { return target_; }
    [[nodiscard]] std::string_view Name() const { return WeatherPresets()[target_].name; }

private:
    void ChooseNext();

    static constexpr float kChangeSeconds = 28.0F;

    bool automatic_{true};
    Random random_;
    std::size_t target_{0};
    Weather from_;
    Weather current_;
    float change_{1.0F}; ///< Progress of the current transition.
    float holdSeconds_{150.0F};
    float wetness_{0.0F};
    float flash_{0.0F};
    float nextFlash_{12.0F};
    float thunderDelay_{-1.0F};
    std::uint32_t thunderclaps_{0};
};

} // namespace frontier
