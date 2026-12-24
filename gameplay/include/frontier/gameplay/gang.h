#pragma once

#include "frontier/gameplay/effects.h"
#include "frontier/gameplay/figure.h"
#include "frontier/gameplay/gunplay.h"
#include "frontier/gameplay/player.h"
#include "frontier/gameplay/tumble.h"
#include "frontier/gameplay/wreckage.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace frontier {

/// The ground prepared for the ambush: a barricade across the road at the ford, a lookout tower,
/// and where everyone waits.
struct AmbushSite {
    static constexpr std::uint32_t kTower = 1;

    std::vector<Thing> things;
    std::vector<Vec3> gunmen;
    Vec3 lookout{0.0F};
    std::vector<Vec3> riders;
    Vec3 leader{0.0F};
    std::vector<Vec3> escape; ///< The way the leader runs.
    Vec3 center{0.0F};
};
[[nodiscard]] AmbushSite BuildAmbush(const TerrainField& field);

/// Who the gang is shooting at.
struct Target {
    Vec3 position{0.0F}; ///< Feet, or hooves.
    Vec3 chest{0.0F};
    Vec3 velocity{0.0F};
    bool mounted{false};
    bool standing{true}; ///< Nobody shoots someone who is already down.
};

/// A bullet from one of the gang.
struct GangShot {
    Vec3 muzzle{0.0F};
    Vec3 end{0.0F};
    Vec3 direction{0.0F};
    bool hit{false};
    BodyHandle body; ///< What it struck instead.
};

/// Where things are on a body as it is drawn, which depends on the models in use.
struct BodyShape {
    std::function<Pose(const AnimalMotion&)> seat{SaddleSeat}; ///< Relative to the horse.
    std::function<Vec3(const HumanDraw&)> muzzle{MuzzleOf};    ///< Of the revolver, in the world.
};

/// Silas Cole and the people who ride with him.
class Gang {
public:
    enum class Mood : std::uint8_t {
        Waiting,
        Fighting,
        Running, ///< The leader, when the fight is lost.
        Down,
        Beaten, ///< The leader, on his knees.
        Captive,
        Leaving
    };
    using Ready = std::function<bool(const Vec3&)>;

    explicit Gang(std::shared_ptr<const TerrainField> field) : field_(std::move(field)) {}

    void SetShape(BodyShape shape) { shape_ = std::move(shape); }
    [[nodiscard]] Result<void> Spawn(PhysicsWorld& physics, const AmbushSite& site);
    /// Only the leader, on his horse and tied, for a game that continues after the fight.
    [[nodiscard]] Result<void> SpawnCaptive(PhysicsWorld& physics, const Vec3& near);
    void Clear(PhysicsWorld& physics);
    [[nodiscard]] bool Empty() const noexcept { return outlaws_.empty(); }

    void Attack();
    /// The leader's fate once he is beaten: ride along as a prisoner, or ride away.
    void Release(PhysicsWorld& physics, bool captive);

    void Step(const Target& target, const Wreckage& wreckage, PhysicsWorld& physics,
              const Ready& ready, float seconds);

    struct Hit {
        std::size_t outlaw{0};
        bool horse{false};
        LimbHit where;
    };
    [[nodiscard]] std::optional<Hit> Trace(const Ray& ray, float slack) const;
    void Shoot(const Hit& hit, const Vec3& direction, PhysicsWorld& physics);
    void Blast(const Explosion& explosion, PhysicsWorld& physics);
    /// A galloping horse goes through people on foot.
    void Trample(const Vec3& position, const Vec3& velocity, PhysicsWorld& physics);

    [[nodiscard]] const std::vector<GangShot>& Shots() const noexcept { return shots_; }
    /// Still in the fight, the leader included.
    [[nodiscard]] std::size_t Standing() const;
    /// The chest of the nearest outlaw who is out of cover and still fights.
    [[nodiscard]] std::optional<Vec3> Nearest(const Vec3& from) const;
    [[nodiscard]] std::optional<Mood> LeaderMood() const;
    [[nodiscard]] Vec3 LeaderPosition() const;
    [[nodiscard]] bool LeaderDead() const noexcept { return leaderDead_; }
    /// Counts people and horses going down, for effects.
    [[nodiscard]] std::uint32_t Falls() const noexcept { return falls_; }
    void CollectObstacles(const Vec3& near, std::vector<Obstacle>& out) const;

    void Draw(std::vector<HumanDraw>& people, std::vector<HorseDraw>& horses, float alpha,
              float seconds) const;

private:
    enum class Role : std::uint8_t { Gunman, Lookout, Rider, Leader };
    struct Outlaw {
        Role role{Role::Gunman};
        Mood mood{Mood::Waiting};
        HumanLook look;
        Vec3 coat{0.1F};
        std::unique_ptr<Walker> walker;
        std::unique_ptr<Walker> horse; ///< Empty for those on foot.
        bool mounted{false};
        float health{100.0F};
        float horseHealth{100.0F};
        std::optional<HumanTumble> body;
        std::optional<HorseTumble> horseBody;
        float down{0.0F}; ///< Seconds since the fall.
        std::optional<HumanLimbs> riseFrom;
        std::optional<HorseLimbs> horseRiseFrom;
        float rise{1.0F}; ///< 0 to 1 while getting up.
        float timer{0.0F};
        int burst{0}; ///< Shots left before hiding again.
        bool peeking{false};
        float aim{0.0F};
        float crouch{0.0F};
        float recoil{0.0F};
        float flinch{0.0F};
        float aimYaw{0.0F};
        float aimPitch{0.0F};
        float turn{1.0F}; ///< Which way round this rider circles.
        std::size_t waypoint{0};
        float running{0.0F};
    };

    [[nodiscard]] Result<Outlaw*> Add(PhysicsWorld& physics, Role role, const Vec3& at,
                                      bool mounted);
    [[nodiscard]] static AnimalMotion Gait(const Outlaw& outlaw, float alpha, float seconds);
    [[nodiscard]] HumanDraw DrawnOf(const Outlaw& outlaw, float alpha, float seconds) const;
    [[nodiscard]] HumanLimbs LimbsOf(const Outlaw& outlaw, float alpha, float seconds) const;
    [[nodiscard]] static HorseLimbs HorseLimbsOf(const Outlaw& outlaw, float alpha, float seconds);
    [[nodiscard]] static HumanMotion MotionOf(const Outlaw& outlaw, float alpha, float seconds);
    [[nodiscard]] static Vec3 PositionOf(const Outlaw& outlaw);

    void Drop(Outlaw& outlaw, const Vec3& velocity, PhysicsWorld& physics);
    void DropHorse(Outlaw& outlaw, const Vec3& extra, PhysicsWorld& physics);
    void StandUp(Outlaw& outlaw, PhysicsWorld& physics);
    void StepFighter(Outlaw& outlaw, const Target& target, PhysicsWorld& physics, float seconds);
    void StepRide(Outlaw& outlaw, const Target& target, PhysicsWorld& physics, float seconds);
    void StepDown(Outlaw& outlaw, PhysicsWorld& physics, float seconds);
    void FireAt(Outlaw& outlaw, const Target& target, const PhysicsWorld& physics);
    /// The clearest heading towards a goal.
    [[nodiscard]] Vec2 Steer(const Vec3& from, const Vec2& toGoal,
                             const PhysicsWorld& physics) const;

    std::shared_ptr<const TerrainField> field_;
    BodyShape shape_;
    std::vector<Vec3> escape_;
    std::vector<Outlaw> outlaws_;
    std::vector<GangShot> shots_;
    Random random_{1881};
    float quiet_{0.0F}; ///< Until anyone may fire again, so that shots never pile up.
    std::uint32_t falls_{0};
    bool leaderDead_{false};
};

} // namespace frontier
