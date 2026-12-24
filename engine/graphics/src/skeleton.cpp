#include "frontier/graphics/skeleton.h"

#include <cassert>
#include <cmath>

namespace frontier {

namespace {

JointPose Combine(const JointPose& parent, const JointPose& child) {
    return {parent.position + (parent.rotation * child.position), parent.rotation * child.rotation};
}

JointPose Mix(const JointPose& from, const JointPose& to, float amount) {
    return {glm::mix(from.position, to.position, amount),
            glm::slerp(from.rotation, to.rotation, amount)}; // Takes the short way round.
}

} // namespace

int Skeleton::Add(int parent, const JointPose& rest) {
    const int joint = static_cast<int>(parents_.size());
    assert(parent < joint);
    parents_.push_back(parent);
    rest_.push_back(rest);
    restInBody_.push_back(
        parent < 0 ? rest : Combine(restInBody_[static_cast<std::size_t>(parent)], rest));
    return joint;
}

Vec3 Skeleton::RestPosition(int joint) const {
    return restInBody_[static_cast<std::size_t>(joint)].position;
}

void Skeleton::Pose(std::span<const JointPose> pose, std::vector<JointMatrix>& matrices) const {
    assert(pose.size() == Size());
    std::vector<JointPose> inBody(Size());
    for (std::size_t i = 0; i < Size(); ++i) {
        const int parent = parents_[i];
        inBody[i] =
            parent < 0 ? pose[i] : Combine(inBody[static_cast<std::size_t>(parent)], pose[i]);
        // Undo the rest pose, then apply the current one.
        const Quat turn = inBody[i].rotation * glm::conjugate(restInBody_[i].rotation);
        const Vec3 shift = inBody[i].position - (turn * restInBody_[i].position);
        const glm::mat3 columns = glm::mat3_cast(turn);
        matrices.push_back({Vec4{columns[0].x, columns[1].x, columns[2].x, shift.x},
                            Vec4{columns[0].y, columns[1].y, columns[2].y, shift.y},
                            Vec4{columns[0].z, columns[1].z, columns[2].z, shift.z}});
    }
}

float Clip::Duration() const noexcept {
    const std::size_t frames = Frames();
    const std::size_t steps = loops || frames == 0 ? frames : frames - 1;
    return static_cast<float>(steps) / framesPerSecond;
}

void Clip::Sample(float seconds, std::span<JointPose> pose) const {
    const std::size_t frames = Frames();
    assert(pose.size() == joints);
    if (frames == 0) {
        return;
    }
    const auto count = static_cast<float>(frames);
    float frame = seconds * framesPerSecond;
    if (loops) {
        frame -= std::floor(frame / count) * count;
    } else {
        frame = std::clamp(frame, 0.0F, count - 1.0F);
    }
    // Rounding can put the frame exactly at the end.
    const std::size_t from = std::min(static_cast<std::size_t>(frame), frames - 1);
    const std::size_t to = loops ? (from + 1) % frames : std::min(from + 1, frames - 1);
    const float amount = std::clamp(frame - static_cast<float>(from), 0.0F, 1.0F);
    for (std::size_t i = 0; i < joints; ++i) {
        pose[i] = Mix(keys[(from * joints) + i], keys[(to * joints) + i], amount);
    }
}

void BlendClips(std::span<const ClipLayer> layers, std::span<JointPose> pose) {
    std::vector<JointPose> next(pose.size());
    float total = 0.0F;
    for (const ClipLayer& layer : layers) {
        if (layer.clip == nullptr || layer.weight <= 0.0F || layer.clip->Frames() == 0) {
            continue;
        }
        layer.clip->Sample(layer.seconds, next);
        total += layer.weight;
        for (std::size_t i = 0; i < pose.size(); ++i) {
            // The first layer replaces whatever was there.
            pose[i] = total == layer.weight ? next[i] : Mix(pose[i], next[i], layer.weight / total);
        }
    }
}

} // namespace frontier
