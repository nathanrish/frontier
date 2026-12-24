#pragma once

#include "frontier/gameplay/rigs.h"
#include "frontier/gameplay/skinned_model.h"
#include "frontier/graphics/skeleton.h"

#include <array>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace frontier {

inline constexpr std::size_t kBodies = static_cast<std::size_t>(Body::kCount);

/// The realistic people, with their skeletons and recorded movements, as packed by
/// tools/pack_people.py. The file leaves out the rider, who is the player: see PlayerBody.
class Cast {
public:
    static constexpr std::size_t kLevels = 2; ///< Full detail, and a light version for afar.

    using Model = SkinnedModel;

    /// Fails on anything malformed.
    [[nodiscard]] static Result<Cast> Parse(std::span<const std::byte> file);

    /// The rider looks the same from near and afar, because the camera never leaves them behind.
    void SetRider(Skeleton skeleton, Model model) {
        members_.front() = {std::move(skeleton), {std::move(model), {}}};
    }

    [[nodiscard]] const Model& ModelOf(Body body, std::size_t level) const {
        return members_[static_cast<std::size_t>(body)].levels[level];
    }
    [[nodiscard]] const Skeleton& Bones(Body body) const {
        return members_[static_cast<std::size_t>(body)].skeleton;
    }
    /// Appends the joint matrices for a motion, blended from the recorded movements. Returns where
    /// a revolver in the right hand sits, relative to the person.
    Pose Animate(Body body, const HumanMotion& motion, std::vector<JointMatrix>& matrices) const;
    /// The same for a body whose limbs are moved by something else.
    Pose Animate(Body body, const HumanLimbs& limbs, std::vector<JointMatrix>& matrices) const;

private:
    /// In the order of the file.
    enum Movement : std::uint8_t { Stand, Wait, Talk, Walk, Run, Jump, Swim, Ride, kMovements };
    struct Member {
        Skeleton skeleton;
        std::array<Model, kLevels> levels;
    };

    std::array<Member, kBodies> members_;
    std::array<Clip, kMovements> clips_; ///< Hip positions are in hip heights.
};

} // namespace frontier
