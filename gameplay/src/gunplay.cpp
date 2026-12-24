#include "frontier/gameplay/gunplay.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace frontier {

namespace {

constexpr float kCooldown = 0.30F;
constexpr float kReload = 1.7F;

/// Distance along the ray to a capsule from `a` to `b`, or nothing when it misses.
std::optional<float> HitCapsule(const Ray& ray, const Vec3& a, const Vec3& b, float radius) {
    const Vec3 along = b - a;
    const Vec3 offset = ray.origin - a;
    const float dd = glm::dot(along, along);
    const float rd = glm::dot(ray.direction, along);
    const float divisor = dd - (rd * rd);
    const float share =
        divisor > 1e-6F
            ? (glm::dot(offset, along) - (rd * glm::dot(offset, ray.direction))) / divisor
            : 0.0F;
    const Vec3 nearest = a + (along * std::clamp(share, 0.0F, 1.0F));
    const float distance = glm::dot(nearest - ray.origin, ray.direction);
    if (distance < 0.0F) {
        return std::nullopt;
    }
    const float miss = glm::distance(ray.origin + (ray.direction * distance), nearest);
    if (miss > radius) {
        return std::nullopt;
    }
    return std::max(0.0F, distance - std::sqrt((radius * radius) - (miss * miss)));
}

struct LimbShape {
    Vec3 from;
    Vec3 to;
    float radius;
};

template <std::size_t N>
std::optional<LimbHit> HitLimbs(const std::array<Pose, N>& limbs,
                                const std::array<LimbShape, N>& shapes, const Ray& ray,
                                float slack) {
    std::optional<LimbHit> nearest;
    for (std::size_t i = 0; i < N; ++i) {
        const auto distance =
            HitCapsule(ray, limbs[i].position + (limbs[i].rotation * shapes[i].from),
                       limbs[i].position + (limbs[i].rotation * shapes[i].to),
                       shapes[i].radius + slack);
        if (distance && (!nearest || *distance < nearest->distance)) {
            nearest = LimbHit{*distance, i};
        }
    }
    return nearest;
}

constexpr LimbShape kArm{{0.0F, 0.0F, 0.0F}, {0.0F, -0.28F, 0.0F}, 0.06F};
constexpr LimbShape kThigh{{0.0F, 0.0F, 0.0F}, {0.0F, -0.43F, 0.0F}, 0.09F};
constexpr LimbShape kShin{{0.0F, 0.0F, 0.0F}, {0.0F, -0.45F, 0.0F}, 0.07F};
constexpr std::array<LimbShape, std::tuple_size_v<HumanLimbs>> kHuman{
    LimbShape{{0.0F, -0.05F, 0.0F}, {0.0F, 0.08F, 0.0F}, 0.17F},
    LimbShape{{0.0F, 0.12F, 0.0F}, {0.0F, 0.45F, 0.0F}, 0.19F},
    LimbShape{{0.0F, 0.10F, 0.0F}, {0.0F, 0.20F, 0.0F}, 0.13F},
    kArm,
    kArm,
    kThigh,
    kShin,
    kArm,
    kArm,
    kThigh,
    kShin};
constexpr LimbShape kHorseLeg{{0.0F, 0.0F, 0.0F}, {0.0F, -0.50F, 0.0F}, 0.08F};
constexpr std::array<LimbShape, std::tuple_size_v<HorseLimbs>> kHorse{
    LimbShape{{0.0F, 0.0F, -0.55F}, {0.0F, 0.0F, 0.60F}, 0.34F},
    LimbShape{{0.0F, 0.05F, -0.05F}, {0.0F, 0.62F, -0.50F}, 0.17F},
    kHorseLeg,
    kHorseLeg,
    kHorseLeg,
    kHorseLeg,
    kHorseLeg,
    kHorseLeg,
    kHorseLeg,
    kHorseLeg};

} // namespace

std::optional<LimbHit> HitHuman(const HumanLimbs& limbs, const Ray& ray, float slack) {
    return HitLimbs(limbs, kHuman, ray, slack);
}

std::optional<LimbHit> HitHorse(const HorseLimbs& limbs, const Ray& ray, float slack) {
    return HitLimbs(limbs, kHorse, ray, slack);
}

float BulletDamage(HumanLimb limb) {
    switch (limb) {
    case HumanLimb::Head: return 150.0F;
    case HumanLimb::Hips:
    case HumanLimb::Chest: return 58.0F;
    default: return 36.0F;
    }
}

void Revolver::Step(float seconds) {
    cooldown_ = std::max(0.0F, cooldown_ - seconds);
    if (reload_ > 0.0F) {
        reload_ -= seconds;
        if (reload_ <= 0.0F) {
            reload_ = 0.0F;
            loaded_ = kChambers;
        }
    }
}

bool Revolver::Fire() {
    if (cooldown_ > 0.0F || reload_ > 0.0F) {
        return false;
    }
    if (loaded_ == 0) {
        Reload();
        return false;
    }
    --loaded_;
    cooldown_ = kCooldown;
    return true;
}

void Revolver::Reload() {
    if (reload_ <= 0.0F && loaded_ < kChambers) {
        reload_ = kReload;
    }
}

float Revolver::Recoil() const noexcept {
    return cooldown_ / kCooldown;
}

void Vitality::Step(float seconds) {
    if (!Alive()) {
        return;
    }
    calm_ += seconds;
    if (calm_ > 4.5F) {
        health_ = std::min(100.0F, health_ + (14.0F * seconds));
    }
}

void Vitality::Hurt(float amount) {
    health_ = std::max(0.0F, health_ - amount);
    calm_ = 0.0F;
}

} // namespace frontier
