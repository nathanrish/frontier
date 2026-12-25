#include "frontier/gameplay/player.h"

#include <cmath>
#include <numbers>

namespace frontier {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kTau = 2.0F * kPi;

float WrapAngle(float angle) {
    return std::remainder(angle, kTau);
}

float Approach(float value, float target, float maxStep) {
    return value + std::clamp(target - value, -maxStep, maxStep);
}

} // namespace

Motion Blend(const Motion& from, const Motion& to, float amount) {
    return {glm::mix(from.position, to.position, amount),
            from.yaw + (WrapAngle(to.yaw - from.yaw) * amount)};
}

float TurnTowards(float yaw, float target, float maxStep) {
    return WrapAngle(yaw + std::clamp(WrapAngle(target - yaw), -maxStep, maxStep));
}

float YawOf(const Vec2& direction) {
    return std::atan2(-direction.x, -direction.y);
}

Walker::Tuning HumanTuning() {
    return {};
}

Walker::Tuning HorseTuning() {
    return {.body = {.radius = 0.55F,
                     .height = 1.9F,
                     .maxSlope = glm::radians(46.0F),
                     .stepHeight = 0.5F,
                     .mass = 450.0F},
            .walkSpeed = 6.0F,
            .runSpeed = 13.5F,
            .acceleration = 8.0F,
            .turnRate = 2.9F,
            .jumpSpeed = 6.6F,
            .swimSpeed = 2.6F,
            .floatDepth = 1.25F,
            .strideLength = 1.4F,
            .strideGrowth = 0.32F,
            .steers = true};
}

Result<Walker> Walker::Create(PhysicsWorld& physics, const Tuning& tuning, const Motion& start) {
    const auto body = physics.AddCharacter(tuning.body, start.position);
    if (!body) {
        return std::unexpected(body.error());
    }
    return Walker(tuning, *body, start);
}

void Walker::Teleport(PhysicsWorld& physics, const Motion& target) {
    physics.Teleport(body_, target.position);
    current_ = previous_ = target;
    velocity_ = carried_ = Vec2{0.0F};
    impact_ = speed_ = 0.0F;
    swimming_ = false;
}

void Walker::Launch(PhysicsWorld& physics, const Motion& from, const Vec3& velocity,
                    const Vec2& carried) {
    Teleport(physics, from);
    physics.Teleport(body_, from.position, velocity);
    carried_ = carried;
    velocity_ = Vec2{velocity.x, velocity.z} - carried;
    grounded_ = false;
}

float Walker::PhaseAt(float alpha) const {
    return std::lerp(previousPhase_, phase_, alpha);
}

float Walker::Stride() const noexcept {
    if (speed_ <= tuning_.walkSpeed) {
        return speed_ / tuning_.walkSpeed;
    }
    return 1.0F + ((speed_ - tuning_.walkSpeed) / (tuning_.runSpeed - tuning_.walkSpeed));
}

void Walker::Step(PhysicsWorld& physics, const MoveIntent& intent,
                  std::span<const Obstacle> obstacles, float stepSeconds) {
    previous_ = current_;
    previousPhase_ = phase_;

    // Water is at height 0. Two thresholds stop the state flickering at the edge.
    const float depth = -current_.position.y;
    swimming_ = depth > tuning_.floatDepth - (swimming_ ? 0.10F : 0.0F);

    float speed = (intent.run ? tuning_.runSpeed : tuning_.walkSpeed) * intent.pace;
    if (swimming_) {
        speed = tuning_.swimSpeed;
    } else if (depth > 0.0F) {
        speed *= 1.0F - (0.55F * std::min(depth / tuning_.floatDepth, 1.0F));
    }
    const float amount = std::min(glm::length(intent.direction), 1.0F);
    Vec2 desired = amount > 0.01F ? intent.direction * speed : Vec2{0.0F};
    if (tuning_.steers && amount > 0.01F) {
        const Vec2 facing{-std::sin(current_.yaw), -std::cos(current_.yaw)};
        const float along = glm::dot(facing, intent.direction) / amount;
        desired = facing * (speed * amount * std::max(0.18F, along));
    }
    if (!grounded_ && !swimming_) {
        desired += intent.wind * 3.0F;
    } else if (amount > 0.01F) {
        desired += intent.wind;
    }
    for (const Obstacle& obstacle : obstacles) {
        const Vec2 offset{current_.position.x - obstacle.position.x,
                          current_.position.z - obstacle.position.z};
        const float distance = glm::length(offset);
        const float reach = obstacle.radius + tuning_.body.radius;
        if (distance < reach && distance > 0.001F &&
            std::abs(current_.position.y - obstacle.position.y) < 2.0F) {
            const Vec2 away = offset / distance;
            desired -= away * std::min(glm::dot(desired, away), 0.0F);
            desired += away * (reach - distance) * 4.0F;
        }
    }
    const float grip = grounded_ || swimming_ ? 1.0F : 0.3F;
    const Vec2 change = desired - velocity_;
    const float maxChange = tuning_.acceleration * grip * stepSeconds;
    const float changeLength = glm::length(change);
    velocity_ += changeLength > maxChange ? change * (maxChange / changeLength) : change;

    if (intent.facing) {
        current_.yaw = TurnTowards(current_.yaw, *intent.facing, tuning_.turnRate * stepSeconds);
    } else if (amount > 0.01F) {
        current_.yaw =
            TurnTowards(current_.yaw, YawOf(intent.direction), tuning_.turnRate * stepSeconds);
    }
    CharacterMove move;
    move.velocity = Velocity();
    move.floating = swimming_;
    move.jump = intent.jump && grounded_ && !swimming_;
    if (swimming_) {
        move.velocity.y = std::clamp((depth - tuning_.floatDepth) * 3.0F, -1.5F, 1.5F);
    } else if (move.jump) {
        move.velocity.y = tuning_.jumpSpeed;
    }
    const CharacterState state = physics.Move(body_, move, stepSeconds);
    const Vec2 moved =
        Vec2{state.position.x - current_.position.x, state.position.z - current_.position.z} -
        (carried_ * stepSeconds);
    current_.position = state.position;
    grounded_ = state.grounded;
    impact_ = 0.0F;
    if (grounded_ || swimming_) {
        // In the air they keep the speed of what they left. Landing on something else shows.
        const Vec2 under =
            grounded_ ? Vec2{state.groundVelocity.x, state.groundVelocity.z} : Vec2{0.0F};
        impact_ = glm::distance(carried_, under);
        velocity_ += carried_ - under;
        carried_ = under;
    }
    // Measured, not requested, so legs stop when a wall does.
    const float measured = glm::length(moved) / stepSeconds;
    speed_ += (measured - speed_) * std::min(1.0F, 12.0F * stepSeconds);
    if (speed_ < 0.05F) {
        speed_ = 0.0F;
    }

    airTime_ = grounded_ || swimming_ ? 0.0F : airTime_ + stepSeconds;
    airborne_ = Approach(airborne_, airTime_ > 0.12F ? 1.0F : 0.0F, 6.0F * stepSeconds);
    swimBlend_ = Approach(swimBlend_, swimming_ ? 1.0F : 0.0F, 3.0F * stepSeconds);

    // Longer steps at speed keep the cadence believable.
    const float stride = Stride();
    const float length =
        tuning_.strideGrowth > 0.0F
            ? tuning_.strideLength + (tuning_.strideGrowth * speed_)
            : tuning_.strideLength * (1.0F + (0.75F * std::max(stride - 1.0F, 0.0F)) +
                                      (0.25F * std::min(stride, 1.0F)));
    phase_ += speed_ * stepSeconds / length * kTau;
    const auto beats = [](float phase) { return static_cast<int>(std::floor(phase / kPi)); };
    if (grounded_ && speed_ > 0.4F && beats(phase_) != beats(previousPhase_)) {
        ++footfalls_;
    }
    if (phase_ > 1000.0F * kTau) {
        phase_ -= 1000.0F * kTau;
        previousPhase_ -= 1000.0F * kTau;
    }
}

void FollowCamera::Turn(float yawDelta, float pitchDelta) {
    yaw_ = WrapAngle(yaw_ + yawDelta);
    pitch_ = std::clamp(pitch_ + pitchDelta, -1.25F, 0.65F);
}

void FollowCamera::Zoom(float notches) {
    zoom_ = std::clamp(zoom_ * std::exp(notches * 0.12F), 0.55F, 2.2F);
}

void FollowCamera::Update(Camera& camera, const Vec3& target, bool mounted, bool aiming,
                          const PhysicsWorld& physics, const TerrainField& field,
                          float deltaSeconds) {
    camera.yaw = yaw_;
    camera.pitch = pitch_;
    height_ = Approach(height_, mounted ? 2.35F : 1.55F, 3.0F * deltaSeconds);
    const Vec3 head = target + Vec3{0.0F, height_, 0.0F};
    // A little over the right shoulder, unless something is in the way.
    aim_ = Approach(aim_, aiming ? 1.0F : 0.0F, 5.0F * deltaSeconds);
    const float ease = Smoothstep(0.0F, 1.0F, aim_);
    camera.verticalFov = glm::radians(std::lerp(60.0F, 44.0F, ease));
    const float shoulder = std::lerp(mounted ? 0.0F : 0.45F, mounted ? 0.9F : 0.62F, ease);
    const float reach = std::lerp((mounted ? 6.2F : 4.2F) * zoom_, mounted ? 4.4F : 2.5F, ease);
    const Vec3 offset = (camera.Right() * shoulder) - (camera.Forward() * reach);
    const float length = glm::length(offset);
    const Vec3 direction = offset / length;
    constexpr float kMargin = 0.30F;
    float allowed = length;
    // Only scenery counts: a thrown body or a loose barrel must not pull the camera in.
    if (const auto hit =
            physics.CastRay(head, direction, length + kMargin, PhysicsWorld::RayTargets::Fixed)) {
        allowed = std::max(hit->distance - kMargin, 0.4F);
    }
    // Move in at once, and back out gently.
    distance_ = allowed < distance_
                    ? allowed
                    : distance_ + ((allowed - distance_) * std::min(1.0F, 5.0F * deltaSeconds));
    camera.position = head + (direction * distance_);
    const float floor =
        std::max(field.Height(camera.position.x, camera.position.z), 0.0F) + kMargin;
    camera.position.y = std::max(camera.position.y, floor);
}

} // namespace frontier
