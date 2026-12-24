#include "posture.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace frontier {

namespace {

constexpr float kQuarter = std::numbers::pi_v<float> * 0.5F;
constexpr Vec3 kAhead{0.0F, 0.0F, -1.0F};

/// Turns about x. Positive lifts the nose, and swings a hanging arm forward.
Quat Pitch(float angle) {
    return glm::angleAxis(angle, Vec3{1.0F, 0.0F, 0.0F});
}
Quat Roll(float angle) {
    return glm::angleAxis(angle, Vec3{0.0F, 0.0F, 1.0F});
}

/// A limb along a direction, whose joint bends about an axis.
Quat LimbAlong(const Vec3& direction, const Vec3& axis) {
    const Vec3 y = -glm::normalize(direction);
    const Vec3 x = glm::normalize(axis - (y * glm::dot(axis, y)));
    return glm::normalize(glm::quat_cast(glm::mat3{x, y, glm::cross(x, y)}));
}

/// Two bones of given lengths from one place to another.
struct Bend {
    Quat upper;
    Quat lower;
};
/// `inside` is the side towards which the joint in the middle closes for an arm (away from the
/// elbow), and the side the knee points to for a leg.
Bend Reaching(const Vec3& from, const Vec3& to, float upper, float lower, const Vec3& elbow,
              const Vec3& inside) {
    const Vec3 way = to - from;
    const float far = std::max(glm::length(way), 1e-4F);
    const Vec3 along = way / far;
    const float span = std::clamp(far, std::abs(upper - lower) + 0.01F, (upper + lower) * 0.998F);
    const Vec3 axis = glm::normalize(glm::cross(along, inside));
    const Vec3 out = glm::normalize(elbow - (along * glm::dot(elbow, along)));
    const float near = ((span * span) + (upper * upper) - (lower * lower)) / (2.0F * span);
    const float off = std::sqrt(std::max((upper * upper) - (near * near), 0.0F));
    const Vec3 middle = (along * near) + (out * off);
    return {LimbAlong(middle, axis), LimbAlong((along * span) - middle, axis)};
}

} // namespace

Pose Posture::InBody(Joint joint) const {
    Pose place{pose_[joint].position, pose_[joint].rotation};
    for (int up = skeleton_.Parent(joint); up >= 0; up = skeleton_.Parent(up)) {
        const JointPose& parent = pose_[static_cast<std::size_t>(up)];
        place = Pose{parent.position, parent.rotation} * place;
    }
    return place;
}

void Posture::Turn(Joint joint, const Quat& rotation, float amount) {
    const int up = skeleton_.Parent(joint);
    const Quat parent =
        up < 0 ? Quat{1.0F, 0.0F, 0.0F, 0.0F} : InBody(static_cast<Joint>(up)).rotation;
    Quat& turn = pose_[joint].rotation;
    turn = glm::normalize(glm::slerp(turn, glm::conjugate(parent) * rotation, amount));
}

void Posture::Lean(Joint joint, const Quat& turn) {
    Turn(joint, turn * InBody(joint).rotation);
}

Quat Posture::RestLimb(Joint joint) const {
    switch (joint) {
    case RightArm:
    case RightForearm:
    case LeftArm:
    case LeftForearm: {
        // The arms are modelled a little bent, which shows the axis of the elbow.
        const Joint arm = joint == RightArm || joint == RightForearm ? RightArm : LeftArm;
        const Vec3 upper = Rest(static_cast<Joint>(arm + 1)) - Rest(arm);
        const Vec3 lower = Rest(static_cast<Joint>(arm + 2)) - Rest(static_cast<Joint>(arm + 1));
        return LimbAlong(joint == arm ? upper : lower, glm::cross(upper, lower));
    }
    case RightHand:
    case LeftHand: {
        const Vec3 fingers = Rest(static_cast<Joint>(joint + 3)) - Rest(joint);
        const Vec3 thumb = Rest(static_cast<Joint>(joint + 1)) - Rest(joint);
        return LimbAlong(fingers, glm::cross(fingers, thumb));
    }
    default: {
        const Vec3 along = Rest(static_cast<Joint>(joint + 1)) - Rest(joint);
        return LimbAlong(along, glm::cross(along, kAhead));
    }
    }
}

void Posture::Reach(bool right, const Vec3& wrist, const Vec3& elbow, const Quat& hand,
                    float amount) {
    const Joint arm = right ? RightArm : LeftArm;
    const auto forearm = static_cast<Joint>(arm + 1);
    const auto palm = static_cast<Joint>(arm + 2);
    const Bend bend = Reaching(InBody(arm).position, wrist, glm::distance(Rest(arm), Rest(forearm)),
                               glm::distance(Rest(forearm), Rest(palm)), elbow, -elbow);
    Turn(arm, bend.upper * glm::conjugate(RestLimb(arm)), amount);
    // The forearm takes half of the twist of the hand, as its two bones do.
    const Quat apart = glm::conjugate(bend.lower) * hand;
    float twist = 2.0F * std::atan2(apart.y, apart.w);
    twist = std::remainder(twist, 4.0F * kQuarter);
    const Quat lower = bend.lower * YawRotation(std::clamp(twist, -1.6F, 1.6F) * 0.5F);
    Turn(forearm, lower * glm::conjugate(RestLimb(forearm)), amount);
    Turn(palm, hand * glm::conjugate(RestLimb(palm)), amount);
}

void Posture::Close(bool right, float amount) {
    const Joint hand = right ? RightHand : LeftHand;
    const float side = right ? 1.0F : -1.0F;
    const Quat palm = InBody(hand).rotation;
    const Quat frame = palm * RestLimb(hand);
    const auto curl = [&](float angle) {
        return frame * Roll(-angle * side) * glm::conjugate(frame) * palm;
    };
    Turn(static_cast<Joint>(hand + 2), curl(1.1F), amount);
    Turn(static_cast<Joint>(hand + 3), curl(2.3F), amount);
}

void Posture::Legs(const HumanMotion& motion) {
    const float kneel = std::clamp(motion.surrender, 0.0F, 1.0F);
    const float crouch = std::clamp(motion.crouch, 0.0F, 1.0F) * (1.0F - kneel);
    if (motion.riding || (crouch <= 0.0F && kneel <= 0.0F)) {
        return;
    }
    const std::array feet{InBody(RightFoot), InBody(LeftFoot)};
    const float still = 1.0F - std::clamp(motion.stride, 0.0F, 1.0F);
    const float thigh = glm::distance(Rest(RightThigh), Rest(RightShin));
    const float shin = glm::distance(Rest(RightShin), Rest(RightFoot));
    // Sink, and let the feet stay where the movement has put them.
    Vec3& hips = pose_[Hips].position;
    hips.y = glm::mix(hips.y - (0.36F * crouch), thigh + 0.09F, kneel);
    hips.z += 0.10F * crouch;
    Lean(Hips, Pitch(-0.20F * crouch));
    for (std::size_t i = 0; i < 2; ++i) {
        const Joint top = i == 0 ? RightThigh : LeftThigh;
        const auto knee = static_cast<Joint>(top + 1);
        const auto foot = static_cast<Joint>(top + 2);
        const float side = i == 0 ? 1.0F : -1.0F;
        Vec3 ankle = feet[i].position;
        ankle.x += 0.05F * side * crouch * still;
        ankle.z += (side > 0.0F ? 0.24F : -0.14F) * crouch * still;
        ankle.y += (side > 0.0F ? 0.05F : 0.0F) * crouch * still;
        const Vec3 from = InBody(top).position;
        ankle =
            glm::mix(ankle, Vec3{from.x + (0.03F * side), 0.20F, from.z + (0.99F * shin)}, kneel);
        const Vec3 ahead = glm::normalize(Vec3{0.25F * side, 0.0F, -1.0F});
        const Bend bend = Reaching(from, ankle, thigh, shin, ahead, ahead);
        Turn(top, bend.upper * glm::conjugate(RestLimb(top)));
        Turn(knee, bend.lower * glm::conjugate(RestLimb(knee)));
        const float heel = side > 0.0F ? 0.55F * crouch * still : 0.0F;
        Turn(foot, glm::slerp(Pitch(-heel) * feet[i].rotation, Pitch(-1.25F), kneel));
    }
}

void Posture::Arms(const HumanMotion& motion) {
    const float aim = std::clamp(motion.aim, 0.0F, 1.0F);
    const Quat facing = YawRotation(motion.aimYaw * aim);
    const Vec3 middle = (InBody(RightArm).position + InBody(LeftArm).position) * 0.5F;
    constexpr Vec3 kElbowRight{0.7F, -1.0F, 0.15F};
    constexpr Vec3 kElbowLeft{-0.7F, -1.0F, 0.15F};
    if (aim > 0.0F) {
        // On foot both hands hold it out in front. In the saddle the left keeps the reins.
        const Quat sight = YawRotation(motion.aimYaw) * Pitch(motion.aimPitch);
        const Quat kick = sight * Pitch(0.35F * motion.recoil);
        const float back = 0.05F * motion.recoil;
        const Vec3 wrist =
            motion.riding ? InBody(RightArm).position + (sight * Vec3{-0.06F, 0.02F, -0.50F + back})
                          : middle + (sight * Vec3{0.05F, 0.03F, -0.41F + back});
        Reach(true, wrist, facing * kElbowRight, kick * Pitch(kQuarter), aim);
        if (!motion.riding) {
            Reach(false, wrist + (kick * Vec3{-0.075F, -0.035F, 0.015F}), facing * kElbowLeft,
                  kick * YawRotation(-0.35F) * Pitch(kQuarter), aim);
            Close(false, 0.7F * aim);
        }
    }
    const float reload = std::clamp(motion.reloading, 0.0F, 1.0F);
    if (reload > 0.0F) {
        // The gun tips up in front of the chest while the left hand feeds it.
        const Vec3 wrist = middle + (facing * Vec3{0.07F, -0.20F, -0.27F});
        Reach(true, wrist, facing * kElbowRight, facing * YawRotation(0.75F) * Pitch(2.1F), reload);
        const float push = 0.025F * std::sin(motion.seconds * 7.0F);
        Reach(false, wrist + (facing * Vec3{-0.15F - push, 0.03F, 0.00F}), facing * kElbowLeft,
              facing * YawRotation(-1.0F) * Pitch(1.75F), reload);
        Close(false, 0.6F * reload);
    }
    const float up = std::clamp(motion.surrender, 0.0F, 1.0F);
    if (up > 0.0F) {
        for (const bool right : {true, false}) {
            const float side = right ? 1.0F : -1.0F;
            const Vec3 from = InBody(right ? RightArm : LeftArm).position;
            Reach(right, from + Vec3{0.16F * side, 0.36F, -0.10F}, Vec3{side, -0.7F, 0.0F},
                  YawRotation(-kQuarter * side) * Pitch(2.0F * kQuarter), up);
        }
    }
}

void Posture::Act(const HumanMotion& motion) {
    const float aim = std::clamp(motion.aim, 0.0F, 1.0F);
    const float kneel = motion.riding ? 0.0F : std::clamp(motion.surrender, 0.0F, 1.0F);
    const float crouch = motion.riding ? 0.0F : motion.crouch * (1.0F - kneel);
    Legs(motion);
    // The spine shares a turn between its joints.
    const Quat bow = YawRotation(((motion.aimYaw * aim) + (0.4F * motion.flinch)) / 3.0F) *
                     Pitch(((0.38F * motion.flinch) - (0.22F * crouch) - (0.10F * aim)) / 3.0F);
    if (aim > 0.0F || crouch > 0.0F || motion.flinch > 0.0F) {
        for (const Joint joint : {LowerBack, Spine, Chest}) {
            Lean(joint, bow);
        }
    }
    const auto look = [&](const Quat& way, float amount) {
        if (amount > 0.0F) {
            Turn(Neck, way, 0.4F * amount);
            Turn(Head, way, 0.9F * amount);
        }
    };
    look(Quat{1.0F, 0.0F, 0.0F, 0.0F}, crouch);
    look(YawRotation(motion.aimYaw) * Pitch(motion.aimPitch), aim);
    look(YawRotation(motion.aimYaw * aim) * Pitch(-0.45F), 0.8F * motion.reloading);
    look(Pitch(-0.25F), kneel);
    Arms(motion);
    if (motion.armed) {
        Close(true, 1.0F - kneel);
    }
}

void Posture::Follow(const HumanLimbs& limbs) {
    const auto limb = [&](HumanLimb name) { return limbs[static_cast<std::size_t>(name)]; };
    const Pose hips = limb(HumanLimb::Hips);
    const Quat chest = limb(HumanLimb::Chest).rotation;
    const Quat head = limb(HumanLimb::Head).rotation;
    pose_[Hips] = {hips.position, hips.rotation};
    Turn(LowerBack, glm::slerp(hips.rotation, chest, 0.4F));
    Turn(Spine, glm::slerp(hips.rotation, chest, 0.75F));
    Turn(Chest, chest);
    Turn(Neck, glm::slerp(chest, head, 0.35F));
    Turn(UpperNeck, glm::slerp(chest, head, 0.7F));
    Turn(Head, head);
    const auto arm = [&](Joint top, HumanLimb upper, HumanLimb lower) {
        const auto forearm = static_cast<Joint>(top + 1);
        const auto hand = static_cast<Joint>(top + 2);
        Turn(static_cast<Joint>(top - 1), chest);
        Turn(top, limb(upper).rotation * glm::conjugate(RestLimb(top)));
        Turn(forearm, limb(lower).rotation * glm::conjugate(RestLimb(forearm)));
        Turn(hand, limb(lower).rotation * glm::conjugate(RestLimb(hand)));
        Close(top == RightArm, 0.35F);
    };
    arm(RightArm, HumanLimb::RightUpperArm, HumanLimb::RightForearm);
    arm(LeftArm, HumanLimb::LeftUpperArm, HumanLimb::LeftForearm);
    const auto leg = [&](Joint top, HumanLimb upper, HumanLimb lower) {
        const auto shin = static_cast<Joint>(top + 1);
        Turn(top, limb(upper).rotation * glm::conjugate(RestLimb(top)));
        Turn(shin, limb(lower).rotation * glm::conjugate(RestLimb(shin)));
        Turn(static_cast<Joint>(top + 2), limb(lower).rotation);
        Turn(static_cast<Joint>(top + 3), limb(lower).rotation);
    };
    leg(RightThigh, HumanLimb::RightThigh, HumanLimb::RightShin);
    leg(LeftThigh, HumanLimb::LeftThigh, HumanLimb::LeftShin);
}

Pose Posture::Grip() const {
    const Pose hand = InBody(RightHand);
    // In the palm, with the barrel along the fingers and the sights on the side of the thumb.
    return Pose{hand.position, hand.rotation * RestLimb(RightHand)} *
           Pose{{-0.022F, -0.080F, -0.005F}, Pitch(-kQuarter)};
}

} // namespace frontier
