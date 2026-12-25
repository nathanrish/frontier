#include "frontier/gameplay/effects.h"

#include <algorithm>
#include <cmath>

namespace frontier {

namespace {

constexpr std::size_t kMaxParticles = 520;
constexpr Vec3 kSmoke{0.300F, 0.285F, 0.265F};
constexpr Vec3 kSoot{0.060F, 0.055F, 0.050F};
constexpr Vec3 kFire{1.0F, 0.50F, 0.14F};
constexpr float kBoltSeconds = 0.38F;

Quat Along(const Vec3& direction) {
    const float length = glm::length(direction);
    if (length < 0.001F) {
        return Quat{1.0F, 0.0F, 0.0F, 0.0F};
    }
    const Vec3 forward = direction / length;
    const float flat = std::hypot(forward.x, forward.z);
    return YawRotation(std::atan2(-forward.x, -forward.z)) *
           glm::angleAxis(std::atan2(forward.y, flat), Vec3{1.0F, 0.0F, 0.0F});
}

} // namespace

void Effects::Add(Particle particle) {
    if (particles_.size() < kMaxParticles) {
        particle.seed = random_.Unit();
        particles_.push_back(particle);
    }
}

Vec3 Effects::Scatter(float amount) {
    return {random_.Range(-amount, amount), random_.Range(-amount, amount),
            random_.Range(-amount, amount)};
}

void Effects::Clear() {
    particles_.clear();
    flashes_.clear();
    bolts_.clear();
    shake_ = 0.0F;
}

void Effects::Step(float seconds) {
    step_ = seconds;
    shake_ = std::max(0.0F, shake_ - (1.6F * seconds));
    for (Particle& p : particles_) {
        p.age += seconds;
        p.velocity.y -= p.weight * seconds;
        p.velocity *= std::max(0.0F, 1.0F - (p.drag * seconds));
        p.position += p.velocity * seconds;
        p.size += p.growth * seconds;
    }
    for (Flash& flash : flashes_) {
        flash.age += seconds;
    }
    std::erase_if(particles_, [](const Particle& p) { return p.age >= p.life; });
    for (Bolt& bolt : bolts_) {
        bolt.age += seconds;
    }
    std::erase_if(bolts_, [](const Bolt& bolt) { return bolt.age >= kBoltSeconds; });
    std::erase_if(flashes_, [](const Flash& flash) { return flash.age >= flash.life; });
}

void Effects::Gunshot(const Vec3& muzzle, const Vec3& direction) {
    flashes_.push_back({muzzle, kFire * 1.6F, 9.0F, 0.07F});
    for (int i = 0; i < 4; ++i) {
        Add({.streak = true,
             .position = muzzle,
             .velocity = (direction * random_.Range(5.0F, 11.0F)) + Scatter(1.4F),
             .tint = {1.0F, 0.75F, 0.35F},
             .fade = kFire,
             .size = random_.Range(0.5F, 1.0F),
             .life = 0.06F});
    }
    for (int i = 0; i < 6; ++i) {
        Add({.position = muzzle + (direction * random_.Range(0.0F, 0.25F)),
             .velocity = (direction * random_.Range(0.6F, 2.6F)) + Scatter(0.25F),
             .tint = kSmoke * 1.3F,
             .fade = kSmoke,
             .size = 0.14F,
             .growth = 0.85F,
             .life = random_.Range(0.45F, 1.10F),
             .weight = -0.5F,
             .drag = 3.0F,
             .opacity = 0.55F});
    }
}

void Effects::Tracer(const Vec3& from, const Vec3& to) {
    const float distance = glm::distance(from, to);
    if (distance < 2.0F) {
        return;
    }
    constexpr float kSpeed = 260.0F;
    const Vec3 direction = (to - from) / distance;
    Add({.streak = true,
         .position = from + (direction * 1.0F),
         .velocity = direction * kSpeed,
         .tint = {1.0F, 0.85F, 0.55F},
         .fade = {1.0F, 0.80F, 0.45F},
         .size = 2.6F,
         .life = std::max(0.02F, (distance - 1.0F) / kSpeed)});
}

void Effects::Dust(const Vec3& at, const Vec3& direction, const Vec3& tint, int count,
                   float speed) {
    for (int i = 0; i < count; ++i) {
        Add({.position = at,
             .velocity = (direction * random_.Range(0.3F, 1.0F) * speed) + Scatter(speed * 0.35F),
             .tint = tint,
             .fade = tint * 1.1F,
             .size = random_.Range(0.12F, 0.30F),
             .growth = random_.Range(0.6F, 1.5F),
             .life = random_.Range(0.35F, 1.0F),
             .weight = 2.5F,
             .drag = 2.5F,
             .opacity = 0.6F});
    }
}

void Effects::Smoke(const Vec3& at, const Vec3& velocity) {
    Add({.position = at + Scatter(0.1F),
         .velocity = velocity + Scatter(0.5F),
         .tint = kSoot * 1.8F,
         .fade = kSmoke,
         .size = 0.45F,
         .growth = 1.3F,
         .life = random_.Range(1.6F, 2.6F),
         .weight = -0.5F,
         .drag = 0.9F,
         .opacity = 0.62F});
}

void Effects::Sparks(const Vec3& at, const Vec3& velocity) {
    for (int i = 0; i < 2; ++i) {
        Add({.streak = true,
             .position = at,
             .velocity =
                 (velocity * random_.Range(0.5F, 1.4F)) + Scatter(1.8F) + Vec3{0.0F, 1.6F, 0.0F},
             .tint = {1.0F, 0.80F, 0.40F},
             .fade = kFire,
             .size = random_.Range(0.3F, 0.7F),
             .life = random_.Range(0.15F, 0.40F),
             .weight = 9.0F});
    }
}

void Effects::Splash(const Vec3& at) {
    Dust(at, {0.0F, 1.0F, 0.0F}, {0.62F, 0.68F, 0.72F}, 9, 4.5F);
}

void Effects::Explosion(const Vec3& at) {
    flashes_.push_back({at + Vec3{0.0F, 1.5F, 0.0F}, kFire * 9.0F, 48.0F, 0.55F});
    for (int i = 0; i < 26; ++i) { // The fireball.
        const Vec3 out = glm::normalize(Scatter(1.0F) + Vec3{0.0F, 0.55F, 0.001F});
        Add({.position = at + (out * 0.4F),
             .velocity = out * random_.Range(3.0F, 13.0F),
             .tint = {1.0F, 0.78F, 0.38F},
             .fade = {0.80F, 0.20F, 0.04F},
             .size = random_.Range(1.0F, 2.2F),
             .growth = 5.0F,
             .life = random_.Range(0.18F, 0.42F),
             .weight = -3.0F,
             .drag = 5.0F,
             .glow = 5.0F});
    }
    for (int i = 0; i < 30; ++i) { // Smoke that rolls up afterwards.
        const Vec3 out = Scatter(1.0F) + Vec3{0.0F, 0.9F, 0.0F};
        Add({.position = at + (Scatter(0.8F) + Vec3{0.0F, 0.8F, 0.0F}),
             .velocity = out * random_.Range(2.0F, 6.5F),
             .tint = kSoot,
             .fade = kSmoke,
             .size = random_.Range(1.2F, 2.4F),
             .growth = random_.Range(1.6F, 3.0F),
             .life = random_.Range(1.6F, 4.2F),
             .weight = -1.6F,
             .drag = 1.6F,
             .opacity = 0.75F});
    }
    for (int i = 0; i < 34; ++i) {
        const Vec3 out = glm::normalize(Scatter(1.0F) + Vec3{0.0F, 0.6F, 0.001F});
        Add({.streak = true,
             .position = at,
             .velocity = out * random_.Range(9.0F, 26.0F),
             .tint = {1.0F, 0.80F, 0.40F},
             .fade = {0.90F, 0.25F, 0.05F},
             .size = random_.Range(0.6F, 1.3F),
             .life = random_.Range(0.4F, 1.1F),
             .weight = 14.0F,
             .drag = 0.8F});
    }
    Dust(at, {0.0F, 1.0F, 0.0F}, {0.36F, 0.28F, 0.20F}, 24, 9.0F);
}

void Effects::Fuse(const Vec3& at) {
    Add({.streak = true,
         .position = at,
         .velocity = Scatter(1.8F) + Vec3{0.0F, 1.2F, 0.0F},
         .tint = {1.0F, 0.85F, 0.50F},
         .fade = kFire,
         .size = 0.22F,
         .life = 0.16F,
         .weight = 6.0F});
}

void Effects::Lightning(const Vec3& at) {
    // Down from the clouds in crooked steps, with a few arms that end in the air.
    constexpr float kTop = 190.0F;
    constexpr int kSteps = 46;
    Vec3 from = at + Vec3{random_.Range(-30.0F, 30.0F), kTop, random_.Range(-30.0F, 30.0F)};
    for (int i = 1; i <= kSteps; ++i) {
        const float left = 1.0F - (static_cast<float>(i) / static_cast<float>(kSteps));
        const Vec3 straight = glm::mix(at, from, left / (left + (1.0F / kSteps)));
        const float bend = i == kSteps ? 0.0F : 2.4F;
        const Vec3 to =
            straight + Vec3{random_.Range(-bend, bend), 0.0F, random_.Range(-bend, bend)};
        bolts_.push_back({from, to, 0.24F});
        if (random_.Unit() < 0.14F && i < kSteps - 8) {
            Vec3 arm = to;
            for (int j = 0; j < 7; ++j) {
                const Vec3 end = arm + Vec3{random_.Range(-4.0F, 4.0F), random_.Range(-5.0F, -1.5F),
                                            random_.Range(-4.0F, 4.0F)};
                bolts_.push_back({arm, end, 0.10F});
                arm = end;
            }
        }
        from = to;
    }
    flashes_.push_back({at + Vec3{0.0F, 4.0F, 0.0F}, Vec3{5.0F, 6.0F, 9.0F}, 75.0F, 0.35F});
    for (int i = 0; i < 26; ++i) {
        const Vec3 out = glm::normalize(Scatter(1.0F) + Vec3{0.0F, 0.7F, 0.001F});
        Add({.streak = true,
             .position = at,
             .velocity = out * random_.Range(7.0F, 20.0F),
             .tint = {0.85F, 0.92F, 1.0F},
             .fade = kFire,
             .size = random_.Range(0.5F, 1.1F),
             .life = random_.Range(0.3F, 0.8F),
             .weight = 14.0F,
             .drag = 0.8F});
    }
    Dust(at, {0.0F, 1.0F, 0.0F}, {0.30F, 0.26F, 0.22F}, 22, 8.0F);
}

void Effects::SnowCloud(const Vec3& at, const Vec3& velocity) {
    constexpr Vec3 kSnow{0.46F, 0.48F, 0.51F};
    Add({.position = at,
         .velocity = velocity,
         .tint = kSnow,
         .fade = kSnow,
         .size = random_.Range(2.2F, 4.5F),
         .growth = random_.Range(1.5F, 3.0F),
         .life = random_.Range(2.0F, 4.5F),
         .weight = -0.2F,
         .drag = 0.7F,
         .opacity = 0.62F});
}

void Effects::Breath(const Vec3& at, const Vec3& velocity) {
    Add({.position = at,
         .velocity = velocity,
         .tint = Vec3{0.44F, 0.46F, 0.49F},
         .fade = Vec3{0.44F, 0.46F, 0.49F},
         .size = 0.10F,
         .growth = 0.35F,
         .life = 1.1F,
         .weight = -0.2F,
         .drag = 2.0F,
         .opacity = 0.34F});
}

void Effects::Draw(DrawList& list, std::vector<Puff>& puffs, std::vector<PointLight>& lights,
                   float alpha) const {
    const float back = (1.0F - alpha) * step_;
    for (const Particle& p : particles_) {
        const float t = std::clamp(p.age / p.life, 0.0F, 1.0F);
        const Vec3 at = p.position - (p.velocity * back);
        const Vec3 tint = glm::mix(p.tint, p.fade, t);
        if (p.streak) {
            const float length = p.size * std::min(1.0F, 3.0F * (1.0F - t));
            list.Add(ModelPart::Spark, {at, Along(p.velocity)}, tint, {1.0F, 1.0F, length}, true);
        } else {
            // Quick to appear, slow to thin out.
            const float opacity = p.opacity * std::min(1.0F, t * 12.0F) * (1.0F - (t * t));
            puffs.push_back({.position = at,
                             .size = p.size,
                             .glow = p.glow * (1.0F - t),
                             .traits = {p.seed, 0.0F, 0.0F, 0.0F},
                             .tint = PackColor(tint, opacity)});
        }
    }
    for (const Bolt& bolt : bolts_) {
        const Vec3 along = bolt.to - bolt.from;
        const float width = bolt.width * (1.0F - (bolt.age / kBoltSeconds));
        list.Add(ModelPart::Bolt, {(bolt.from + bolt.to) * 0.5F, Along(along)},
                 {0.86F, 0.92F, 1.0F}, {width, width, glm::length(along)}, true);
    }
    for (const Flash& flash : flashes_) {
        const float left = 1.0F - (flash.age / flash.life);
        lights.push_back(
            {.position = flash.position, .reach = flash.reach, .color = flash.color * left});
    }
}

} // namespace frontier
