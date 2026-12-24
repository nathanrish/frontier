#include "frontier/gameplay/rigs.h"

#include <array>
#include <cmath>
#include <numbers>

namespace frontier {

namespace {

constexpr float kTau = 2.0F * std::numbers::pi_v<float>;

/// Positive swings a hanging limb forwards.
Quat Pitch(float angle) {
    return glm::angleAxis(angle, Vec3{1.0F, 0.0F, 0.0F});
}
/// Positive swings a hanging limb towards +X.
Quat Roll(float angle) {
    return glm::angleAxis(angle, Vec3{0.0F, 0.0F, 1.0F});
}
float Positive(float value) {
    return std::max(value, 0.0F);
}

} // namespace

HumanLook RandomLook(std::uint64_t seed) {
    constexpr std::array kSkins{Vec3{0.520F, 0.330F, 0.225F}, Vec3{0.400F, 0.225F, 0.135F},
                                Vec3{0.250F, 0.130F, 0.075F}, Vec3{0.130F, 0.068F, 0.042F}};
    constexpr std::array kHairs{Vec3{0.030F, 0.020F, 0.015F}, Vec3{0.130F, 0.065F, 0.030F},
                                Vec3{0.350F, 0.230F, 0.110F}, Vec3{0.300F, 0.290F, 0.280F}};
    constexpr std::array kCloths{Vec3{0.420F, 0.370F, 0.290F}, Vec3{0.300F, 0.075F, 0.055F},
                                 Vec3{0.090F, 0.130F, 0.215F}, Vec3{0.130F, 0.160F, 0.090F},
                                 Vec3{0.260F, 0.170F, 0.100F}, Vec3{0.200F, 0.095F, 0.180F}};
    constexpr std::array kDarks{Vec3{0.060F, 0.050F, 0.045F}, Vec3{0.130F, 0.085F, 0.055F},
                                Vec3{0.100F, 0.110F, 0.140F}, Vec3{0.170F, 0.140F, 0.105F}};
    Random random(seed * 7919U + 13U);
    const auto pick = [&random](const auto& options) {
        return options[random.Next() % options.size()] * random.Range(0.85F, 1.15F);
    };
    HumanLook look;
    look.skin = pick(kSkins);
    look.hair = pick(kHairs);
    look.shirt = pick(kCloths);
    look.vest = pick(kDarks);
    look.trousers = pick(kDarks);
    look.hat = pick(kDarks);
    look.hasSkirt = random.Unit() < 0.42F;
    look.hasVest = !look.hasSkirt && random.Unit() < 0.6F;
    look.hasHat = random.Unit() < (look.hasSkirt ? 0.25F : 0.8F);
    if (look.hasSkirt) {
        look.trousers = look.shirt * 0.9F;
    }
    look.height = random.Range(0.93F, 1.05F);
    if (look.hasSkirt) {
        look.body = random.Unit() < 0.5F ? Body::Homesteader : Body::Shopkeeper;
    } else {
        look.body = random.Unit() < 0.5F ? Body::Hand : Body::Drover;
    }
    // Everyone's cloth leans towards another colour, so that people who share clothes look apart.
    const float brightness = (look.shirt.x + look.shirt.y + look.shirt.z) / 3.0F;
    look.dye =
        glm::clamp(glm::mix(Vec3{1.0F}, look.shirt / brightness, 0.22F) * random.Range(0.36F, 0.6F),
                   Vec3{0.0F}, Vec3{1.0F});
    return look;
}

namespace {

constexpr std::array kRightLimbs{HumanLimb::RightUpperArm, HumanLimb::RightForearm,
                                 HumanLimb::RightThigh, HumanLimb::RightShin};
constexpr std::array kLeftLimbs{HumanLimb::LeftUpperArm, HumanLimb::LeftForearm,
                                HumanLimb::LeftThigh, HumanLimb::LeftShin};

template <typename Limbs, typename Limb>
auto& At(Limbs& limbs, Limb limb) {
    return limbs[static_cast<std::size_t>(limb)];
}

} // namespace

HumanLimbs PoseHuman(const Pose& root, const HumanLook& look, const HumanMotion& motion) {
    HumanLimbs limbs;
    const auto at = [&](const Vec3& offset) { return offset * look.height; };
    const float walk = std::min(motion.stride, 1.0F);
    const float run = std::clamp(motion.stride - 1.0F, 0.0F, 1.0F);
    const float ground = 1.0F - std::max(motion.airborne, motion.swimming);
    const float amplitude = ((0.46F * walk) + (0.42F * run)) * ground;
    const float swing = std::sin(motion.phase);
    const float lift = std::cos(motion.phase);
    const float breath = std::sin(motion.seconds * 1.7F) * 0.012F;
    const float crouch = motion.riding ? 0.0F : motion.crouch * (1.0F - motion.surrender);
    const float kneel = motion.riding ? 0.0F : motion.surrender;

    Pose hips = root;
    if (!motion.riding) {
        const float bob = (std::abs(lift) * 0.045F * motion.stride * ground) - (0.035F * run);
        hips = root * Pose{at({0.0F, 0.93F + bob - (0.39F * crouch) - (0.44F * kneel), 0.0F})};
        const float lean = (-0.05F * walk) - (0.17F * run) - (1.15F * motion.swimming);
        hips = hips * Pose{Vec3{0.0F}, Pitch(lean * 0.4F) * YawRotation(swing * amplitude * 0.18F)};
    }
    At(limbs, HumanLimb::Hips) = hips;

    // Upper body twists against the legs.
    const float upperLean = (-0.03F * walk) - (0.14F * run) - (0.55F * motion.swimming) -
                            (motion.riding ? 0.04F : 0.0F) - (0.30F * crouch) +
                            (0.32F * motion.flinch);
    const Pose spine = hips * Pose{Vec3{0.0F}, Pitch(upperLean + breath) *
                                                   YawRotation((-swing * amplitude * 0.35F) +
                                                               (0.4F * motion.flinch) +
                                                               (motion.aimYaw * motion.aim))};
    At(limbs, HumanLimb::Chest) = spine;
    const float nod = std::sin(motion.seconds * 3.1F) * 0.07F * motion.talking;
    At(limbs, HumanLimb::Head) =
        spine * Pose{at({0.0F, 0.60F, -0.01F}), Pitch(-(upperLean * 0.8F) + nod +
                                                      (0.5F * motion.swimming) - (0.25F * kneel))};

    for (const float side : {1.0F, -1.0F}) {
        const auto& names = side > 0.0F ? kRightLimbs : kLeftLimbs;
        float shoulder = -amplitude * 0.85F * swing * side;
        float elbow = 0.16F + (0.18F * walk) + (0.95F * run);
        float out = 0.10F + (0.05F * run);
        const auto blend = [&](float amount, float toShoulder, float toElbow, float toOut) {
            shoulder = std::lerp(shoulder, toShoulder, amount);
            elbow = std::lerp(elbow, toElbow, amount);
            out = std::lerp(out, toOut, amount);
        };
        blend(motion.airborne, 0.35F, elbow, 0.65F);
        const float stroke = std::sin((motion.seconds * 3.2F) + (side > 0.0F ? 0.0F : kTau / 2.0F));
        blend(motion.swimming, 2.1F + (0.9F * stroke), 0.5F, out);
        if (side > 0.0F) {
            blend(motion.talking, 0.55F + (0.25F * std::sin(motion.seconds * 2.3F)), 1.15F, out);
        }
        if (motion.riding) {
            blend(1.0F, 0.45F, 1.0F, 0.08F);
        }
        // The aim is meant for the world, so whatever the back does is taken out again.
        const float level = (kTau * 0.25F) + motion.aimPitch - upperLean + (0.30F * motion.recoil);
        if (side > 0.0F) {
            blend(motion.aim, level, 0.04F + (0.25F * motion.recoil), -0.10F);
        } else if (!motion.riding) {
            blend(motion.aim, level - 0.10F, 0.35F, -0.42F);
        }
        blend(motion.reloading, 0.75F, 1.45F, side > 0.0F ? -0.15F : -0.35F);
        blend(motion.surrender, 2.55F, 0.70F, 0.45F);
        const Pose joint =
            spine * Pose{at({0.205F * side, 0.455F, 0.0F}), Roll(out * side) * Pitch(shoulder)};
        At(limbs, names[0]) = joint;
        At(limbs, names[1]) = joint * Pose{at({0.0F, -0.29F, 0.0F}), Pitch(elbow)};

        float thigh = amplitude * swing * side;
        float knee =
            (amplitude * 1.35F * Positive(lift * side)) + (0.10F * walk) + (0.25F * run * ground);
        float spread = 0.02F;
        thigh = std::lerp(thigh, side > 0.0F ? 0.75F : 0.15F, motion.airborne);
        knee = std::lerp(knee, side > 0.0F ? 1.05F : 0.65F, motion.airborne);
        const float kick = std::sin((motion.seconds * 5.0F) + (side > 0.0F ? 0.0F : kTau / 2.0F));
        thigh = std::lerp(thigh, -0.35F + (kick * 0.3F), motion.swimming);
        knee = std::lerp(knee, 0.35F, motion.swimming);
        thigh += (1.20F - (0.5F * thigh)) * crouch;
        knee += (2.00F - (0.5F * knee)) * crouch;
        thigh = std::lerp(thigh, 0.0F, kneel);
        knee = std::lerp(knee, 1.52F, kneel);
        if (motion.riding) {
            thigh = 1.05F;
            knee = 1.10F;
            spread = 0.42F;
        }
        const Pose hip =
            hips * Pose{at({0.095F * side, 0.0F, 0.0F}), Roll(spread * side) * Pitch(thigh)};
        At(limbs, names[2]) = hip;
        At(limbs, names[3]) = hip * Pose{at({0.0F, -0.43F, 0.0F}), Pitch(-knee)};
    }
    return limbs;
}

Pose RevolverGrip(float height) {
    // The barrel carries on along the forearm.
    return {Vec3{0.0F, -0.31F, -0.02F} * height, Pitch(-kTau * 0.25F)};
}

void DrawHuman(DrawList& list, const HumanLimbs& limbs, const HumanLook& look, bool skirt,
               bool armed) {
    const Vec3 size{look.height};
    const auto at = [&](const Vec3& offset) { return offset * look.height; };
    for (const auto& names : {kRightLimbs, kLeftLimbs}) {
        list.Add(ModelPart::HumanUpperArm, At(limbs, names[0]), look.shirt, size);
        const Pose& forearm = At(limbs, names[1]);
        list.Add(ModelPart::HumanForearm, forearm, look.shirt, size);
        list.Add(ModelPart::HumanHand, forearm * Pose{at({0.0F, -0.27F, 0.0F})}, look.skin, size);
        if (!skirt) {
            list.Add(ModelPart::HumanThigh, At(limbs, names[2]), look.trousers, size);
        }
        const Pose& shin = At(limbs, names[3]);
        list.Add(ModelPart::HumanShin, shin, look.trousers, size);
        list.Add(ModelPart::HumanBoot, shin * Pose{at({0.0F, -0.385F, 0.0F})}, look.boots, size);
    }
    if (skirt) {
        list.Add(ModelPart::HumanSkirt, At(limbs, HumanLimb::Hips), look.trousers, size);
    }
    const Pose& spine = At(limbs, HumanLimb::Chest);
    list.Add(ModelPart::HumanTorso, spine, look.shirt, size);
    if (look.hasVest) {
        list.Add(ModelPart::HumanVest, spine, look.vest, size);
    }
    const Pose& neck = At(limbs, HumanLimb::Head);
    list.Add(ModelPart::HumanHead, neck, look.skin, size);
    list.Add(ModelPart::HumanHair, neck, look.hair, size);
    if (look.hasHat) {
        list.Add(ModelPart::HumanHat, neck, look.hat, size);
    }
    if (armed) {
        list.Add(ModelPart::Revolver,
                 At(limbs, HumanLimb::RightForearm) * RevolverGrip(look.height));
    }
}

void DrawHuman(DrawList& list, const Pose& root, const HumanLook& look, const HumanMotion& motion) {
    DrawHuman(list, PoseHuman(root, look, motion), look, look.hasSkirt && !motion.riding,
              motion.armed);
}

namespace {

struct Quadruped {
    ModelPart body;
    ModelPart neck;
    float hipHeight;
    Vec3 frontLeg; ///< Joint offsets from the body centre, for the right side.
    Vec3 backLeg;
    Vec3 neckJoint;
    Vec3 tailJoint;
    float bodyHeight;
    Vec3 legScale;
};

constexpr Quadruped kHorse{ModelPart::HorseBody,
                           ModelPart::HorseNeck,
                           1.05F,
                           {0.17F, -0.17F, -0.55F},
                           {0.18F, -0.17F, 0.60F},
                           {0.0F, 0.14F, -0.68F},
                           {0.0F, 0.22F, 0.90F},
                           1.22F,
                           Vec3{1.0F}};
constexpr Quadruped kDeer{ModelPart::DeerBody,
                          ModelPart::DeerNeck,
                          0.80F,
                          {0.09F, -0.10F, -0.33F},
                          {0.10F, -0.08F, 0.38F},
                          {0.0F, 0.08F, -0.46F},
                          {0.0F, 0.0F, 0.0F},
                          0.90F,
                          {0.50F, 0.762F, 0.50F}};

float BodyBob(const AnimalMotion& motion) {
    const float gallop = std::clamp(motion.stride - 2.0F, 0.0F, 1.0F);
    const float quick = std::min(motion.stride, 2.0F) * 0.5F;
    return (std::sin(motion.phase * 2.0F) * 0.022F * quick * (1.0F - gallop)) +
           (std::sin(motion.phase) * 0.085F * gallop);
}

float BodyPitch(const AnimalMotion& motion) {
    return std::sin(motion.phase + 1.1F) * 0.075F * std::clamp(motion.stride - 2.0F, 0.0F, 1.0F);
}

} // namespace

Pose SaddleSeat(const AnimalMotion& motion) {
    const Pose body{{0.0F, kHorse.bodyHeight + BodyBob(motion), 0.0F}, Pitch(BodyPitch(motion))};
    return body * Pose{{0.0F, 0.47F, 0.04F}};
}

namespace {

struct AnimalPose {
    HorseLimbs limbs;
    float gallop{0.0F};
};

AnimalPose PoseAnimal(const Quadruped& rig, float down, const Pose& root,
                      const AnimalMotion& motion) {
    AnimalPose posed;
    const float gallop = std::clamp(motion.stride - 2.0F, 0.0F, 1.0F);
    posed.gallop = gallop;
    const float moving = std::min(motion.stride, 1.0F);
    const float amplitude = (0.36F * moving) +
                            (0.12F * std::clamp(motion.stride - 1.0F, 0.0F, 1.0F)) +
                            (0.22F * gallop);
    const Pose body =
        root * Pose{{0.0F, rig.bodyHeight + BodyBob(motion), 0.0F}, Pitch(BodyPitch(motion))};
    At(posed.limbs, HorseLimb::Body) = body;

    // Fractions of a stride: a four-beat walk, a diagonal trot, then a bounding gallop.
    const float trot = std::clamp(motion.stride - 1.0F, 0.0F, 1.0F) * (1.0F - gallop);
    const std::array<float, 4> walkOffsets{0.0F, 0.5F, 0.75F, 0.25F};
    const std::array<float, 4> trotOffsets{0.0F, 0.5F, 0.5F, 0.0F};
    const std::array<float, 4> gallopOffsets{0.0F, 0.12F, 0.50F, 0.62F};
    for (std::size_t leg = 0; leg < 4; ++leg) {
        const bool front = leg < 2;
        const float side = leg % 2 == 0 ? 1.0F : -1.0F;
        const float offset = (walkOffsets[leg] * (1.0F - trot - gallop)) +
                             (trotOffsets[leg] * trot) + (gallopOffsets[leg] * gallop);
        const float angle = motion.phase + (offset * kTau);
        const float upper = (amplitude * std::sin(angle)) + (front ? 0.02F : -0.06F);
        const float bend = (amplitude * 1.6F * Positive(std::cos(angle))) + (front ? 0.02F : 0.10F);
        Vec3 joint = front ? rig.frontLeg : rig.backLeg;
        joint.x *= side;
        const Pose hip = body * Pose{joint, Pitch(upper)};
        posed.limbs[2 + (leg * 2)] = hip;
        posed.limbs[3 + (leg * 2)] =
            hip * Pose{{0.0F, -0.52F * rig.legScale.y, 0.0F}, Pitch(-bend)};
    }

    const float nod = (std::sin(motion.phase * (gallop > 0.5F ? 1.0F : 2.0F)) * 0.05F * moving) +
                      (std::sin(motion.seconds * 0.9F) * 0.025F);
    At(posed.limbs, HorseLimb::Neck) =
        body * Pose{rig.neckJoint, Pitch(-(down * motion.grazing) - (0.22F * gallop) + nod)};
    return posed;
}

void DrawQuadruped(DrawList& list, const Quadruped& rig, const HorseLimbs& limbs,
                   const Vec3& coat) {
    list.Add(rig.body, At(limbs, HorseLimb::Body), coat);
    list.Add(rig.neck, At(limbs, HorseLimb::Neck), coat);
    for (std::size_t leg = 0; leg < 4; ++leg) {
        list.Add(ModelPart::HorseUpperLeg, limbs[2 + (leg * 2)], coat, rig.legScale);
        list.Add(ModelPart::HorseLowerLeg, limbs[3 + (leg * 2)], coat * 0.75F, rig.legScale);
    }
}

void DrawTack(DrawList& list, const HorseLimbs& limbs, const Vec3& coat, const Quat& tail,
              bool saddled) {
    const Pose& body = At(limbs, HorseLimb::Body);
    list.Add(ModelPart::HorseMane, At(limbs, HorseLimb::Neck), coat * 0.22F);
    list.Add(ModelPart::HorseTail, body * Pose{kHorse.tailJoint, tail}, coat * 0.22F);
    if (saddled) {
        list.Add(ModelPart::Saddle, body);
    }
}

constexpr float kHorseHeadDown = 1.35F;

} // namespace

HorseLimbs PoseHorse(const Pose& root, const AnimalMotion& motion) {
    return PoseAnimal(kHorse, kHorseHeadDown, root, motion).limbs;
}

void DrawHorse(DrawList& list, const HorseLimbs& limbs, const Vec3& coat) {
    DrawQuadruped(list, kHorse, limbs, coat);
    DrawTack(list, limbs, coat, Quat{1.0F, 0.0F, 0.0F, 0.0F}, true);
}

void DrawAnimal(DrawList& list, const Pose& root, Species species, const Vec3& coat,
                const AnimalMotion& motion) {
    const bool horse = species == Species::Horse;
    const Quadruped& rig = horse ? kHorse : kDeer;
    const AnimalPose posed = PoseAnimal(rig, horse ? kHorseHeadDown : 1.75F, root, motion);
    DrawQuadruped(list, rig, posed.limbs, coat);
    if (horse) {
        const float flick = std::sin(motion.seconds * 1.3F) * 0.12F;
        DrawTack(list, posed.limbs, coat, Pitch(-0.75F * posed.gallop) * Roll(flick),
                 motion.saddled);
    } else if (species == Species::Stag) {
        list.Add(ModelPart::Antlers, At(posed.limbs, HorseLimb::Neck));
    }
}

void DrawBird(DrawList& list, const Pose& root, float wingBeat, float scale) {
    list.Add(ModelPart::BirdBody, root, Vec3{0.5F}, Vec3{scale});
    const float angle = 0.12F + (wingBeat * 0.5F);
    list.Add(ModelPart::BirdWing, root * Pose{Vec3{0.05F, 0.02F, -0.05F} * scale, Roll(angle)},
             Vec3{0.5F}, Vec3{scale});
    // The same wing turned half around; it is symmetrical front to back.
    list.Add(ModelPart::BirdWing,
             root *
                 Pose{Vec3{-0.05F, 0.02F, -0.05F} * scale, Roll(-angle) * YawRotation(kTau / 2.0F)},
             Vec3{0.5F}, Vec3{scale});
}

} // namespace frontier
