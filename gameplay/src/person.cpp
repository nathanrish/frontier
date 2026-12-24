#include "frontier/gameplay/person.h"

#include "model_file.h"
#include "posture.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace frontier {

namespace {

constexpr std::uint32_t kMaxFrames = 4096;

bool ReadClip(Reader& reader, std::size_t joints, Clip& clip) {
    const auto frames = reader.Take<std::uint32_t>();
    const auto rate = reader.Take<float>();
    clip.loops = reader.Take<std::uint32_t>() != 0;
    if (frames == 0 || frames > kMaxFrames || !(rate > 0.0F && rate < 1000.0F) ||
        !reader.Holds(frames, sizeof(Vec3) + (joints * 8))) {
        return false;
    }
    clip.joints = joints;
    clip.framesPerSecond = rate;
    clip.keys.resize(frames * joints);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        clip.keys[frame * joints].position = reader.Take<Vec3>();
    }
    for (JointPose& key : clip.keys) {
        const auto q = reader.Take<std::array<std::int16_t, 4>>();
        const Quat turn(static_cast<float>(q[3]), static_cast<float>(q[0]),
                        static_cast<float>(q[1]), static_cast<float>(q[2]));
        if (glm::length(turn) < 1.0F) {
            return false;
        }
        key.rotation = glm::normalize(turn);
    }
    return reader.Good();
}

} // namespace

Result<Cast> Cast::Parse(std::span<const std::byte> file) {
    const auto bad = [] {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
                                     .subsystem = "game",
                                     .message = "people file is damaged",
                                     .recoverability = Recoverability::Recoverable,
                                     .resource = {},
                                     .context = {}});
    };
    Reader reader(file);
    std::vector<int> parents;
    if (!ReadBones(reader, kBodies - 1, parents) || parents.size() != Posture::kJoints) {
        return bad();
    }
    const std::size_t joints = parents.size();
    Cast cast;
    for (Member& member : std::span(cast.members_).subspan(1)) {
        ReadRest(reader, parents, member.skeleton);
        for (Model& model : member.levels) {
            if (!ReadModel(reader, joints, model)) {
                return bad();
            }
            SetSurface(model.mesh, SurfaceKind::Person);
        }
    }
    if (reader.Take<std::uint32_t>() != kMovements) {
        return bad();
    }
    for (Clip& clip : cast.clips_) {
        if (!ReadClip(reader, joints, clip)) {
            return bad();
        }
    }
    if (!reader.Done()) {
        return bad();
    }
    return cast;
}

Pose Cast::Animate(Body body, const HumanMotion& motion, std::vector<JointMatrix>& matrices) const {
    constexpr float kTau = 2.0F * std::numbers::pi_v<float>;
    const Skeleton& skeleton = Bones(body);
    const float air = std::clamp(motion.airborne, 0.0F, 1.0F);
    const float water = std::clamp(motion.swimming, 0.0F, 1.0F);
    const float ground = motion.riding ? 0.0F : (1.0F - air) * (1.0F - water);
    const float moving = std::clamp(motion.stride, 0.0F, 1.0F);
    const float run = std::clamp(motion.stride - 1.0F, 0.0F, 1.0F);
    const float talk = std::clamp(motion.talking, 0.0F, 1.0F);
    const float still = ground * (1.0F - moving);
    const bool restless = static_cast<std::size_t>(body) % 2 == 1;
    // Walking and running share the step, so they stay in time with each other and the ground.
    const auto stepped = [&](Movement movement) {
        return motion.phase / kTau * clips_[movement].Duration();
    };
    const std::array layers{
        ClipLayer{&clips_[restless ? Wait : Stand], motion.seconds, still * (1.0F - talk)},
        ClipLayer{&clips_[Talk], motion.seconds, still * talk},
        ClipLayer{&clips_[Walk], stepped(Walk), ground * moving * (1.0F - run)},
        ClipLayer{&clips_[Run], stepped(Run), ground * run},
        ClipLayer{&clips_[Jump], 0.0F, motion.riding ? 0.0F : air * (1.0F - water)},
        ClipLayer{&clips_[Swim], motion.seconds, motion.riding ? 0.0F : water},
        ClipLayer{&clips_[Ride], 0.0F, motion.riding ? 1.0F : 0.0F}};
    std::vector<JointPose> pose(skeleton.Size());
    BlendClips(layers, pose);
    // Clips only turn joints. The bones keep the lengths of this body.
    pose[0].position *= skeleton.Rest()[0].position.y;
    for (std::size_t i = 1; i < pose.size(); ++i) {
        pose[i].position = skeleton.Rest()[i].position;
    }
    Posture posture(skeleton, pose);
    posture.Act(motion);
    skeleton.Pose(pose, matrices);
    return posture.Grip();
}

Pose Cast::Animate(Body body, const HumanLimbs& limbs, std::vector<JointMatrix>& matrices) const {
    const Skeleton& skeleton = Bones(body);
    std::vector<JointPose> pose(skeleton.Rest().begin(), skeleton.Rest().end());
    Posture posture(skeleton, pose);
    posture.Follow(limbs);
    skeleton.Pose(pose, matrices);
    return posture.Grip();
}

} // namespace frontier
