#include "frontier/gameplay/collision.h"

#include "frontier/gameplay/scatter.h"
#include "frontier/gameplay/terrain_chunk.h"

#include <cmath>
#include <utility>

namespace frontier {

namespace {

Result<StaticGeometry> BuildCell(const TerrainField& field, CellCoord coord) {
    // Same vertices as the rendered chunk at full detail, so feet meet the visible ground.
    constexpr int kSide = terrain_chunk::kQuads + 1;
    constexpr float kSpacing = terrain_chunk::kSize / static_cast<float>(terrain_chunk::kQuads);
    const Vec3 origin{static_cast<float>(coord.x) * terrain_chunk::kSize, 0.0F,
                      static_cast<float>(coord.z) * terrain_chunk::kSize};
    std::vector<float> heights;
    heights.reserve(static_cast<std::size_t>(kSide) * static_cast<std::size_t>(kSide));
    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            heights.push_back(field.Height(origin.x + (static_cast<float>(x) * kSpacing),
                                           origin.z + (static_cast<float>(z) * kSpacing)));
        }
    }
    std::vector<PlacedShape> shapes;
    const ScatteredProps props = ScatterProps(field, coord);
    for (std::size_t kind = 0; kind < kPropKinds; ++kind) {
        const PropCollider collider = ColliderFor(static_cast<PropKind>(kind));
        if (collider.radius <= 0.0F) {
            continue;
        }
        for (const PropPlacement& prop : props[kind]) {
            const float half = collider.height * prop.scale * 0.5F;
            shapes.push_back({CylinderShape{collider.radius * prop.scale, half},
                              prop.position + Vec3{0.0F, half - 0.2F, 0.0F}});
        }
    }
    return PhysicsWorld::BuildGeometry(HeightFieldDesc{.origin = origin,
                                                       .spacing = kSpacing,
                                                       .side = static_cast<std::uint32_t>(kSide),
                                                       .heights = heights},
                                       shapes);
}

} // namespace

CollisionWorld::CollisionWorld(std::unique_ptr<PhysicsWorld> physics,
                               std::shared_ptr<const TerrainField> field)
    : physics_(std::move(physics)),
      cells_({.cellSize = terrain_chunk::kSize,
              .keepMargin = 64.0F,
              .maxLoading = 3,
              .maxActivationsPerUpdate = 1},
             [terrain = std::move(field)](CellCoord coord) { return BuildCell(*terrain, coord); }) {
}

Result<std::unique_ptr<CollisionWorld>>
CollisionWorld::Create(std::shared_ptr<const TerrainField> field, const Settlement& settlement) {
    auto physics = PhysicsWorld::Create();
    if (!physics) {
        return std::unexpected(physics.error());
    }
    const auto town = PhysicsWorld::BuildGeometry(std::nullopt, settlement.colliders);
    if (!town) {
        return std::unexpected(town.error());
    }
    if (const auto body = (*physics)->AddStatic(*town); !body) {
        return std::unexpected(body.error());
    }
    return std::unique_ptr<CollisionWorld>(
        new CollisionWorld(std::move(*physics), std::move(field)));
}

Result<void> CollisionWorld::Stream(const Vec3& focus, JobSystem& jobs) {
    return cells_.Update(
        {focus.x, focus.z}, kRadius, jobs,
        [this](CellCoord, Result<StaticGeometry>& geometry) -> Result<BodyHandle> {
            if (!geometry) {
                return std::unexpected(geometry.error());
            }
            return physics_->AddStatic(*geometry);
        },
        [this](BodyHandle& body) { physics_->Remove(body); });
}

bool CollisionWorld::Ready(const Vec3& position) const {
    const auto cell = [](float value) {
        return static_cast<int>(std::floor(value / terrain_chunk::kSize));
    };
    const CellState state = cells_.State({cell(position.x), cell(position.z)});
    return state == CellState::Active || state == CellState::Inactive;
}

} // namespace frontier
