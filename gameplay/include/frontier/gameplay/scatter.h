#pragma once

#include "frontier/gameplay/terrain_field.h"
#include "frontier/graphics/mesh.h"
#include "frontier/world/cell_streamer.h"

#include <array>
#include <cstdint>
#include <vector>

namespace frontier {

/// Things scattered over the land by rule rather than placed by hand.
enum class PropKind : std::uint8_t { Pine, Oak, DeadTree, Cactus, Boulder, Shrub, Count };
inline constexpr std::size_t kPropKinds = static_cast<std::size_t>(PropKind::Count);

/// Trees of a kind come in several shapes, which only differ in looks.
[[nodiscard]] constexpr int ShapesOf(PropKind kind) noexcept {
    return kind == PropKind::Oak ? 3 : kind == PropKind::Pine ? 2 : 1;
}

struct PropPlacement {
    Vec3 position{0.0F};
    float yaw{0.0F};
    float scale{1.0F};
    std::uint32_t tint{0xFF808080U};
};

using ScatteredProps = std::array<std::vector<PropPlacement>, kPropKinds>;

/// Props in one terrain chunk. The same chunk always gives the same result, whatever the quality
/// settings, so physics and rendering agree. Each list is in random order: drawing only the first
/// part of it thins the whole area evenly.
[[nodiscard]] ScatteredProps ScatterProps(const TerrainField& field, CellCoord chunk);

/// Radius and height of the solid part of a prop at scale 1; zero radius for none.
struct PropCollider {
    float radius{0.0F};
    float height{0.0F};
};
[[nodiscard]] PropCollider ColliderFor(PropKind kind);

/// Grass uses its own smaller cells, because it is only drawn close to the camera.
inline constexpr float kGrassCellSize = 24.0F;
[[nodiscard]] std::vector<Instance> ScatterGrass(const TerrainField& field, CellCoord cell);

[[nodiscard]] Instance ToInstance(const PropPlacement& placement);
/// Always the same one for the same place.
[[nodiscard]] int ShapeAt(PropKind kind, const PropPlacement& placement);

} // namespace frontier
