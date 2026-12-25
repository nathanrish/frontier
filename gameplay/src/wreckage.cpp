#include "frontier/gameplay/wreckage.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace frontier {

namespace {

constexpr std::size_t kMaxSplinters = 150;
constexpr float kHardKnock = 7.5F; ///< Sudden change of speed that starts to break wood.
constexpr Vec3 kWood{0.400F, 0.270F, 0.150F};
constexpr Vec3 kPowderRed{0.750F, 0.170F, 0.110F};

bool Breakable(ThingKind kind) {
    return kind == ThingKind::Crate || kind == ThingKind::Barrel || kind == ThingKind::Powder;
}

ShapeDesc ShapeOf(const Thing& thing) {
    switch (thing.kind) {
    case ThingKind::Crate: return BoxShape{Vec3{0.40F}};
    case ThingKind::Barrel:
    case ThingKind::Powder: return CylinderShape{0.32F, 0.45F};
    case ThingKind::Dynamite: return CylinderShape{0.05F, 0.11F};
    case ThingKind::Snow: return SphereShape{thing.size.x * 0.5F};
    default: return BoxShape{thing.size * 0.5F};
    }
}

float MassOf(const Thing& thing) {
    switch (thing.kind) {
    case ThingKind::Crate: return 22.0F;
    case ThingKind::Barrel: return 26.0F;
    case ThingKind::Powder: return 30.0F;
    case ThingKind::Dynamite: return 1.0F;
    default: return std::clamp(thing.size.x * thing.size.y * thing.size.z * 420.0F, 1.5F, 160.0F);
    }
}

} // namespace

void Wreckage::MakeBody(PhysicsWorld& physics, Thing& thing) const {
    if (const auto body = physics.AddDynamic({.shape = ShapeOf(thing),
                                              .position = thing.current.position,
                                              .rotation = thing.current.rotation,
                                              .mass = MassOf(thing),
                                              .velocity = thing.velocity,
                                              .spin = thing.spin,
                                              .fixed = thing.structure != 0})) {
        thing.body = *body;
    }
}

void Wreckage::Throw(const Vec3& from, const Vec3& velocity) {
    const BodyTransform start{from, glm::angleAxis(0.8F, Vec3{1.0F, 0.0F, 0.0F})};
    things_.push_back({.kind = ThingKind::Dynamite,
                       .current = start,
                       .previous = start,
                       .fuse = 2.2F,
                       .velocity = velocity,
                       .spin = {7.0F, 0.0F, 5.0F}});
}

void Wreckage::Break(PhysicsWorld& physics, Thing& thing, Effects& effects) {
    ++breaks_;
    physics.Remove(thing.body);
    thing.body = {};
    thing.life = 0.0F;
    const bool crate = thing.kind == ThingKind::Crate;
    const int count = crate ? 10 : 9;
    for (int i = 0; i < count; ++i) {
        const float turn =
            static_cast<float>(i) / static_cast<float>(count) * 2.0F * std::numbers::pi_v<float>;
        const Vec3 out{std::cos(turn), random_.Range(-0.4F, 0.9F), std::sin(turn)};
        const Pose at = Pose{thing.current.position, thing.current.rotation} *
                        Pose{out * 0.25F, YawRotation(-turn)};
        const float length = random_.Range(0.45F, 0.80F);
        const BodyTransform start{at.position, at.rotation};
        splinters_.push_back(
            {.kind = ThingKind::Splinter,
             .current = start,
             .previous = start,
             .size = crate ? Vec3{length, 0.11F, 0.035F} : Vec3{0.035F, length, 0.12F},
             .tint = kWood * random_.Range(0.75F, 1.25F),
             .life = random_.Range(11.0F, 18.0F),
             .velocity = (thing.velocity * 0.6F) + (out * random_.Range(1.5F, 4.5F)),
             .spin = out * random_.Range(4.0F, 14.0F)});
    }
    effects.Dust(thing.current.position, {0.0F, 1.0F, 0.0F}, kWood, 8, 2.5F);
}

void Wreckage::Collapse(PhysicsWorld& physics, std::uint32_t structure) {
    if (structure == 0) {
        return;
    }
    for (Thing& thing : things_) {
        if (thing.structure == structure) {
            thing.structure = 0;
            thing.velocity = {random_.Range(-1.2F, 1.2F), 0.0F, random_.Range(-1.2F, 1.2F)};
            thing.spin = {random_.Range(-0.7F, 0.7F), 0.0F, random_.Range(-0.7F, 0.7F)};
            if (thing.body) {
                physics.Remove(thing.body);
                thing.body = {};
                MakeBody(physics, thing);
            }
        }
    }
}

bool Wreckage::Stands(std::uint32_t structure) const {
    return std::ranges::any_of(
        things_, [structure](const Thing& thing) { return thing.structure == structure; });
}

void Wreckage::Burst(PhysicsWorld& physics, const Vec3& center) {
    ++blasts_;
    pending_.push_back({center, kBlastReach});
    for (std::size_t i = 0; i < things_.size(); ++i) {
        const float distance = glm::distance(things_[i].current.position, center);
        if (things_[i].structure != 0 && distance < kBlastReach * 0.7F) {
            Collapse(physics, things_[i].structure);
        }
    }
    for (Thing& thing : things_) {
        const float distance = glm::distance(thing.current.position, center);
        if (thing.life == 0.0F || distance > kBlastReach * 0.6F) {
            continue;
        }
        if (thing.kind == ThingKind::Powder || thing.kind == ThingKind::Dynamite) {
            // One after the other sounds and looks better than all at once.
            const float delay = 0.08F + (0.03F * distance);
            thing.fuse = thing.fuse < 0.0F ? delay : std::min(thing.fuse, delay);
        } else if (Breakable(thing.kind)) {
            thing.health = 0.0F;
        }
    }
    physics.Blast(center, kBlastReach, kBlastSpeed);
}

void Wreckage::Explode(PhysicsWorld& physics, const Vec3& center, Effects& effects) {
    Burst(physics, center);
    effects.Explosion(center);
}

void Wreckage::Strike(PhysicsWorld& physics, const Vec3& at, Effects& effects) {
    Burst(physics, at);
    effects.Lightning(at);
}

void Wreckage::Blow(PhysicsWorld& physics, const Vec2& wind, float seconds) const {
    constexpr float kStirs = 9.0F;
    // About five times what air does to a crate, so that a storm visibly takes things along.
    constexpr float kForce = 1.9F;
    if (glm::length(wind) < kStirs) {
        return;
    }
    for (const Thing& thing : things_) {
        if (!thing.body || thing.structure != 0 || thing.kind == ThingKind::Dynamite) {
            continue;
        }
        const Vec2 past = wind - Vec2{thing.velocity.x, thing.velocity.z};
        const float area = thing.kind == ThingKind::Beam || thing.kind == ThingKind::Splinter
                               ? std::min(0.6F, thing.size.y * std::max(thing.size.x, thing.size.z))
                               : 0.6F;
        const Vec2 push = past * (glm::length(past) * area * kForce * seconds);
        // Above the middle, so that it tips over rather than slides.
        physics.AddImpulse(thing.body, {push.x, glm::length(push) * 0.12F, push.y},
                           thing.current.position + Vec3{0.0F, 0.3F, 0.0F});
    }
}

void Wreckage::Sweep(PhysicsWorld& physics, const std::function<Vec3(const Vec3&)>& push) {
    std::vector<std::uint32_t> broken;
    for (const Thing& thing : things_) {
        if (thing.structure != 0 && glm::length(push(thing.current.position)) > 0.0F) {
            broken.push_back(thing.structure);
        }
    }
    for (const std::uint32_t structure : broken) {
        Collapse(physics, structure);
    }
    for (const Thing& thing : things_) {
        if (!thing.body || thing.kind == ThingKind::Snow) {
            continue;
        }
        const Vec3 wanted = push(thing.current.position);
        if (glm::length(wanted) > glm::length(thing.velocity)) {
            physics.AddImpulse(thing.body, (wanted - thing.velocity) * MassOf(thing) * 0.12F,
                               thing.current.position + Vec3{0.0F, 0.2F, 0.0F});
        }
    }
}

bool Wreckage::Shoot(PhysicsWorld& physics, BodyHandle body, const Vec3& at, const Vec3& direction,
                     Effects& effects) {
    const auto found = std::ranges::find(things_, body, &Thing::body);
    if (!body || found == things_.end()) {
        return false;
    }
    Thing& thing = *found;
    effects.Dust(at, -direction, kWood, 5, 2.5F);
    if (thing.kind == ThingKind::Powder || thing.kind == ThingKind::Dynamite) {
        thing.fuse = 0.0F;
        return true;
    }
    if (Breakable(thing.kind)) {
        thing.health -= 13.0F;
    }
    physics.AddImpulse(body, direction * 45.0F, at);
    return true;
}

void Wreckage::Step(PhysicsWorld& physics, const Ready& ready, Effects& effects, float seconds) {
    explosions_ = std::exchange(pending_, {});
    std::vector<Vec3> bursts;
    for (Thing& thing : things_) {
        thing.previous = thing.current;
        const bool supported = ready(thing.current.position);
        if (thing.body) {
            if (const auto moved = physics.Transform(thing.body)) {
                thing.current = *moved;
            }
            const Vec3 velocity = physics.Velocity(thing.body);
            const float knock = glm::distance(velocity, thing.velocity);
            thing.velocity = velocity;
            if (knock > kHardKnock && Breakable(thing.kind)) {
                thing.health -= (knock - kHardKnock) * 7.0F;
            }
            if (!supported) {
                physics.Remove(thing.body);
                thing.body = {};
            }
        } else if (supported && thing.life != 0.0F) {
            MakeBody(physics, thing);
        }
        if (thing.life > 0.0F) {
            thing.life = std::max(0.0F, thing.life - seconds);
        }
        if (thing.fuse >= 0.0F) {
            thing.fuse -= seconds;
            effects.Fuse(thing.current.position +
                         (thing.current.rotation * Vec3{0.03F, 0.19F, 0.0F}));
            if (thing.fuse < 0.0F) {
                bursts.push_back(thing.current.position);
                physics.Remove(thing.body);
                thing.body = {};
                thing.life = 0.0F;
            }
        } else if (thing.health <= 0.0F && thing.life != 0.0F) {
            if (thing.kind == ThingKind::Powder) {
                thing.fuse = 0.0F;
            } else if (Breakable(thing.kind)) {
                Break(physics, thing, effects);
            }
        }
    }
    for (const Vec3& at : bursts) {
        Explode(physics, at, effects);
    }
    std::erase_if(things_, [&physics](const Thing& thing) {
        if (thing.life != 0.0F) {
            return false;
        }
        physics.Remove(thing.body);
        return true;
    });
    things_.insert(things_.end(), splinters_.begin(), splinters_.end());
    splinters_.clear();
    const auto old = std::ranges::count(things_, ThingKind::Splinter, &Thing::kind);
    auto extra = old - static_cast<std::ptrdiff_t>(kMaxSplinters);
    for (Thing& thing : things_) {
        if (extra > 0 && thing.kind == ThingKind::Splinter) {
            thing.life = std::min(thing.life, 0.01F); // The oldest come first.
            --extra;
        }
    }
}

void Wreckage::Clear(PhysicsWorld& physics, const std::function<bool(const Thing&)>& unwanted) {
    std::erase_if(things_, [&](const Thing& thing) {
        if (!unwanted(thing)) {
            return false;
        }
        physics.Remove(thing.body);
        return true;
    });
}

void Wreckage::Draw(DrawList& list, float alpha) const {
    for (const Thing& thing : things_) {
        const Pose at{glm::mix(thing.previous.position, thing.current.position, alpha),
                      glm::slerp(thing.previous.rotation, thing.current.rotation, alpha)};
        switch (thing.kind) {
        case ThingKind::Crate: list.Add(ModelPart::Crate, at, thing.tint); break;
        case ThingKind::Barrel: list.Add(ModelPart::Barrel, at, thing.tint); break;
        case ThingKind::Powder: list.Add(ModelPart::Barrel, at, kPowderRed); break;
        case ThingKind::Dynamite: list.Add(ModelPart::Dynamite, at); break;
        case ThingKind::Snow:
            list.Add(ModelPart::SnowLump, at, Vec3{0.5F},
                     thing.size * std::clamp(thing.life * 0.25F, 0.0F, 1.0F));
            break;
        default: {
            const float shrink = thing.life < 0.0F ? 1.0F : std::min(1.0F, thing.life);
            list.Add(ModelPart::Beam, at, thing.tint, thing.size * shrink);
            break;
        }
        }
    }
}

} // namespace frontier
