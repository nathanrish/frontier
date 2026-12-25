#pragma once

#include "frontier/gameplay/climate.h"

#include <cstdint>
#include <string_view>

namespace frontier {

/// Decides what the weather does: holds one kind for a few minutes, then drifts to another that
/// suits the place, the hour and the day.
class WeatherDirector {
public:
    /// "auto" changes over time; any preset name fixes the weather.
    explicit WeatherDirector(std::string_view setting, std::uint64_t seed = 11);

    /// `calm` keeps extreme weather from starting by itself.
    void Step(float stepSeconds, const Clock& clock = {}, const Place& place = {},
              bool calm = false);
    /// Jumps straight to a preset, for loading a saved game. Ignored when the weather is fixed.
    void Restore(std::size_t preset);
    /// The player's own choice: moves on to the next kind, wherever and whenever it is.
    void Advance();

    /// The story asks for a kind of weather. It comes within half a minute, stays a while, and the
    /// player can still move on from it. Ignored when the weather is fixed.
    void Summon(std::string_view name);

    [[nodiscard]] const Weather& Current() const noexcept { return current_; }
    [[nodiscard]] float Wetness() const noexcept { return wetness_; }
    [[nodiscard]] float Flash() const noexcept { return flash_; } ///< Lightning, 0 to 1.
    [[nodiscard]] std::uint32_t Thunderclaps() const noexcept { return thunderclaps_; }
    /// Counts flashes near enough for the lightning to hit the ground in sight.
    [[nodiscard]] std::uint32_t Strikes() const noexcept { return strikes_; }
    /// The height above which snow lies.
    [[nodiscard]] float SnowLine() const noexcept { return snowLine_; }
    /// Metres a second along x and z, with gusts.
    [[nodiscard]] Vec2 Wind() const;
    [[nodiscard]] std::size_t Preset() const noexcept { return target_; }
    [[nodiscard]] std::string_view Name() const { return WeatherPresets()[target_].name; }
    /// For the player. What falls depends on how cold it is.
    [[nodiscard]] std::string_view Title(float temperature) const;

private:
    void ChooseNext(const Clock& clock, const Place& place, bool calm);
    void StepLightning(float stepSeconds);
    void StepGround(float stepSeconds, const Clock& clock, const Place& place);

    bool automatic_{true};
    bool settled_{false}; ///< The snow line has been worked out.
    Random random_;
    std::size_t target_{0};
    Weather from_;
    Weather current_;
    float change_{1.0F}; ///< Progress of the current transition.
    float changeSeconds_{28.0F};
    float holdSeconds_{150.0F};
    float wetness_{0.0F};
    float snowLine_{1000.0F};
    float gustTime_{0.0F};
    float flash_{0.0F};
    float nextFlash_{12.0F};
    float thunderDelay_{-1.0F};
    std::uint32_t thunderclaps_{0};
    std::uint32_t strikes_{0};
};

/// How likely each preset is, in their order, at a place and time. Not normalised.
[[nodiscard]] std::array<float, kWeatherPresets> WeatherChances(const Clock& clock,
                                                                const Place& place);

} // namespace frontier
