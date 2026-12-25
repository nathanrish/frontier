#pragma once

#include "frontier/gameplay/avalanche.h"
#include "frontier/gameplay/effects.h"
#include "frontier/gameplay/figure.h"
#include "frontier/gameplay/gunplay.h"
#include "frontier/gameplay/high_camp.h"
#include "frontier/gameplay/player.h"
#include "frontier/gameplay/train.h"
#include "frontier/gameplay/tumble.h"
#include "frontier/gameplay/wreckage.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace frontier {

/// Who leads them: Silas Cole at the ford, Boone Tully at the mine, Hollis Vane on the train.
enum class Chief : std::uint8_t { Cole, Tully, Vane };
/// Those on the player's side.
enum class Friend : std::uint8_t { Ruth, Cole };

/// The ground prepared for a fight: what is built there, and where everyone waits.
struct FightSite {
    static constexpr std::uint32_t kTower = 1;
    static constexpr std::uint32_t kPowderStore = 2;
    // 3 is the bridge, which stands whether there is a fight or not.

    Chief chief{Chief::Cole};

    std::vector<Thing> things;
    std::vector<Vec3> gunmen;
    std::optional<Vec3> lookout; ///< On the tower.
    std::vector<Vec3> riders;
    std::optional<Vec3> tully; ///< As one of the gunmen.
    Vec3 leader{0.0F};
    std::vector<Vec3> escape; ///< The way the leader runs.
    Vec3 center{0.0F};
    std::optional<Vec3> ruth;
    std::optional<Vec3> cole; ///< As a friend.
    std::optional<SnowSlope> slope;
};
/// A barricade across the road at the ford, and a lookout tower.
[[nodiscard]] FightSite BuildAmbush(const TerrainField& field);

/// What the player did about Cole changes who is at the mine.
struct CampCrew {
    bool avengers{false}; ///< More of them, because Cole was shot.
    bool horses{true};    ///< Not when Cole has let them loose.
    bool cole{false};     ///< He is there to help.
};
/// The old mine below the snow slope.
[[nodiscard]] FightSite BuildCampSite(const TerrainField& field, const HighCamp& camp,
                                      const CampCrew& crew);

/// What the player did before changes who is on the train.
struct TrainCrew {
    bool tully{false};  ///< He got down from the mountain by himself.
    bool warned{false}; ///< Tully talked, and two of the guards thought better of it.
    bool cole{false};   ///< Rides along to help.
};
/// The guards on the train, while it stands at the halt.
[[nodiscard]] FightSite BuildTrainSite(const TerrainField& field, const Train& train,
                                       const TrainCrew& crew);

/// Who the gang is shooting at.
struct Target {
    Vec3 position{0.0F}; ///< Feet, or hooves.
    Vec3 chest{0.0F};
    Vec3 velocity{0.0F};
    Vec3 carried{0.0F}; ///< The part of it that shooters on the same train do not notice.
    bool mounted{false};
    bool standing{true}; ///< Nobody shoots someone who is already down.
    bool hidden{false};  ///< Those who wait do not know where to look.
    float sight{95.0F};  ///< How far anyone can see to shoot.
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

/// The people the player fights, their leader, and those who come along to help.
class Gang {
public:
    enum class Mood : std::uint8_t {
        Waiting,
        Fighting,
        Running, ///< The leader, when the fight is lost.
        Down,
        Beaten,  ///< The leader, on his knees.
        Captive, ///< Rides along, as a prisoner or as a friend.
        Leaving,
        Idle ///< A friend who waits to be met.
    };
    using Ready = std::function<bool(const Vec3&)>;

    explicit Gang(std::shared_ptr<const TerrainField> field) : field_(std::move(field)) {}

    void SetShape(BodyShape shape) { shape_ = std::move(shape); }
    [[nodiscard]] Result<void> Spawn(PhysicsWorld& physics, const FightSite& site);
    /// Who rides with the player, for a game that continues after a fight.
    struct Party {
        std::optional<Chief> captive;
        bool ruth{false};
        bool cole{false};
    };
    [[nodiscard]] Result<void> SpawnParty(PhysicsWorld& physics, const Party& party,
                                          const Vec3& near);
    void Clear(PhysicsWorld& physics);
    [[nodiscard]] bool Empty() const noexcept { return outlaws_.empty(); }

    void Attack();
    /// A friend gets on their horse and comes along.
    void Join(PhysicsWorld& physics, Friend who);
    /// Where a friend waits to be met. Empty when they are not there, or already ride along.
    [[nodiscard]] std::optional<Vec3> Waiting(Friend who) const;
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
    /// Snow, or anything else that carries people off.
    void Sweep(const std::function<Vec3(const Vec3&)>& push, PhysicsWorld& physics);
    /// A galloping horse goes through people on foot.
    void Trample(const Vec3& position, const Vec3& velocity, PhysicsWorld& physics);

    [[nodiscard]] const std::vector<GangShot>& Shots() const noexcept { return shots_; }
    /// Still in the fight, the leader included.
    [[nodiscard]] std::size_t Standing() const;
    /// The chest of the nearest outlaw who is out of cover and still fights.
    [[nodiscard]] std::optional<Vec3> Nearest(const Vec3& from, bool withLeader = true) const;
    [[nodiscard]] std::optional<Mood> LeaderMood() const;
    [[nodiscard]] Vec3 LeaderPosition() const;
    [[nodiscard]] bool LeaderDead() const noexcept { return leaderDead_; }
    /// Counts people and horses going down, for effects.
    [[nodiscard]] std::uint32_t Falls() const noexcept { return falls_; }
    void CollectObstacles(const Vec3& near, std::vector<Obstacle>& out) const;

    void Draw(std::vector<HumanDraw>& people, std::vector<HorseDraw>& horses, float alpha,
              float seconds) const;

private:
    enum class Role : std::uint8_t { Gunman, Lookout, Rider, Leader, Ruth, Cole, Tully };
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
    /// Out of the fight for good, whatever happens around them.
    [[nodiscard]] static bool Settled(const Outlaw& outlaw) { return outlaw.mood >= Mood::Captive; }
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
    /// Cole, when he has come to help.
    void StepFriend(Outlaw& outlaw, PhysicsWorld& physics, float seconds);
    void StepDown(Outlaw& outlaw, PhysicsWorld& physics, float seconds);
    void FireAt(Outlaw& outlaw, const Target& target, const PhysicsWorld& physics);
    /// The clearest heading towards a goal.
    [[nodiscard]] Vec2 Steer(const Vec3& from, const Vec2& toGoal,
                             const PhysicsWorld& physics) const;

    std::shared_ptr<const TerrainField> field_;
    BodyShape shape_;
    Chief chief_{Chief::Cole};
    std::vector<Vec3> escape_;
    std::vector<Outlaw> outlaws_;
    std::vector<GangShot> shots_;
    Random random_{1881};
    float quiet_{0.0F}; ///< Until anyone may fire again, so that shots never pile up.
    std::uint32_t falls_{0};
    bool leaderDead_{false};
};

} // namespace frontier
