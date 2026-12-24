#pragma once

#include "frontier/gameplay/gang.h"

#include <memory>
#include <vector>

namespace frontier {

/// Everything that shoots, breaks or explodes, and how it hurts the player. It knows nothing of
/// the story: the game tells it when to start, and asks how it stands.
class Gunfight {
public:
    static constexpr int kSticks = 3;

    enum class Phase : std::uint8_t {
        Quiet,   ///< Nobody is waiting.
        Waiting, ///< The gang is in place and has not attacked.
        Fighting,
        Chasing, ///< Only the leader is left, and he is riding away.
        Beaten,  ///< He is on his knees.
        Dead     ///< He was shot after giving up.
    };

    /// The player, as far as bullets care.
    struct Shooter {
        Target target;
        Vec3 muzzle{0.0F};
    };
    struct Trigger {
        bool fire{false};
        bool reload{false};
        bool throwStick{false};
        Ray look; ///< From the camera through the middle of the view.
    };
    /// What happened to the player in a step.
    struct Harm {
        float damage{0.0F};
        Vec3 thrown{0.0F}; ///< Not zero when a blast knocks the player off their feet.
    };

    explicit Gunfight(std::shared_ptr<const TerrainField> field)
        : site_(BuildAmbush(*field)), slope_(field), gang_(std::move(field)) {}

    /// Lightning hits the ground.
    void Strike(PhysicsWorld& physics, const Vec3& at) { wreckage_.Strike(physics, at, effects_); }
    [[nodiscard]] Effects& Sights() noexcept { return effects_; }
    [[nodiscard]] Wreckage& Loose() noexcept { return wreckage_; }
    [[nodiscard]] const Wreckage& Loose() const noexcept { return wreckage_; }
    [[nodiscard]] const Gang& Outlaws() const noexcept { return gang_; }
    [[nodiscard]] const FightSite& Site() const noexcept { return site_; }
    [[nodiscard]] const Effects& Sights() const noexcept { return effects_; }
    [[nodiscard]] const Revolver& Gun() const noexcept { return revolver_; }
    [[nodiscard]] int Sticks() const noexcept { return sticks_; }
    void GiveSticks() { sticks_ = kSticks; }

    [[nodiscard]] const Avalanche& Slope() const noexcept { return slope_; }
    /// Where the next fight will be.
    void SetSite(FightSite site) { site_ = std::move(site); }
    /// Builds the barricade and puts the gang behind it. Also starts over after a defeat.
    [[nodiscard]] Result<void> Prepare(PhysicsWorld& physics);
    /// Nobody to fight, only those who ride along.
    [[nodiscard]] Result<void> PrepareParty(PhysicsWorld& physics, const Gang::Party& party,
                                            const Vec3& near) {
        return gang_.SpawnParty(physics, party, near);
    }
    void Join(PhysicsWorld& physics, Friend who) { gang_.Join(physics, who); }
    void SetShape(BodyShape shape) { gang_.SetShape(std::move(shape)); }
    void Attack() { gang_.Attack(); }
    void Release(PhysicsWorld& physics, bool captive) { gang_.Release(physics, captive); }
    void Disperse(PhysicsWorld& physics) { gang_.Clear(physics); }

    Harm Step(const Shooter& player, const Trigger& trigger, PhysicsWorld& physics,
              const Wreckage::Ready& ready, float seconds);

    [[nodiscard]] Phase GetPhase() const;
    /// Real seconds of slow motion that the last step earned.
    [[nodiscard]] float Drama() const noexcept { return drama_; }

    // Counters, for sound and the crosshair.
    [[nodiscard]] std::uint32_t Shots() const noexcept { return shots_; }
    [[nodiscard]] std::uint32_t GangShots() const noexcept { return gangShots_; }
    [[nodiscard]] std::uint32_t Hits() const noexcept { return hits_; }
    [[nodiscard]] std::uint32_t Reloads() const noexcept { return reloads_; }

private:
    void Shoot(const Shooter& player, const Ray& look, PhysicsWorld& physics);
    void Strike(const Vec3& at, const Vec3& direction, BodyHandle body, PhysicsWorld& physics);

    FightSite site_;
    Avalanche slope_;
    Gang gang_;
    Wreckage wreckage_;
    Effects effects_;
    Revolver revolver_;
    int sticks_{0};
    float drama_{0.0F};
    std::uint32_t shots_{0};
    std::uint32_t gangShots_{0};
    std::uint32_t hits_{0};
    std::uint32_t reloads_{0};
};

} // namespace frontier
