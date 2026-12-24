#pragma once

#include "frontier/core/math.h"

#include <cstdint>
#include <span>

namespace frontier {

/// The shape of the map as pure functions of position. The map is 4 km across, centred on the
/// town, with water at height 0 and mountains around the edge. Immutable, so any thread may read
/// it, and every system that needs the ground (rendering, physics, placement) gets one answer.
class TerrainField {
public:
    static constexpr float kHalfExtent = 2048.0F;
    static constexpr float kTownHeight = 9.0F;
    static constexpr float kFordZ = 30.0F;
    static constexpr float kRiverHalfWidth = 14.0F;

    [[nodiscard]] float Height(float x, float z) const;
    /// Finite-difference normal; step is the sampling distance in metres.
    [[nodiscard]] Vec3 Normal(float x, float z, float step = 1.0F) const;
    [[nodiscard]] Vec3 Ground(float x, float z) const { return {x, Height(x, z), z}; }

    /// Vertex colour: linear albedo, and rockiness in w.
    [[nodiscard]] Vec4 Surface(float x, float z, float height, const Vec3& normal) const;

    [[nodiscard]] static float RiverCenter(float z);
    /// Distance to the middle of the river.
    [[nodiscard]] static float RiverDistance(float x, float z);
    [[nodiscard]] static float RoadDistance(float x, float z);
    /// 0 in green country, 1 in desert.
    [[nodiscard]] float Aridity(float x, float z) const;
    /// 0 to 1: how much of the ground trees should cover.
    [[nodiscard]] float Forest(float x, float z) const;

    /// Metres to the old miners' trail, or to the clearing it ends in. Negative inside the
    /// clearing.
    [[nodiscard]] static float TrailDistance(float x, float z);
    /// Points along the trail, from the road up into the western mountains.
    [[nodiscard]] static std::span<const Vec2> Trail();
    /// Points along the main road, west to east.
    [[nodiscard]] static std::span<const Vec2> Road();
};

/// Gradient noise in about [-1, 1].
[[nodiscard]] float Noise(float x, float z, std::uint32_t seed);
/// Sum of octaves, each half as strong and twice as fine.
[[nodiscard]] float FractalNoise(float x, float z, int octaves, std::uint32_t seed);

} // namespace frontier
