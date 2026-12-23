#pragma once

#include "frontier/gameplay/settlement.h"
#include "frontier/physics/physics_world.h"
#include "frontier/world/cell_streamer.h"

#include <memory>
#include <vector>

namespace frontier {

/// The solid world: terrain and props streamed around the player, plus the settlement. It never
/// depends on graphics quality.
class CollisionWorld {
public:
    static constexpr float kRadius = 130.0F;

    /// The field must be shared because background jobs may outlive this object.
    [[nodiscard]] static Result<std::unique_ptr<CollisionWorld>>
    Create(std::shared_ptr<const TerrainField> field, const Settlement& settlement);

    [[nodiscard]] PhysicsWorld& Physics() noexcept { return *physics_; }
    [[nodiscard]] const PhysicsWorld& Physics() const noexcept { return *physics_; }
    [[nodiscard]] Result<void> Stream(const Vec3& focus, JobSystem& jobs);
    /// Nothing may move at a place before this is true, or it would fall through the ground.
    [[nodiscard]] bool Ready(const Vec3& position) const;

private:
    CollisionWorld(std::unique_ptr<PhysicsWorld> physics,
                   std::shared_ptr<const TerrainField> field);

    std::unique_ptr<PhysicsWorld> physics_;
    CellStreamer<Result<StaticGeometry>, BodyHandle> cells_;
};

} // namespace frontier
