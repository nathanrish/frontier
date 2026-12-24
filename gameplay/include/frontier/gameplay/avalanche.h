#pragma once

#include "frontier/gameplay/effects.h"
#include "frontier/gameplay/terrain_field.h"
#include "frontier/gameplay/wreckage.h"

#include <memory>
#include <optional>
#include <utility>

namespace frontier {

/// A slope with more snow on it than it can hold.
struct SnowSlope {
    Vec2 top{0.0F};
    Vec2 direction{1.0F, 0.0F}; ///< Downhill. Unit length.
    float length{100.0F};       ///< How far the snow runs, seen from above.
    float halfWidth{15.0F};
    Vec3 weakest{0.0F}; ///< A blast near here sets it off.
    float reach{25.0F};
    float lowest{0.0F}; ///< Blasts below this height do nothing.
};

/// The snow coming down. It carries off whatever is loose, and everyone in its way.
class Avalanche {
public:
    explicit Avalanche(std::shared_ptr<const TerrainField> field) : field_(std::move(field)) {}

    /// Loads the slope again, or takes it away.
    void Prepare(const std::optional<SnowSlope>& slope);
    /// Something exploded. True when that brings the slope down.
    bool Shake(const Vec3& blast);
    void Step(PhysicsWorld& physics, Wreckage& wreckage, Effects& effects, float seconds);

    [[nodiscard]] bool Moving() const noexcept { return moving_; }
    /// How fast the snow carries something at a place. Zero where there is none.
    [[nodiscard]] Vec3 Push(const Vec3& at) const;

private:
    [[nodiscard]] Vec3 At(const SnowSlope& slope, float along, float across) const;

    std::shared_ptr<const TerrainField> field_;
    std::optional<SnowSlope> slope_;
    bool moving_{false};
    float front_{0.0F}; ///< Metres from the top.
    float speed_{0.0F};
    float due_{0.0F}; ///< Clouds and lumps still to be made.
    Random random_{53};
};

} // namespace frontier
