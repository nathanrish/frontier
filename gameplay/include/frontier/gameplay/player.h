#pragma once

#include "frontier/gameplay/collision.h"
#include "frontier/gameplay/rigs.h"
#include "frontier/graphics/camera.h"

#include <cstdint>
#include <optional>
#include <span>

namespace frontier {

/// What the player asks for this step, already turned into world directions.
struct MoveIntent {
    Vec2 direction{0.0F}; ///< X and Z, no longer than 1.
    bool run{false};
    bool jump{false};
    std::optional<float> facing{}; ///< Turns this way instead of where it is going.
    float pace{1.0F};              ///< Share of the usual speed: snow and exhaustion slow people.
    Vec2 wind{0.0F}; ///< Metres a second that a gale carries someone along. Those who stand brace.
};

/// Someone or something upright to walk around.
struct Obstacle {
    Vec3 position{0.0F};
    float radius{0.5F};
};

/// Position and heading at the last two fixed steps, blended for drawing.
struct Motion {
    Vec3 position{0.0F};
    float yaw{0.0F};
};
[[nodiscard]] Motion Blend(const Motion& from, const Motion& to, float amount);
/// Turns towards a heading by the shortest way, at most maxStep radians.
[[nodiscard]] float TurnTowards(float yaw, float target, float maxStep);
/// The heading that faces along a direction.
[[nodiscard]] float YawOf(const Vec2& direction);

/// A physics-driven walker: the player on foot, or the horse.
class Walker {
public:
    struct Tuning {
        CharacterDesc body;
        float walkSpeed{2.6F};
        float runSpeed{6.0F};
        float acceleration{14.0F};
        float turnRate{9.0F};
        float jumpSpeed{6.0F};
        float swimSpeed{1.8F};
        float floatDepth{1.30F};  ///< How far the feet are under water while swimming.
        float strideLength{1.5F}; ///< Metres per full cycle at walking pace.
        /// Seconds of movement added to each cycle. When above zero, the length grows with speed
        /// alone and `strideLength` is its value at a crawl.
        float strideGrowth{0.0F};
        bool steers{false}; ///< Moves only the way it faces, as a horse does.
    };

    [[nodiscard]] static Result<Walker> Create(PhysicsWorld& physics, const Tuning& tuning,
                                               const Motion& start);

    void Step(PhysicsWorld& physics, const MoveIntent& intent, std::span<const Obstacle> obstacles,
              float stepSeconds);
    void Teleport(PhysicsWorld& physics, const Motion& target);
    /// Throws the walker through the air from a place, over ground that moves at `carried`.
    void Launch(PhysicsWorld& physics, const Motion& from, const Vec3& velocity,
                const Vec2& carried);
    /// Takes the body out of the world. The walker must not be used afterwards.
    void Remove(PhysicsWorld& physics) const { physics.Remove(body_); }
    /// Keeps the drawn position still for a step in which Step does not run.
    void Hold() {
        previous_ = current_;
        previousPhase_ = phase_;
    }

    [[nodiscard]] const Motion& Current() const noexcept { return current_; }
    [[nodiscard]] Motion At(float alpha) const { return Blend(previous_, current_, alpha); }
    [[nodiscard]] float PhaseAt(float alpha) const;
    [[nodiscard]] float Speed() const noexcept { return speed_; }
    [[nodiscard]] Vec3 Velocity() const noexcept {
        return {velocity_.x + carried_.x, 0.0F, velocity_.y + carried_.y};
    }
    /// The part of the velocity that comes from what they stand on, or last stood on.
    [[nodiscard]] Vec3 Carried() const noexcept { return {carried_.x, 0.0F, carried_.y}; }
    /// How sharply the ground changed speed under the feet in the last step, as when somebody
    /// jumps from a train.
    [[nodiscard]] float Impact() const noexcept { return impact_; }
    [[nodiscard]] bool Grounded() const noexcept { return grounded_; }
    [[nodiscard]] bool Swimming() const noexcept { return swimming_; }
    /// Smoothed 0 to 1, for animation.
    [[nodiscard]] float Airborne() const noexcept { return airborne_; }
    [[nodiscard]] float SwimBlend() const noexcept { return swimBlend_; }
    /// 0 standing, 1 at walking speed, 2 at running speed.
    [[nodiscard]] float Stride() const noexcept;
    /// Counts footfalls, for sound.
    [[nodiscard]] std::uint32_t Footfalls() const noexcept { return footfalls_; }

private:
    Walker(const Tuning& tuning, CharacterHandle body, const Motion& start)
        : tuning_(tuning), body_(body), current_(start), previous_(start) {}

    Tuning tuning_;
    CharacterHandle body_;
    Motion current_;
    Motion previous_;
    Vec2 velocity_{0.0F}; ///< Over the ground, which may itself be moving.
    Vec2 carried_{0.0F};
    float impact_{0.0F};
    float speed_{0.0F};
    float phase_{0.0F};
    float previousPhase_{0.0F};
    float airborne_{0.0F};
    float airTime_{0.0F};
    float swimBlend_{0.0F};
    bool grounded_{true};
    bool swimming_{false};
    std::uint32_t footfalls_{0};
};

[[nodiscard]] Walker::Tuning HumanTuning();
[[nodiscard]] Walker::Tuning HorseTuning();

/// Third-person camera that orbits a point, stays out of walls, and never shows the underside of
/// the ground.
class FollowCamera {
public:
    void Reset(float yaw) {
        yaw_ = yaw;
        pitch_ = -0.16F;
    }
    void Turn(float yawDelta, float pitchDelta);
    void Zoom(float notches);
    /// Moves in over the shoulder while `aiming`.
    void Update(Camera& camera, const Vec3& target, bool mounted, bool aiming,
                const PhysicsWorld& physics, const TerrainField& field, float deltaSeconds);
    [[nodiscard]] float Yaw() const noexcept { return yaw_; }

private:
    float yaw_{0.0F};
    float pitch_{-0.16F};
    float zoom_{1.0F};
    float distance_{4.2F};
    float height_{1.55F};
    float aim_{0.0F};
};

} // namespace frontier
