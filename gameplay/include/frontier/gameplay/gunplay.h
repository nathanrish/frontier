#pragma once

#include "frontier/gameplay/rigs.h"

#include <cstddef>
#include <optional>

namespace frontier {

struct Ray {
    Vec3 origin{0.0F};
    Vec3 direction{0.0F, 0.0F, -1.0F}; ///< Unit length.
};

/// Where a bullet meets a body.
struct LimbHit {
    float distance{0.0F};
    std::size_t limb{0};
};
/// `slack` widens every limb, which makes far targets fair.
[[nodiscard]] std::optional<LimbHit> HitHuman(const HumanLimbs& limbs, const Ray& ray, float slack);
[[nodiscard]] std::optional<LimbHit> HitHorse(const HorseLimbs& limbs, const Ray& ray, float slack);
/// What a revolver does to a person, out of 100.
[[nodiscard]] float BulletDamage(HumanLimb limb);

/// Six shots, then a reload.
class Revolver {
public:
    static constexpr int kChambers = 6;

    void Step(float seconds);
    /// True when a bullet leaves the barrel. Pulling the trigger on an empty cylinder reloads.
    bool Fire();
    void Reload();
    [[nodiscard]] int Loaded() const noexcept { return loaded_; }
    [[nodiscard]] bool Reloading() const noexcept { return reload_ > 0.0F; }
    [[nodiscard]] float Recoil() const noexcept;

private:
    int loaded_{kChambers};
    float cooldown_{0.0F};
    float reload_{0.0F};
};

/// Health that comes back after a while out of danger.
class Vitality {
public:
    void Step(float seconds);
    void Hurt(float amount);
    void Restore() { *this = {}; }
    [[nodiscard]] float Health() const noexcept { return health_; }
    [[nodiscard]] bool Alive() const noexcept { return health_ > 0.0F; }

private:
    float health_{100.0F};
    float calm_{0.0F}; ///< Seconds since the last wound.
};

} // namespace frontier
