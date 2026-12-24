#pragma once

#include "frontier/core/math.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace frontier {

/// Placement of a joint relative to its parent.
struct JointPose {
    Vec3 position{0.0F};
    Quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
};

/// Top three rows of a matrix that moves a vertex from the rest pose to the current one.
using JointMatrix = std::array<Vec4, 3>;

/// Joints of a body. The rest pose is the one its mesh was modelled in.
class Skeleton {
public:
    static constexpr int kNoParent = -1;

    /// Joints are numbered in the order they are added, so a parent always comes first.
    int Add(int parent, const JointPose& rest);

    [[nodiscard]] std::size_t Size() const noexcept { return parents_.size(); }
    [[nodiscard]] std::span<const JointPose> Rest() const noexcept { return rest_; }
    [[nodiscard]] int Parent(int joint) const { return parents_[static_cast<std::size_t>(joint)]; }
    /// Where a joint is in the rest pose, relative to the body.
    [[nodiscard]] Vec3 RestPosition(int joint) const;

    /// Appends one matrix per joint.
    void Pose(std::span<const JointPose> pose, std::vector<JointMatrix>& matrices) const;

private:
    std::vector<int> parents_;
    std::vector<JointPose> rest_;
    std::vector<JointPose> restInBody_;
};

/// A recorded movement: a pose for every joint at evenly spaced moments.
struct Clip {
    std::size_t joints{0};
    float framesPerSecond{30.0F};
    bool loops{true};            ///< The last pose then leads back into the first.
    std::vector<JointPose> keys; ///< Frame by frame.

    [[nodiscard]] std::size_t Frames() const noexcept {
        return joints == 0 ? 0 : keys.size() / joints;
    }
    /// Seconds to play once.
    [[nodiscard]] float Duration() const noexcept;
    /// One value per joint. A clip that does not loop holds its first or last pose outside.
    void Sample(float seconds, std::span<JointPose> pose) const;
};

/// One movement in a mix.
struct ClipLayer {
    const Clip* clip{nullptr};
    float seconds{0.0F};
    float weight{1.0F}; ///< Relative to the other layers. Layers at or below zero are skipped.
};

/// Averages movements by weight. Leaves the pose alone when no layer has any weight.
void BlendClips(std::span<const ClipLayer> layers, std::span<JointPose> pose);

} // namespace frontier
