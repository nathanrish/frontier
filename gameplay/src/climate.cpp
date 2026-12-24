#include "frontier/gameplay/climate.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace frontier {

namespace {

constexpr float kMildest = 15.0F;        ///< Mean over an ordinary day in town.
constexpr float kDailySwing = 7.0F;      ///< Above it in the afternoon, below it before dawn.
constexpr float kSpellSwing = 8.0F;      ///< Between the hottest and coldest days.
constexpr float kMetresPerDegree = 9.0F; ///< The mountains here are small, so they cool quickly.

float SpellOf(std::uint32_t day) {
    if (day == 0) {
        return 0.2F; // A pleasant day to begin with.
    }
    return Random(day * 7919ULL).Range(-1.0F, 1.0F);
}

float InTown(const Clock& clock, const Weather& weather) {
    const auto turn = static_cast<float>((clock.hour - 15.0) / 12.0 * std::numbers::pi);
    // Only the sun can bring extra warmth.
    const float warmth = weather.warmth * (weather.warmth > 0.0F ? Daylight(clock.hour) : 1.0F);
    return kMildest + (kSpellSwing * Spell(clock)) + (kDailySwing * std::cos(turn)) + warmth;
}

} // namespace

float Daylight(double hour) {
    return static_cast<float>(Smoothstep(6.0F, 10.0F, static_cast<float>(hour)) *
                              (1.0F - Smoothstep(16.5F, 20.0F, static_cast<float>(hour))));
}

float Spell(const Clock& clock) {
    return std::lerp(SpellOf(clock.day), SpellOf(clock.day + 1),
                     Smoothstep(0.0F, 24.0F, static_cast<float>(clock.hour)));
}

float Temperature(const Clock& clock, const Weather& weather, const Place& place) {
    const float desert = std::lerp(-5.0F, 7.0F, Daylight(clock.hour)) * place.aridity;
    return InTown(clock, weather) + desert -
           ((place.height - TerrainField::kTownHeight) / kMetresPerDegree);
}

float FreezingHeight(const Clock& clock, const Weather& weather) {
    return TerrainField::kTownHeight + (InTown(clock, weather) * kMetresPerDegree);
}

float SnowShare(float temperature) {
    return 1.0F - Smoothstep(-0.5F, 2.0F, temperature);
}

float SnowCover(float line, float height) {
    return Smoothstep(line, line + 22.0F, height);
}

void Exposure::Step(float temperature, float wind, float fire, bool wading, float seconds) {
    felt_ = temperature - (temperature < 12.0F ? 7.0F * std::min(wind, 1.3F) : 0.0F) -
            (wading ? 14.0F : 0.0F);
    if (felt_ < 15.0F) {
        felt_ = std::min(15.0F, felt_ + (40.0F * fire));
    }
    const float heat = std::clamp((felt_ - 35.0F) / 8.0F, 0.0F, 1.0F);
    const float cold = std::clamp((-5.0F - felt_) / 12.0F, 0.0F, 1.0F);
    const float goal = std::max(heat, cold);
    // Wears a person down in a minute or two, and passes quickly once they are out of it.
    const float rate = goal > strain_ ? 0.004F + (0.014F * goal) : -0.10F;
    strain_ = rate > 0.0F ? std::min(goal, strain_ + (rate * seconds))
                          : std::max(goal, strain_ + (rate * seconds));
}

} // namespace frontier
