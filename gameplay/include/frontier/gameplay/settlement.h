#pragma once

#include "frontier/gameplay/high_camp.h"
#include "frontier/gameplay/terrain_field.h"
#include "frontier/graphics/mesh.h"
#include "frontier/physics/physics_world.h"

#include <array>
#include <vector>

namespace frontier {

/// Everything placed by hand: the town of Dry Creek, the wrecked mail wagon and the old mine. Built
/// once in world space from the terrain, and never changed afterwards.
struct Settlement {
    static constexpr std::size_t kMailItems = 4;

    MeshData buildings;
    MeshData windows; ///< Drawn separately, because it glows after dark.
    MeshData wagon;
    MeshData mine;
    std::vector<PlacedShape> colliders;
    std::vector<Vec3> lamps;
    std::vector<Vec3> doors; ///< On the street side, where townsfolk come and go.
    std::vector<Vec3> crates;
    std::vector<Vec3> barrels;
    Vec3 windmillHub{0.0F};
    Vec3 townFire{0.0F};
    Vec3 wagonFire{0.0F};
    Vec3 wagonPosition{0.0F};
    std::array<Vec3, kMailItems> mail{}; ///< The satchel first, then the letters.
    HighCamp camp;
    Vec3 marshal{0.0F};
    float marshalYaw{0.0F};
    Vec3 playerStart{0.0F};
    float playerYaw{0.0F};
    Vec3 horseStart{0.0F};
    float horseYaw{0.0F};
};

[[nodiscard]] Settlement BuildSettlement(const TerrainField& field);

} // namespace frontier
