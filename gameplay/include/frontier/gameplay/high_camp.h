#pragma once

#include "frontier/gameplay/terrain_field.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace frontier {

/// The old mine in the western mountains where the rest of the gang hides, and the trail that leads
/// there. Places only: what stands on them is built elsewhere.
struct HighCamp {
    static constexpr std::size_t kLetters = 3;

    Vec3 trailhead{0.0F}; ///< Where the tracks leave the road.
    /// Old camp fires on the way, each with a letter beside it.
    std::array<Vec3, kLetters> fires{};
    std::array<Vec3, kLetters> letters{};
    Vec3 center{0.0F};
    Vec3 fire{0.0F}; ///< The gang's own.
    Vec3 hut{0.0F};
    Vec3 sister{0.0F};  ///< Where Ruth Cole waits.
    Vec3 brother{0.0F}; ///< Where Silas Cole waits, if he was let go.
    Vec3 powder{0.0F};  ///< The blasting powder, up on the slope.
    Vec3 lantern{0.0F};
};
[[nodiscard]] HighCamp BuildHighCamp(const TerrainField& field);

/// The tracks: from the road to the first fire, from there to the second, and so on to the camp.
[[nodiscard]] std::span<const Vec2> TrailLeg(std::size_t leg);

/// A print in the snow.
struct HoofPrint {
    Vec2 position{0.0F};
    float yaw{0.0F};
};
/// Calls `visit` for the prints of a leg that are within reach of a place. Always the same prints.
template <typename Visit>
void VisitPrints(std::size_t leg, const Vec2& near, float reach, const Visit& visit) {
    constexpr float kSpacing = 0.34F;
    const std::span<const Vec2> points = TrailLeg(leg);
    std::uint64_t index = 0;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const Vec2 along = points[i + 1] - points[i];
        const float length = glm::length(along);
        const Vec2 ahead = along / length;
        const auto count = static_cast<std::uint64_t>(length / kSpacing);
        const float nearest = glm::dot(near - points[i], ahead);
        for (std::uint64_t step = 0; step < count; ++step, ++index) {
            const float at = static_cast<float>(step) * kSpacing;
            if (std::abs(at - nearest) > reach) {
                continue;
            }
            Random random((index * 7919U) + leg);
            const Vec2 aside{-ahead.y, ahead.x};
            const Vec2 place = points[i] + (ahead * (at + random.Range(-0.2F, 0.2F))) +
                               (aside * random.Range(-1.1F, 1.1F));
            if (glm::distance(place, near) < reach) {
                visit(HoofPrint{place, std::atan2(-ahead.x, -ahead.y) + random.Range(-0.2F, 0.2F)});
            }
        }
    }
}

} // namespace frontier
