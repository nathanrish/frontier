#pragma once

#include "frontier/gameplay/effects.h"
#include "frontier/gameplay/models.h"
#include "frontier/physics/physics_world.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace frontier {

enum class ThingKind : std::uint8_t {
    Crate,
    Barrel,
    Powder, ///< A barrel that explodes.
    Beam,
    Splinter, ///< What crates and barrels leave behind.
    Dynamite, ///< A lit stick.
    Snow      ///< A lump from an avalanche.
};

/// Something loose in the world. It has a body only while there is ground under it.
struct Thing {
    ThingKind kind{ThingKind::Crate};
    BodyTransform current;
    BodyTransform previous;
    Vec3 size{0.8F}; ///< Metres each way. Crates and barrels ignore it.
    Vec3 tint{0.5F};
    /// Built together: these stand still until one of them gives way, and then all fall.
    std::uint32_t structure{0};
    float health{30.0F};
    float life{-1.0F}; ///< Seconds left. Below zero it stays for good.
    float fuse{-1.0F}; ///< Seconds until it explodes, once lit.
    Vec3 velocity{0.0F};
    Vec3 spin{0.0F};
    BodyHandle body;
};

struct Explosion {
    Vec3 center{0.0F};
    float reach{0.0F};
};

/// Everything that can be knocked over, shot to pieces or blown up.
class Wreckage {
public:
    static constexpr float kBlastReach = 9.0F;
    static constexpr float kBlastSpeed = 17.0F;

    using Ready = std::function<bool(const Vec3&)>;

    void Add(const Thing& thing) { things_.push_back(thing); }
    /// Lights a stick and throws it.
    void Throw(const Vec3& from, const Vec3& velocity);
    void Step(PhysicsWorld& physics, const Ready& ready, Effects& effects, float seconds);
    /// A bullet. Returns false when the body is not one of these things.
    bool Shoot(PhysicsWorld& physics, BodyHandle body, const Vec3& at, const Vec3& direction,
               Effects& effects);
    void Explode(PhysicsWorld& physics, const Vec3& center, Effects& effects);
    /// Lightning: throws and breaks things as an explosion does.
    void Strike(PhysicsWorld& physics, const Vec3& at, Effects& effects);
    /// A gale pushes and rolls whatever stands loose. Metres a second along x and z.
    void Blow(PhysicsWorld& physics, const Vec2& wind, float seconds) const;
    /// Something large comes through: carries loose things along, and breaks what was built.
    void Sweep(PhysicsWorld& physics, const std::function<Vec3(const Vec3&)>& push);
    /// Removes everything `unwanted` picks.
    void Clear(PhysicsWorld& physics, const std::function<bool(const Thing&)>& unwanted);

    [[nodiscard]] bool Stands(std::uint32_t structure) const;
    /// Explosions of the last step.
    [[nodiscard]] const std::vector<Explosion>& Explosions() const noexcept { return explosions_; }
    [[nodiscard]] const std::vector<Thing>& Things() const noexcept { return things_; }
    /// Counters, for sound.
    [[nodiscard]] std::uint32_t Blasts() const noexcept { return blasts_; }
    [[nodiscard]] std::uint32_t Breaks() const noexcept { return breaks_; }

    void Draw(DrawList& list, float alpha) const;

private:
    void Burst(PhysicsWorld& physics, const Vec3& center);
    void MakeBody(PhysicsWorld& physics, Thing& thing) const;
    void Break(PhysicsWorld& physics, Thing& thing, Effects& effects);
    void Collapse(PhysicsWorld& physics, std::uint32_t structure);

    std::vector<Thing> things_;
    std::vector<Thing> splinters_; ///< Made during a step, added after it.
    std::vector<Explosion> explosions_;
    std::vector<Explosion> pending_;
    Random random_{31};
    std::uint32_t blasts_{0};
    std::uint32_t breaks_{0};
};

} // namespace frontier
