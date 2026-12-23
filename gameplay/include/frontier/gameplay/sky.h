#pragma once

#include "frontier/graphics/renderer.h"

#include <array>
#include <string_view>

namespace frontier {

/// Each value is 0 to 1.
struct Weather {
    float clouds{0.15F};
    float rain{0.0F};
    float fog{0.0F};
    float wind{0.25F};
};

struct WeatherPreset {
    std::string_view name;
    Weather weather;
};

/// clear, cloudy, rain, storm, fog.
[[nodiscard]] const std::array<WeatherPreset, 5>& WeatherPresets();
[[nodiscard]] Weather Blend(const Weather& from, const Weather& to, float amount);

/// Sun or moon, sky, ambient light, fog and exposure for a time of day (hours, 0 to 24).
[[nodiscard]] Environment EvaluateEnvironment(double hour, const Weather& weather, double seconds,
                                              float wetness);

} // namespace frontier
