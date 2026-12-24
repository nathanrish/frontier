#pragma once

#include "frontier/graphics/renderer.h"

#include <array>
#include <string_view>

namespace frontier {

/// Each value is 0 to 1 unless it says otherwise.
struct Weather {
    float clouds{0.15F};
    float rain{0.0F}; ///< Or snow, where it is cold enough.
    float fog{0.0F};
    float wind{0.25F}; ///< Above 1 in the worst storms.
    float dust{0.0F};
    float thunder{0.0F};
    float warmth{0.0F}; ///< Degrees above or below the usual.
};

struct WeatherPreset {
    std::string_view name;
    Weather weather;
};

inline constexpr std::size_t kWeatherPresets = 8;
/// Where the wind blows to, along x and z.
inline constexpr Vec2 kWindDirection{0.9F, 0.42F};

/// clear, cloudy, rain, storm, fog, heat, dust, blizzard. Saved games hold the index.
[[nodiscard]] const std::array<WeatherPreset, kWeatherPresets>& WeatherPresets();
[[nodiscard]] Weather Blend(const Weather& from, const Weather& to, float amount);

/// Sun or moon, sky, ambient light, fog and exposure for a time of day (hours, 0 to 24).
[[nodiscard]] Environment EvaluateEnvironment(double hour, const Weather& weather, double seconds,
                                              float wetness);

} // namespace frontier
