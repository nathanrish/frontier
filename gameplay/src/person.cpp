#include "frontier/gameplay/person.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <utility>

namespace frontier {

namespace {

constexpr std::uint32_t kMagic = 0x504C5046U;
constexpr std::uint32_t kMaxJoints = 64;
constexpr std::uint32_t kMaxFrames = 4096;

struct PackedVertex {
    std::array<std::int16_t, 4> position; ///< In tenths of a millimetre; the last one is unused.
    std::uint32_t normal;
    std::uint32_t marks;
    std::uint32_t uv;
    SkinVertex skin;
};
static_assert(sizeof(PackedVertex) == 28);

/// Reads values one after the other, and remembers when the file ends too early.
class Reader {
public:
    explicit Reader(std::span<const std::byte> file) : file_(file) {}

    template <typename T>
    T Take() {
        T value{};
        if (file_.size() < sizeof(T)) {
            good_ = false;
        } else {
            std::memcpy(&value, file_.data(), sizeof(T));
            file_ = file_.subspan(sizeof(T));
        }
        return value;
    }
    void Skip(std::size_t bytes) {
        good_ = good_ && bytes <= file_.size();
        file_ = file_.subspan(std::min(bytes, file_.size()));
    }
    [[nodiscard]] bool Holds(std::size_t count, std::size_t size) const {
        return good_ && count <= file_.size() / size;
    }
    [[nodiscard]] bool Good() const { return good_; }
    [[nodiscard]] bool Done() const { return good_ && file_.empty(); }

private:
    std::span<const std::byte> file_;
    bool good_{true};
};

bool ReadModel(Reader& reader, std::size_t joints, Cast::Model& model) {
    const auto vertices = reader.Take<std::uint32_t>();
    const auto indices = reader.Take<std::uint32_t>();
    if (!reader.Holds(vertices, sizeof(PackedVertex)) || indices % 3 != 0) {
        return false;
    }
    model.mesh.vertices.reserve(vertices);
    model.skin.reserve(vertices);
    for (std::uint32_t i = 0; i < vertices; ++i) {
        const auto packed = reader.Take<PackedVertex>();
        if (std::ranges::any_of(packed.skin.joints, [&](std::uint8_t j) { return j >= joints; })) {
            return false;
        }
        const Vec3 position{packed.position[0], packed.position[1], packed.position[2]};
        model.mesh.vertices.push_back({position * 1e-4F, packed.normal, packed.marks, packed.uv});
        model.skin.push_back(packed.skin);
    }
    if (!reader.Holds(indices, sizeof(std::uint16_t))) {
        return false;
    }
    model.mesh.indices.reserve(indices);
    for (std::uint32_t i = 0; i < indices; ++i) {
        const auto index = reader.Take<std::uint16_t>();
        if (index >= vertices) {
            return false;
        }
        model.mesh.indices.push_back(index);
    }
    reader.Skip((indices % 2) * sizeof(std::uint16_t));
    SetSurface(model.mesh, SurfaceKind::Person);
    return reader.Good();
}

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
    const auto magic = reader.Take<std::uint32_t>();
    const auto joints = reader.Take<std::uint32_t>();
    const auto members = reader.Take<std::uint32_t>();
    if (magic != kMagic || joints == 0 || joints > kMaxJoints || members != kBodies) {
        return bad();
    }
    std::vector<std::int32_t> parents(joints);
    for (std::size_t i = 0; i < joints; ++i) {
        parents[i] = reader.Take<std::int32_t>();
        // The hips come first, and everything hangs on something before it.
        if (i == 0 ? parents[i] != Skeleton::kNoParent
                   : parents[i] < 0 || std::cmp_greater_equal(parents[i], i)) {
            return bad();
        }
    }
    Cast cast;
    for (Member& member : cast.members_) {
        std::vector<Vec3> places(joints);
        for (std::size_t i = 0; i < joints; ++i) {
            places[i] = reader.Take<Vec3>();
            const Vec3 from = i == 0 ? Vec3{0.0F} : places[static_cast<std::size_t>(parents[i])];
            member.skeleton.Add(parents[i], {places[i] - from});
        }
        for (Model& model : member.levels) {
            if (!ReadModel(reader, joints, model)) {
                return bad();
            }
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

void Cast::Animate(Body body, const HumanMotion& motion, std::vector<JointMatrix>& matrices) const {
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
    skeleton.Pose(pose, matrices);
}

} // namespace frontier
