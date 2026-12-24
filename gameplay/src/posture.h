#pragma once

#include "frontier/gameplay/rigs.h"
#include "frontier/graphics/skeleton.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace frontier {

/// Changes the pose of a realistic person after the recorded movements have been mixed: arms and
/// legs that reach for a place, a waist that turns, fingers that close. All places and directions
/// are relative to the person, who faces -Z.
class Posture {
public:
    /// In the order of tools/pack_people.py.
    // clang-format off
    enum Joint : std::uint8_t {
        Hips, LowerBack, Spine, Chest, Neck, UpperNeck, Head,
        RightShoulder, RightArm, RightForearm, RightHand, RightThumb, RightFingers, RightFingerTips,
        LeftShoulder, LeftArm, LeftForearm, LeftHand, LeftThumb, LeftFingers, LeftFingerTips,
        RightThigh, RightShin, RightFoot, RightToes, LeftThigh, LeftShin, LeftFoot, LeftToes,
        kJoints
    };
    // clang-format on

    Posture(const Skeleton& skeleton, std::span<JointPose> pose)
        : skeleton_(skeleton), pose_(pose) {}

    /// Crouching, aiming, reloading, being hit and giving up.
    void Act(const HumanMotion& motion);
    /// Takes over the limbs of a falling body.
    void Follow(const HumanLimbs& limbs);
    /// Where a revolver sits in the right hand.
    [[nodiscard]] Pose Grip() const;

private:
    [[nodiscard]] Pose InBody(Joint joint) const;
    /// Turns a joint part of the way to a rotation given relative to the person.
    void Turn(Joint joint, const Quat& rotation, float amount = 1.0F);
    /// Adds a turn, given relative to the person, to what the joint already does.
    void Lean(Joint joint, const Quat& turn);
    void Legs(const HumanMotion& motion);
    void Arms(const HumanMotion& motion);
    /// Bends an arm so that the wrist gets to a place, with the elbow towards `elbow`. The hand
    /// frame has the fingers along -Y and the thumb along -Z.
    void Reach(bool right, const Vec3& wrist, const Vec3& elbow, const Quat& hand, float amount);
    void Close(bool right, float amount);

    [[nodiscard]] Vec3 Rest(Joint joint) const { return skeleton_.RestPosition(joint); }
    /// How an arm, a leg or a hand lies in the rest pose, as a limb that hangs along -Y.
    [[nodiscard]] Quat RestLimb(Joint joint) const;

    const Skeleton& skeleton_;
    std::span<JointPose> pose_;
};

} // namespace frontier
