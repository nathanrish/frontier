#include "frontier/gameplay/horse.h"

#include "frontier/gameplay/player.h"

#include "model_file.h"

#include <cmath>
#include <numbers>

namespace frontier {

namespace {

constexpr float kTau = 2.0F * std::numbers::pi_v<float>;
constexpr float kToe = 0.059F; ///< From the joint in the hoof forward to its tip, in metres.

/// In the order of tools/shape_horse.py. Each leg has the joints of LegJoint.
enum Joint : std::uint8_t { Barrel, Rump, Neck, UpperNeck, Head, Tail, MidTail, TailEnd, FirstLeg };
enum LegJoint : std::uint8_t { Top, Middle, Low, Fetlock, Hoof, kLegJoints };
constexpr std::size_t kJoints = FirstLeg + (std::size_t{HorseBody::kLegs} * kLegJoints);

/// Turns about x. Positive lifts the nose, and swings a hanging leg forward.
Quat Pitch(float angle) {
    return glm::angleAxis(angle, Vec3{1.0F, 0.0F, 0.0F});
}

/// Seen from the side: x is forward, y is up.
Vec2 Side(const Vec3& v) {
    return {-v.z, v.y};
}
Vec2 Turn(const Vec2& v, float pitch) {
    const float c = std::cos(pitch);
    const float s = std::sin(pitch);
    return {(c * v.x) - (s * v.y), (s * v.x) + (c * v.y)};
}
float AngleOf(const Vec2& v) {
    return std::atan2(v.y, v.x);
}
float Wave(float turns) {
    return std::cos(kTau * turns);
}

struct Gait {
    float moving;  ///< 0 standing, 1 well under way.
    float trot;    ///< 0 walking, 1 trotting or faster.
    float gallop;  ///< 0 trotting or slower, 1 galloping.
    float carried; ///< The part of a stride each hoof spends on the ground.
};

Gait GaitOf(float speed) {
    Gait gait{};
    gait.moving = Smoothstep(0.0F, 0.7F, speed);
    gait.trot = Smoothstep(1.9F, 2.8F, speed);
    gait.gallop = Smoothstep(6.3F, 8.3F, speed);
    const float walking = 0.60F;
    const float trotting = glm::mix(0.44F, 0.33F, Smoothstep(2.5F, 6.0F, speed));
    const float galloping = glm::mix(0.27F, 0.20F, Smoothstep(8.0F, 13.5F, speed));
    gait.carried = glm::mix(glm::mix(walking, trotting, gait.trot), galloping, gait.gallop);
    return gait;
}

/// Turns of the stride since a hoof touched down, from 0 to 1.
float SinceTouchdown(std::size_t leg, const Gait& gait, float phase) {
    // A walk in four even beats, a trot on diagonal pairs, and a gallop led by the left foreleg.
    // Counted onwards from one gait to the next, so that no leg has to run backwards.
    constexpr std::array kWalk{0.75F, 0.25F, 0.5F, 0.0F};
    constexpr std::array kTrot{1.0F, 0.5F, 0.5F, 0.0F};
    constexpr std::array kGallop{1.42F, 0.56F, 0.12F, 0.0F};
    const float start =
        glm::mix(glm::mix(kWalk[leg], kTrot[leg], gait.trot), kGallop[leg], gait.gallop);
    return glm::fract((phase / kTau) - start);
}

/// A foot seen from the side, relative to where it stands at rest.
struct Step {
    float forward{0.0F};
    float height{0.0F};
    float hoof{0.0F};    ///< Pitch of the hoof. Below zero, the heel is up.
    float pastern{0.0F}; ///< Pitch of the bone above it. Above zero, it sinks under the load.
};

Step StepOf(std::size_t leg, const Gait& gait, const AnimalMotion& motion) {
    const bool fore = leg < 2;
    const float reach = HorseBody::StrideLength(motion.speed) * gait.carried * gait.moving;
    const float since = SinceTouchdown(leg, gait, motion.phase);
    const float effort = glm::mix(0.6F, 1.0F, gait.trot);
    Step step;
    if (since < gait.carried) {
        const float t = since / gait.carried;
        step.forward = reach * (0.5F - t);
        const float leaving = Smoothstep(0.60F, 1.0F, t);
        step.hoof = -0.80F * leaving;
        step.pastern = (0.38F * effort * std::sin(t * kTau * 0.5F)) - (0.45F * leaving);
    } else {
        // Leaves and meets the ground at the speed of the ground, so nothing jerks.
        const float t = (since - gait.carried) / (1.0F - gait.carried);
        const float drag = -reach / gait.carried * (1.0F - gait.carried);
        const float t2 = t * t;
        const float t3 = t2 * t;
        step.forward = (((2.0F * t3) - (3.0F * t2) + 1.0F) * -0.5F * reach) +
                       ((t3 - (2.0F * t2) + t) * drag) +
                       (((-2.0F * t3) + (3.0F * t2)) * 0.5F * reach) + ((t3 - t2) * drag);
        const float lift =
            glm::mix(glm::mix(0.10F, 0.17F, gait.trot), 0.30F, gait.gallop) * (fore ? 1.0F : 0.75F);
        const float arc = std::sin(t * kTau * 0.5F);
        step.height = lift * arc * arc * (1.0F + (0.5F * (0.5F - t)));
        const float tucked = Smoothstep(0.0F, 0.25F, t) * (1.0F - Smoothstep(0.45F, 0.9F, t));
        const float left = 1.0F - Smoothstep(0.0F, 0.5F, t);
        step.hoof = (-0.80F * left) - (0.55F * effort * tucked);
        step.pastern = (-0.45F * left) - (0.50F * effort * tucked);
    }
    step.forward -= (fore ? 0.05F : 0.0F) * gait.moving;
    step.height *= gait.moving;
    step.hoof *= gait.moving;
    step.pastern *= gait.moving;
    return step;
}

struct Carriage {
    float lift{0.0F};
    float pitch{0.0F};
};

/// How the barrel rides over the legs.
Carriage CarriageOf(const Gait& gait, const AnimalMotion& motion) {
    const float turns = motion.phase / kTau;
    const float still = 1.0F - gait.moving;
    // The trunk is lowest when a pair of legs is halfway through carrying it.
    const float middle = gait.carried * 0.5F;
    const float walk = 0.012F * Wave(2.0F * (turns - middle)) * (1.0F - gait.trot);
    const float trot = -0.030F * Wave(2.0F * (turns - middle)) * gait.trot * (1.0F - gait.gallop);
    const float gallop = 0.055F * Wave(turns - 0.87F) * gait.gallop;
    // On a hill the lower legs have further to reach, so the body crouches. It leans with the hill,
    // but a little less than the hill does.
    const float steep = std::abs(motion.footing.slope);
    const float crouch = steep * (0.05F + (0.58F * gait.moving));
    return {motion.footing.lift - crouch + ((walk + trot + gallop - 0.022F) * gait.moving) +
                (0.003F * std::sin(motion.seconds * 1.4F) * still),
            (0.075F * Wave(turns - 0.15F) * gait.gallop) -
                (0.06F * Smoothstep(0.0F, 1.0F, motion.grazing) * still) +
                (0.85F * motion.footing.slope)};
}

constexpr Vec3 kPivot{0.0F, 1.31F, 0.0F};

Pose BarrelPose(const Carriage& carriage) {
    // Pitches about the middle of the trunk.
    const Pose middle{kPivot + Vec3{0.0F, carriage.lift, 0.0F}, Pitch(carriage.pitch)};
    return middle * Pose{-kPivot};
}

} // namespace

float HorseBody::StrideLength(float speed) {
    static const Walker::Tuning tuning = HorseTuning();
    return tuning.strideLength + (tuning.strideGrowth * speed);
}

bool HorseBody::Planted(Leg leg, const AnimalMotion& motion) {
    const Gait gait = GaitOf(motion.speed);
    return SinceTouchdown(leg, gait, motion.phase) < gait.carried;
}

Footing HorseBody::FootingOn(const AnimalMotion& motion,
                             const std::function<float(const Vec3&)>& height) const {
    const Gait gait = GaitOf(motion.speed);
    Footing footing;
    for (std::size_t leg = 0; leg < kLegs; ++leg) {
        Vec3 tip = skeleton_.RestPosition(static_cast<int>(FirstLeg + (leg * kLegJoints) + Hoof));
        tip.y = 0.0F;
        tip.z -= kToe + StepOf(leg, gait, motion).forward;
        footing.hooves[leg] = height(tip);
    }
    // Measured where the legs stand at rest, so that the body does not sway with every step.
    constexpr float kReach = 0.6F;
    const float ahead = height({0.0F, 0.0F, -kReach});
    const float behind = height({0.0F, 0.0F, kReach});
    footing.lift = (ahead + behind) * 0.5F;
    footing.slope = std::clamp(std::atan2(ahead - behind, 2.0F * kReach), -0.6F, 0.6F);
    return footing;
}

Pose HorseBody::Seat(const AnimalMotion& motion) {
    return BarrelPose(CarriageOf(GaitOf(motion.speed), motion)) * Pose{{0.0F, 1.775F, -0.09F}};
}

Result<HorseBody> HorseBody::Parse(std::span<const std::byte> file) {
    const auto bad = [] {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
                                     .subsystem = "game",
                                     .message = "horse file is damaged",
                                     .recoverability = Recoverability::Recoverable,
                                     .resource = {},
                                     .context = {}});
    };
    Reader reader(file);
    std::vector<int> parents;
    if (!ReadBones(reader, 1, parents) || parents.size() != kJoints) {
        return bad();
    }
    HorseBody horse;
    ReadRest(reader, parents, horse.skeleton_);
    for (SkinnedModel& model : horse.levels_) {
        if (!ReadModel(reader, kJoints, model)) {
            return bad();
        }
    }
    if (reader.Take<std::uint32_t>() != 0 || !reader.Done()) { // It brings no recorded clips.
        return bad();
    }
    return horse;
}

void HorseBody::Animate(const AnimalMotion& motion, std::vector<JointMatrix>& matrices) const {
    const Gait gait = GaitOf(motion.speed);
    const Carriage carriage = CarriageOf(gait, motion);
    const float turns = motion.phase / kTau;
    const float seconds = motion.seconds;
    const float still = 1.0F - gait.moving;
    std::vector<JointPose> pose(skeleton_.Rest().begin(), skeleton_.Rest().end());

    const Pose barrel = BarrelPose(carriage) * Pose{pose[Barrel].position};
    pose[Barrel] = {barrel.position, barrel.rotation};
    // At a gallop the back folds as the hind legs reach forward, and opens as they push.
    const float fold = 0.13F * Wave(turns + 0.02F) * gait.gallop;
    pose[Rump].rotation = Pitch(fold);

    const float down = Smoothstep(0.0F, 1.0F, motion.grazing) * still;
    const float nod = ((0.045F * Wave((2.0F * turns) - 0.1F) * (1.0F - gait.trot)) +
                       (0.10F * Wave(turns + 0.40F) * gait.gallop)) *
                      gait.moving;
    const float forward = (0.05F * gait.trot) + (0.24F * gait.gallop);
    const float look = std::sin(seconds * 0.37F) * std::sin(seconds * 0.23F) * 0.16F * still;
    const float chew = std::sin(seconds * 0.9F) * 0.03F;
    pose[Neck].rotation = YawRotation(look) * Pitch(nod - forward - (1.62F * down));
    pose[UpperNeck].rotation =
        YawRotation(look) * Pitch((0.4F * nod) - (0.25F * forward) - (0.55F * down) + chew * 0.5F);
    pose[Head].rotation = Pitch((0.35F * forward) - (0.6F * nod) + (1.10F * down) + chew);

    const float stream = (0.10F * gait.trot) + (0.34F * gait.gallop);
    const float swish = (std::sin(seconds * 1.1F) * std::sin(seconds * 0.31F) * 0.22F * still) +
                        (0.07F * std::sin(kTau * turns) * gait.moving);
    const auto sway = [&](Joint joint, float share, float late) {
        const float flow = 0.05F * std::sin((kTau * turns * 2.0F) - late) * gait.moving;
        pose[joint].rotation =
            Pitch(-(stream * share) + flow) * glm::angleAxis(swish * share, Vec3{0.0F, 0.0F, 1.0F});
    };
    sway(Tail, 1.2F, 0.0F);
    sway(MidTail, 0.8F, 1.0F);
    sway(TailEnd, 0.5F, 2.0F);

    for (std::size_t leg = 0; leg < kLegs; ++leg) {
        const bool fore = leg < 2;
        const std::size_t first = FirstLeg + (leg * kLegJoints);
        std::array<Vec2, kLegJoints> rest{};
        for (std::size_t i = 0; i < kLegJoints; ++i) {
            rest[i] = Side(skeleton_.RestPosition(static_cast<int>(first + i)));
        }
        // Where the leg hangs from, and how far everything above it has turned.
        const float above = carriage.pitch + (fore ? 0.0F : fold);
        const auto carried = [&](const Vec2& at, const Vec2& joint, const Vec2& moved, float by) {
            return moved + Turn(at - joint, by);
        };
        const Vec2 barrelRest = Side(skeleton_.RestPosition(Barrel));
        const Vec2 barrelNow = Side(barrel.position);
        const Vec2 rumpRest = Side(skeleton_.RestPosition(Rump));
        Vec2 top = fore ? carried(rest[Top], barrelRest, barrelNow, carriage.pitch)
                        : carried(rest[Top], rumpRest,
                                  carried(rumpRest, barrelRest, barrelNow, carriage.pitch), above);

        // From the tip of the hoof up to the fetlock.
        Step step = StepOf(leg, gait, motion);
        step.hoof += motion.footing.slope;
        step.pastern += 0.5F * motion.footing.slope;
        const Vec2 tipRest{rest[Hoof].x + kToe, 0.0F};
        const Vec2 tip = tipRest + Vec2{step.forward, step.height + motion.footing.hooves[leg]};
        const Vec2 hoof = tip + Turn(rest[Hoof] - tipRest, step.hoof);
        const Vec2 fetlock = hoof + Turn(rest[Fetlock] - rest[Hoof], step.pastern);

        // The two joints between bend together, as tendons make them do, until the leg is as long
        // as it has to be. The foreleg folds at the knee, the hind leg at stifle and hock.
        const float upper = fore ? 0.65F : -1.0F;
        const float lower = fore ? -1.45F : 1.12F;
        const auto hang = [&](float bend) {
            return (rest[Middle] - rest[Top]) + Turn(rest[Low] - rest[Middle], upper * bend) +
                   Turn(rest[Fetlock] - rest[Low], (upper + lower) * bend);
        };

        float straight = fore ? 0.0F : -0.45F;
        // At the ends of a long step the shoulder slides along the ribs and the hip tilts, which
        // gives the leg the last few centimetres.
        const float missing = glm::length(fetlock - top) - glm::length(hang(straight));
        const Vec2 slide =
            glm::normalize(fetlock - top) *
            std::clamp(missing, 0.0F, 0.10F + (0.12F * std::abs(motion.footing.slope)));
        top += slide;
        const float wanted = glm::length(fetlock - top);
        float folded = 2.0F;
        for (int i = 0; i < 16; ++i) {
            const float middle = (straight + folded) * 0.5F;
            (glm::length(hang(middle)) > wanted ? straight : folded) = middle;
        }
        const float bend = (straight + folded) * 0.5F;
        const float aim = AngleOf(fetlock - top) - AngleOf(hang(bend));

        const Vec2 slid = Turn(slide, -above);
        pose[first + Top].position += Vec3{0.0F, slid.y, -slid.x};
        pose[first + Top].rotation = Pitch(aim - above);
        pose[first + Middle].rotation = Pitch(upper * bend);
        pose[first + Low].rotation = Pitch(lower * bend);
        const float shin = aim + ((upper + lower) * bend);
        pose[first + Fetlock].rotation = Pitch(step.pastern - shin);
        pose[first + Hoof].rotation = Pitch(step.hoof - step.pastern);
    }
    skeleton_.Pose(pose, matrices);
}

void HorseBody::Animate(const HorseLimbs& limbs, std::vector<JointMatrix>& matrices) const {
    const auto limb = [&](HorseLimb name) { return limbs[static_cast<std::size_t>(name)]; };
    const Pose body = limb(HorseLimb::Body);
    const Quat still{1.0F, 0.0F, 0.0F, 0.0F};
    std::vector<JointPose> pose(skeleton_.Rest().begin(), skeleton_.Rest().end());
    const Vec3 barrel = pose[Barrel].position;
    // The limbs belong to a slightly smaller horse, whose body has its middle at this height.
    constexpr float kMiddle = 1.22F;
    pose[Barrel] = {body.position + (body.rotation * Vec3{0.0F, barrel.y - kMiddle, barrel.z}),
                    body.rotation};
    const Quat neck = glm::conjugate(body.rotation) * limb(HorseLimb::Neck).rotation;
    pose[Neck].rotation = glm::slerp(still, neck, 0.7F);
    pose[UpperNeck].rotation = glm::slerp(still, neck, 0.3F);
    for (std::size_t leg = 0; leg < kLegs; ++leg) {
        const std::size_t first = FirstLeg + (leg * kLegJoints);
        const Quat upper = limbs[2 + (leg * 2)].rotation;
        const Quat lower = limbs[3 + (leg * 2)].rotation;
        // The shoulder blade goes half of the way with the foreleg. The hip goes all of it.
        const Quat turn = glm::conjugate(body.rotation) * upper;
        const Quat top = leg < 2 ? glm::slerp(still, turn, 0.4F) : turn;
        pose[first + Top].rotation = top;
        pose[first + Middle].rotation = glm::conjugate(top) * turn;
        pose[first + Low].rotation = glm::conjugate(upper) * lower;
    }
    skeleton_.Pose(pose, matrices);
}

} // namespace frontier
