#pragma once

#include "frontier/gameplay/sky.h"
#include "frontier/gameplay/terrain_field.h"

#include <cstdint>

namespace frontier {

/// The day of the story, counted from 0, and the hour, 0 to 24.
struct Clock {
    std::uint32_t day{0};
    double hour{12.0};
};

/// What the land has to say about the weather at one spot.
struct Place {
    float height{TerrainField::kTownHeight};
    float aridity{0.0F}; ///< 0 in green country, 1 in desert.
};

/// 0 at night, 1 while the sun is well up.
[[nodiscard]] float Daylight(double hour);
/// How much warmer or colder than usual these days are, -1 to 1. Drifts from one day to the next.
[[nodiscard]] float Spell(const Clock& clock);
/// Degrees Celsius. Mountains are cold, deserts swing between hot days and cold nights.
[[nodiscard]] float Temperature(const Clock& clock, const Weather& weather, const Place& place);
/// The height above which it freezes, away from the desert.
[[nodiscard]] float FreezingHeight(const Clock& clock, const Weather& weather);
/// How much of what falls is snow, 0 to 1.
[[nodiscard]] float SnowShare(float temperature);
/// How well the ground at a height is covered, 0 to 1, when snow lies above `line`. Mirrors
/// shaders/lighting.wgsl.
[[nodiscard]] float SnowCover(float line, float height);

/// What heat and cold do to somebody out in them. Water cools and a fire warms.
class Exposure {
public:
    /// Wind and fire are 0 to 1.
    void Step(float temperature, float wind, float fire, bool wading, float seconds);
    void Clear() { *this = {}; }

    /// 0 comfortable, 1 worn out.
    [[nodiscard]] float Strain() const noexcept { return strain_; }
    [[nodiscard]] bool Freezing() const noexcept { return felt_ < 10.0F; }
    /// Share of the usual speed that is left.
    [[nodiscard]] float Pace() const noexcept { return 1.0F - (0.32F * strain_); }

private:
    float strain_{0.0F};
    float felt_{20.0F};
};

} // namespace frontier
