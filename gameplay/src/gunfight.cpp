#include "frontier/gameplay/gunfight.h"

#include <algorithm>
#include <cmath>

namespace frontier {

namespace {

constexpr float kRange = 170.0F;
constexpr float kGangDamage = 12.0F;
constexpr Vec3 kEarth{0.400F, 0.310F, 0.210F};
constexpr Vec3 kCoatDust{0.230F, 0.110F, 0.090F};

} // namespace

Result<void> Gunfight::Prepare(PhysicsWorld& physics) {
    const Vec3 center = site_.center;
    wreckage_.Clear(physics, [&center](const Thing& thing) {
        return glm::distance(thing.current.position, center) < 80.0F;
    });
    for (const Thing& thing : site_.things) {
        wreckage_.Add(thing);
    }
    slope_.Prepare(site_.slope);
    return gang_.Spawn(physics, site_);
}

Gunfight::Phase Gunfight::GetPhase() const {
    const auto leader = gang_.LeaderMood();
    if (!leader) {
        return Phase::Quiet;
    }
    if (gang_.LeaderDead()) {
        return Phase::Dead;
    }
    switch (*leader) {
    case Gang::Mood::Waiting: return Phase::Waiting;
    case Gang::Mood::Running: return Phase::Chasing;
    case Gang::Mood::Captive:
    case Gang::Mood::Leaving: return Phase::Quiet;
    // He may be thrown from his horse while others still fight.
    case Gang::Mood::Beaten: return gang_.Standing() == 0 ? Phase::Beaten : Phase::Fighting;
    default: return Phase::Fighting;
    }
}

void Gunfight::Strike(const Vec3& at, const Vec3& direction, BodyHandle body,
                      PhysicsWorld& physics) {
    if (!wreckage_.Shoot(physics, body, at, direction, effects_)) {
        const bool water = at.y < 0.05F;
        if (water) {
            effects_.Splash(at);
        } else {
            effects_.Dust(at, -direction + Vec3{0.0F, 0.8F, 0.0F}, kEarth, 7, 2.4F);
        }
    }
}

void Gunfight::Shoot(const Shooter& player, const Ray& look, PhysicsWorld& physics) {
    ++shots_;
    // The bullet starts level with the player, so nothing behind them can stop it.
    Ray ray = look;
    ray.origin += look.direction *
                  std::max(0.0F, glm::dot(player.target.chest - look.origin, look.direction));
    const auto wall = physics.CastRay(ray.origin, ray.direction, kRange);
    const auto outlaw = gang_.Trace(ray, 0.06F);
    const float wallDistance = wall ? wall->distance : kRange;
    Vec3 end = ray.origin + (ray.direction * wallDistance);
    if (outlaw && outlaw->where.distance < wallDistance + 0.25F) {
        end = ray.origin + (ray.direction * outlaw->where.distance);
        ++hits_;
        gang_.Shoot(*outlaw, ray.direction, physics);
        effects_.Dust(end, -ray.direction, kCoatDust, 7, 2.2F);
    } else if (wall) {
        Strike(end, ray.direction, wall->body, physics);
    }
    const Vec3 barrel = glm::normalize(end - player.muzzle);
    effects_.Gunshot(player.muzzle, barrel);
    effects_.Tracer(player.muzzle, end);
    effects_.Shake(0.10F);
}

Gunfight::Harm Gunfight::Step(const Shooter& player, const Trigger& trigger, PhysicsWorld& physics,
                              const Wreckage::Ready& ready, float seconds) {
    Harm harm;
    drama_ = 0.0F;
    const Phase before = GetPhase();
    const std::uint32_t fallsBefore = gang_.Falls();

    const bool reloading = revolver_.Reloading();
    revolver_.Step(seconds);
    if (trigger.reload) {
        revolver_.Reload();
    }
    if (trigger.fire && revolver_.Fire()) {
        Shoot(player, trigger.look, physics);
    }
    reloads_ += revolver_.Reloading() && !reloading ? 1U : 0U;
    if (trigger.throwStick && sticks_ > 0) {
        --sticks_;
        wreckage_.Throw(
            player.target.chest + (trigger.look.direction * 0.7F) + Vec3{0.0F, 0.35F, 0.0F},
            (trigger.look.direction * 15.0F) + Vec3{0.0F, 5.0F, 0.0F} + player.target.velocity);
    }

    wreckage_.Step(physics, ready, effects_, seconds);
    for (const Explosion& explosion : wreckage_.Explosions()) {
        gang_.Blast(explosion, physics);
        if (slope_.Shake(explosion.center)) {
            drama_ = 1.4F;
        }
        const Vec3 offset = player.target.chest - explosion.center;
        const float distance = glm::length(offset);
        effects_.Shake(std::clamp(1.3F - (distance * 0.014F), 0.0F, 1.0F));
        const float strength = 1.0F - (distance / explosion.reach);
        if (strength > 0.0F && player.target.standing) {
            harm.damage += 75.0F * strength;
            if (strength > 0.25F) {
                harm.thrown =
                    ((offset / std::max(distance, 0.3F) * 8.0F) + Vec3{0.0F, 7.0F, 0.0F}) *
                    (0.5F + strength);
            }
        }
    }
    slope_.Step(physics, wreckage_, effects_, seconds);
    if (slope_.Moving()) {
        const auto push = [this](const Vec3& at) { return slope_.Push(at); };
        gang_.Sweep(push, physics);
        const Vec3 carried = push(player.target.position);
        if (glm::length(carried) > 0.0F && player.target.standing) {
            harm.damage += 45.0F;
            harm.thrown = carried;
        }
    }
    if (player.target.mounted) {
        gang_.Trample(player.target.position, player.target.velocity, physics);
    }
    if (gang_.Falls() > fallsBefore && !wreckage_.Explosions().empty()) {
        drama_ = std::max(drama_, 0.9F);
    }

    gang_.Step(player.target, wreckage_, physics, ready, seconds);
    for (const GangShot& shot : gang_.Shots()) {
        ++gangShots_;
        effects_.Gunshot(shot.muzzle, shot.direction);
        effects_.Tracer(shot.muzzle, shot.end);
        if (shot.hit) {
            harm.damage += kGangDamage;
            effects_.Shake(0.22F);
        } else if (shot.body) {
            Strike(shot.end, shot.direction, shot.body, physics);
        }
    }
    effects_.Step(seconds);
    // The leader's fall ends the chase, and deserves a look.
    if (before == Phase::Chasing && GetPhase() != Phase::Chasing) {
        drama_ = 1.3F;
    }
    return harm;
}

} // namespace frontier
