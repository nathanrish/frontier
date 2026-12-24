#include "frontier/gameplay/figure.h"

#include <cmath>
#include <numbers>

namespace frontier {

namespace {

constexpr float kTau = 2.0F * std::numbers::pi_v<float>;

enum Joint : std::uint8_t {
    Hips,
    Spine,
    Chest,
    Head,
    // The right side comes first, then the same again for the left.
    UpperArm,
    Forearm,
    Hand,
    Thigh,
    Shin,
    Foot,
    kSideJoints = 6,
    kJoints = UpperArm + (2 * kSideJoints)
};

int OnSide(Joint joint, float side) {
    return joint + (side > 0.0F ? 0 : static_cast<int>(kSideJoints));
}

Quat Pitch(float angle) {
    return glm::angleAxis(angle, Vec3{1.0F, 0.0F, 0.0F});
}
Quat Roll(float angle) {
    return glm::angleAxis(angle, Vec3{0.0F, 0.0F, 1.0F});
}

} // namespace

Figure::Figure() {
    BuildSkeleton();
    BuildMovements();
    BuildMesh();
}

void Figure::BuildSkeleton() {
    skeleton_.Add(Skeleton::kNoParent, {{0.0F, 0.93F, 0.0F}});
    skeleton_.Add(Hips, {{0.0F, 0.14F, 0.0F}});
    skeleton_.Add(Spine, {{0.0F, 0.18F, 0.0F}});
    skeleton_.Add(Chest, {{0.0F, 0.28F, -0.01F}});
    for (const float side : {1.0F, -1.0F}) {
        const int arm = skeleton_.Add(Chest, {{0.205F * side, 0.135F, 0.0F}});
        const int forearm = skeleton_.Add(arm, {{0.0F, -0.29F, 0.0F}});
        skeleton_.Add(forearm, {{0.0F, -0.26F, 0.0F}});
        const int thigh = skeleton_.Add(Hips, {{0.095F * side, 0.0F, 0.0F}});
        const int shin = skeleton_.Add(thigh, {{0.0F, -0.43F, 0.0F}});
        skeleton_.Add(shin, {{0.0F, -0.41F, 0.0F}});
    }
}

void Figure::BuildMovements() {
    constexpr std::size_t kFrames = 32;
    for (std::size_t i = 0; i < clips_.size(); ++i) {
        Clip& clip = clips_[i];
        const auto movement = static_cast<Movement>(i);
        const bool still = movement == Jump || movement == Ride;
        const std::size_t frames = still ? 1 : kFrames;
        clip.joints = kJoints;
        // Walking and running are timed by the phase of the step, so only their length differs.
        clip.framesPerSecond = movement == Idle ? 8.0F : movement == Talk ? 12.0F : 30.0F;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const float turn = kTau * static_cast<float>(frame) / static_cast<float>(frames);
            const float swing = std::sin(turn);
            const float lift = std::cos(turn);
            std::vector<JointPose> pose(skeleton_.Rest().begin(), skeleton_.Rest().end());
            const float step = movement == Walk ? 0.46F : movement == Run ? 0.85F : 0.0F;
            const float lean = movement == Run    ? -0.24F
                               : movement == Walk ? -0.06F
                               : movement == Swim ? -1.25F
                                                  : 0.0F;
            pose[Hips].position.y +=
                std::abs(lift) * 0.09F * step - (movement == Run ? 0.09F : 0.0F);
            if (movement == Ride) {
                pose[Hips].position = Vec3{0.0F}; // The root is the seat.
            }
            pose[Hips].rotation = Pitch(lean * 0.4F) * YawRotation(swing * step * 0.18F);
            const float breath = movement == Idle || movement == Talk ? swing * 0.02F : 0.0F;
            pose[Spine].rotation =
                Pitch((lean * 0.3F) + breath) * YawRotation(-swing * step * 0.2F);
            pose[Chest].rotation = Pitch(lean * 0.3F) * YawRotation(-swing * step * 0.2F);
            pose[Head].rotation =
                Pitch((-lean * 0.7F) + (movement == Talk ? std::sin(turn * 2.0F) * 0.08F : 0.0F));
            for (const float side : {1.0F, -1.0F}) {
                const auto joint = [&](Joint name) -> Quat& {
                    return pose[static_cast<std::size_t>(OnSide(name, side))].rotation;
                };
                float thigh = step * swing * side;
                float knee = (step * 1.35F * std::max(lift * side, 0.0F)) + (step * 0.22F);
                float shoulder = -step * 0.85F * swing * side;
                float elbow = movement == Run ? 1.25F : 0.2F;
                float out = 0.1F;
                float spread = 0.02F;
                switch (movement) {
                case Talk:
                    if (side > 0.0F) {
                        shoulder = 0.55F + (0.25F * swing);
                        elbow = 1.15F + (0.2F * lift);
                    }
                    break;
                case Jump:
                    thigh = side > 0.0F ? 0.75F : 0.15F;
                    knee = side > 0.0F ? 1.05F : 0.65F;
                    shoulder = 0.35F;
                    out = 0.65F;
                    break;
                case Swim:
                    thigh = -0.1F + (0.3F * swing * side);
                    knee = 0.35F;
                    shoulder = 2.1F + (0.9F * swing * side);
                    elbow = 0.5F;
                    break;
                case Ride:
                    thigh = 1.05F;
                    knee = 1.1F;
                    spread = 0.42F;
                    shoulder = 0.45F;
                    elbow = 1.0F;
                    break;
                default: break;
                }
                joint(UpperArm) = Roll(out * side) * Pitch(shoulder);
                joint(Forearm) = Pitch(elbow);
                joint(Thigh) = Roll(spread * side) * Pitch(thigh);
                joint(Shin) = Pitch(-knee);
                joint(Foot) = Pitch((knee - thigh) * 0.35F);
            }
            clip.keys.insert(clip.keys.end(), pose.begin(), pose.end());
        }
    }
}

void Figure::AddTube(const std::vector<Ring>& rings, const Vec3& color) {
    constexpr std::uint32_t kSides = 14;
    const auto first = static_cast<std::uint32_t>(mesh_.vertices.size());
    for (std::size_t i = 0; i < rings.size(); ++i) {
        const Ring& ring = rings[i];
        const Vec3 along = glm::normalize(rings[std::min(i + 1, rings.size() - 1)].center -
                                          rings[i == 0 ? 0 : i - 1].center);
        const Vec3 across = std::abs(along.x) > 0.8F ? Vec3{0.0F, 0.0F, 1.0F} : Vec3{1.0F, 0, 0};
        const Vec3 v = glm::normalize(glm::cross(along, across));
        const Vec3 u = glm::cross(v, along);
        const auto share = static_cast<std::uint8_t>(std::lround(ring.share * 255.0F));
        // The ends close to a point, and face along the tube.
        const float end = i == 0 ? -1.0F : i + 1 == rings.size() ? 1.0F : 0.0F;
        for (std::uint32_t side = 0; side < kSides; ++side) {
            const float angle = kTau * static_cast<float>(side) / static_cast<float>(kSides);
            const Vec3 out = (u * std::cos(angle)) + (v * std::sin(angle));
            const Vec3 normal = end == 0.0F ? out : along * end;
            mesh_.vertices.push_back({ring.center + (out * ring.radius),
                                      PackNormal(normal, SurfaceKind::Cloth),
                                      PackColor(color, 0.0F), 0});
            skin_.push_back({.joints = {static_cast<std::uint8_t>(ring.joint),
                                        static_cast<std::uint8_t>(ring.next), 0, 0},
                             .weights = {static_cast<std::uint8_t>(255 - share), share, 0, 0}});
        }
    }
    for (std::uint32_t ring = 0; ring + 1 < rings.size(); ++ring) {
        for (std::uint32_t side = 0; side < kSides; ++side) {
            const std::uint32_t a = first + (ring * kSides) + side;
            const std::uint32_t b = first + (ring * kSides) + ((side + 1) % kSides);
            for (const std::uint32_t index : {a, b, a + kSides, b, b + kSides, a + kSides}) {
                mesh_.indices.push_back(index);
            }
        }
    }
}

void Figure::BuildMesh() {
    constexpr Vec3 kGrey{0.5F};
    constexpr Vec3 kDark{0.32F};
    const auto at = [&](int joint, const Vec3& offset = Vec3{0.0F}) {
        return skeleton_.RestPosition(joint) + offset;
    };
    // A limb around a bend: the weight moves over to the next bone across a few rings.
    const auto bend = [&](std::vector<Ring>& rings, int above, int below, float radius) {
        for (const float t : {-1.0F, -0.5F, 0.0F, 0.5F, 1.0F}) {
            rings.push_back({at(below, {0.0F, -0.07F * t, 0.0F}), radius, above, below,
                             Smoothstep(-1.0F, 1.0F, t)});
        }
    };

    AddTube({{at(Hips, {0, -0.10F, 0}), 0.01F, Hips},
             {at(Hips, {0, -0.08F, 0}), 0.13F, Hips},
             {at(Hips), 0.165F, Hips},
             {at(Hips, {0, 0.07F, 0}), 0.15F, Hips, Spine, 0.25F},
             {at(Spine), 0.14F, Hips, Spine, 0.5F},
             {at(Spine, {0, 0.09F, 0}), 0.15F, Spine, Chest, 0.25F},
             {at(Chest), 0.17F, Spine, Chest, 0.5F},
             {at(Chest, {0, 0.08F, 0}), 0.185F, Chest},
             {at(Chest, {0, 0.15F, 0}), 0.16F, Chest},
             {at(Chest, {0, 0.20F, 0}), 0.08F, Chest},
             {at(Head, {0, -0.03F, 0}), 0.055F, Chest, Head, 0.5F},
             {at(Head, {0, 0.03F, 0}), 0.06F, Head},
             {at(Head, {0, 0.03F, 0}), 0.01F, Head}},
            kGrey);
    AddTube({{at(Head, {0, 0.0F, -0.02F}), 0.01F, Head},
             {at(Head, {0, 0.02F, -0.02F}), 0.06F, Head},
             {at(Head, {0, 0.08F, -0.02F}), 0.092F, Head},
             {at(Head, {0, 0.15F, -0.015F}), 0.102F, Head},
             {at(Head, {0, 0.21F, -0.01F}), 0.085F, Head},
             {at(Head, {0, 0.25F, -0.01F}), 0.045F, Head},
             {at(Head, {0, 0.262F, -0.01F}), 0.005F, Head}},
            kGrey);
    // A nose shows which way the figure faces.
    AddTube({{at(Head, {0, 0.13F, -0.10F}), 0.02F, Head},
             {at(Head, {0, 0.125F, -0.135F}), 0.012F, Head},
             {at(Head, {0, 0.125F, -0.14F}), 0.001F, Head}},
            kDark);
    for (const float side : {1.0F, -1.0F}) {
        const int arm = OnSide(UpperArm, side);
        const int forearm = OnSide(Forearm, side);
        const int hand = OnSide(Hand, side);
        std::vector<Ring> rings{{at(arm, {0, 0.055F, 0}), 0.005F, arm, Chest, 0.4F},
                                {at(arm, {0, 0.045F, 0}), 0.04F, arm, Chest, 0.4F},
                                {at(arm), 0.065F, arm, Chest, 0.3F},
                                {at(arm, {0, -0.08F, 0}), 0.056F, arm}};
        bend(rings, arm, forearm, 0.045F);
        rings.push_back({at(hand, {0, 0.02F, 0}), 0.033F, forearm});
        rings.push_back({at(hand, {0, 0.018F, 0}), 0.002F, forearm});
        AddTube(rings, kGrey);
        AddTube({{at(hand, {0, 0.03F, 0}), 0.005F, hand},
                 {at(hand, {0, 0.02F, 0}), 0.03F, hand},
                 {at(hand, {0, -0.05F, 0}), 0.043F, hand},
                 {at(hand, {0, -0.11F, 0}), 0.03F, hand},
                 {at(hand, {0, -0.13F, 0}), 0.002F, hand}},
                kDark);

        const int thigh = OnSide(Thigh, side);
        const int shin = OnSide(Shin, side);
        const int foot = OnSide(Foot, side);
        rings = {{at(thigh, {0, 0.05F, 0}), 0.005F, thigh, Hips, 0.5F},
                 {at(thigh, {0, 0.03F, 0}), 0.07F, thigh, Hips, 0.5F},
                 {at(thigh, {0, -0.04F, 0}), 0.09F, thigh, Hips, 0.2F},
                 {at(thigh, {0, -0.16F, 0}), 0.08F, thigh}};
        bend(rings, thigh, shin, 0.06F);
        rings.push_back({at(shin, {0, -0.15F, 0}), 0.062F, shin});
        rings.push_back({at(foot, {0, 0.01F, 0}), 0.042F, shin});
        rings.push_back({at(foot, {0, 0.0F, 0}), 0.002F, shin});
        AddTube(rings, kGrey);
        AddTube({{at(foot, {0, -0.03F, 0.07F}), 0.005F, foot},
                 {at(foot, {0, -0.03F, 0.06F}), 0.045F, foot},
                 {at(foot, {0, -0.03F, -0.04F}), 0.055F, foot},
                 {at(foot, {0, -0.045F, -0.15F}), 0.042F, foot},
                 {at(foot, {0, -0.05F, -0.19F}), 0.004F, foot}},
                kDark);
    }
}

void Figure::Animate(const HumanMotion& motion, std::vector<JointMatrix>& matrices) const {
    const float air = std::clamp(motion.airborne, 0.0F, 1.0F);
    const float water = std::clamp(motion.swimming, 0.0F, 1.0F);
    const float ground = motion.riding ? 0.0F : (1.0F - air) * (1.0F - water);
    const float moving = std::clamp(motion.stride, 0.0F, 1.0F);
    const float run = std::clamp(motion.stride - 1.0F, 0.0F, 1.0F);
    const float talk = std::clamp(motion.talking, 0.0F, 1.0F);
    // Walking and running share the step, so they stay in time with each other and the ground.
    const auto stepped = [&](Movement movement) {
        return motion.phase / kTau * clips_[movement].Duration();
    };
    const std::array layers{
        ClipLayer{&clips_[Idle], motion.seconds, ground * (1.0F - moving) * (1.0F - talk)},
        ClipLayer{&clips_[Talk], motion.seconds, ground * (1.0F - moving) * talk},
        ClipLayer{&clips_[Walk], stepped(Walk), ground * moving * (1.0F - run)},
        ClipLayer{&clips_[Run], stepped(Run), ground * run},
        ClipLayer{&clips_[Jump], 0.0F, motion.riding ? 0.0F : air * (1.0F - water)},
        ClipLayer{&clips_[Swim], motion.seconds * 0.6F, motion.riding ? 0.0F : water},
        ClipLayer{&clips_[Ride], 0.0F, motion.riding ? 1.0F : 0.0F}};
    std::vector<JointPose> pose(skeleton_.Rest().begin(), skeleton_.Rest().end());
    BlendClips(layers, pose);
    skeleton_.Pose(pose, matrices);
}

Vec3 MuzzleOf(const HumanDraw& person) {
    const HumanLimbs limbs =
        person.limbs ? *person.limbs : PoseHuman(person.root, person.look, person.motion);
    return (limbs[static_cast<std::size_t>(HumanLimb::RightForearm)] *
            RevolverGrip(person.look.height) * Pose{kMuzzle})
        .position;
}

} // namespace frontier
