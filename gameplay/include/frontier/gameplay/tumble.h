#pragma once

#include "frontier/gameplay/rigs.h"
#include "frontier/physics/physics_world.h"

#include <algorithm>
#include <array>
#include <optional>
#include <vector>

namespace frontier {

[[nodiscard]] std::vector<RagdollPart> HumanParts(const HumanLimbs& limbs, float height,
                                                  const Vec3& velocity);
[[nodiscard]] std::vector<RagdollPart> HorseParts(const HorseLimbs& limbs, const Vec3& velocity);

/// A body that physics has taken over. Keeps the limbs of the last two steps for drawing.
template <typename Limbs>
class Tumble {
public:
    /// Fails only when there is no room for more bodies.
    [[nodiscard]] static std::optional<Tumble> Start(PhysicsWorld& physics, const Limbs& limbs,
                                                     std::span<const RagdollPart> parts) {
        const auto body = physics.AddRagdoll(parts);
        return body ? std::optional<Tumble>(Tumble(*body, limbs)) : std::nullopt;
    }

    void Step(const PhysicsWorld& physics) {
        previous_ = current_;
        const std::vector<BodyTransform> now = physics.Limbs(body_);
        for (std::size_t i = 0; i < std::min(now.size(), current_.size()); ++i) {
            current_[i] = {now[i].position, now[i].rotation};
        }
    }
    void Push(PhysicsWorld& physics, std::size_t limb, const Vec3& impulse) const {
        physics.AddImpulse(physics.PartOf(body_, limb), impulse);
    }
    void Remove(PhysicsWorld& physics) const { physics.Remove(body_); }

    [[nodiscard]] Limbs At(float alpha) const { return MixLimbs(previous_, current_, alpha); }
    [[nodiscard]] const Vec3& Position() const { return current_[0].position; }
    [[nodiscard]] float Speed(const PhysicsWorld& physics) const {
        return glm::length(physics.Velocity(physics.PartOf(body_, 0)));
    }

private:
    Tumble(RagdollHandle body, const Limbs& limbs)
        : body_(body), current_(limbs), previous_(limbs) {}

    RagdollHandle body_;
    Limbs current_;
    Limbs previous_;
};

using HumanTumble = Tumble<HumanLimbs>;
using HorseTumble = Tumble<HorseLimbs>;

} // namespace frontier
