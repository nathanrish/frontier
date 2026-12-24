#include "frontier/gameplay/figure.h"
#include "frontier/graphics/null_device.h"
#include "frontier/graphics/renderer.h"
#include "frontier/graphics/skeleton.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace frontier {
namespace {

constexpr float kQuarterTurn = 1.5707963F;

Vec3 Move(const JointMatrix& matrix, const Vec3& point) {
    const Vec4 p(point, 1.0F);
    return {glm::dot(matrix[0], p), glm::dot(matrix[1], p), glm::dot(matrix[2], p)};
}

void ExpectNear(const Vec3& actual, const Vec3& expected, float tolerance = 1e-4F) {
    EXPECT_LT(glm::distance(actual, expected), tolerance)
        << actual.x << ", " << actual.y << ", " << actual.z;
}

/// An upper arm one metre up, and a forearm one metre out along x.
Skeleton Arm() {
    Skeleton arm;
    const int upper = arm.Add(Skeleton::kNoParent, {{0.0F, 1.0F, 0.0F}});
    arm.Add(upper, {{1.0F, 0.0F, 0.0F}});
    return arm;
}

/// A clip of one joint that moves along x, one key per value.
Clip Slide(std::initializer_list<float> xs, bool loops) {
    Clip clip{.joints = 1, .framesPerSecond = 10.0F, .loops = loops};
    for (const float x : xs) {
        clip.keys.push_back({{x, 0.0F, 0.0F}});
    }
    return clip;
}

float SampleX(const Clip& clip, float seconds) {
    std::array<JointPose, 1> pose;
    clip.Sample(seconds, pose);
    return pose[0].position.x;
}

TEST(Skeleton, RestPoseMovesNothing) {
    const Skeleton arm = Arm();
    std::vector<JointMatrix> matrices;
    arm.Pose(arm.Rest(), matrices);
    ASSERT_EQ(matrices.size(), 2U);
    ExpectNear(arm.RestPosition(1), {1.0F, 1.0F, 0.0F});
    for (const JointMatrix& matrix : matrices) {
        ExpectNear(Move(matrix, {1.5F, 0.3F, -2.0F}), {1.5F, 0.3F, -2.0F});
    }
}

TEST(Skeleton, ChildrenFollowTheirParent) {
    const Skeleton arm = Arm();
    std::vector<JointPose> pose(arm.Rest().begin(), arm.Rest().end());
    const Quat turn = glm::angleAxis(kQuarterTurn, Vec3{0.0F, 0.0F, 1.0F});
    pose[0].rotation = turn;
    pose[1].rotation = turn;
    std::vector<JointMatrix> matrices;
    arm.Pose(pose, matrices);
    // The elbow swings up, and what was beyond it points back.
    ExpectNear(Move(matrices[0], {1.0F, 1.0F, 0.0F}), {0.0F, 2.0F, 0.0F});
    ExpectNear(Move(matrices[1], {2.0F, 1.0F, 0.0F}), {-1.0F, 2.0F, 0.0F});
}

TEST(Clip, LoopsOrHoldsItsEnds) {
    const Clip loop = Slide({0.0F, 1.0F, 2.0F, 1.0F}, true);
    EXPECT_FLOAT_EQ(loop.Duration(), 0.4F);
    EXPECT_NEAR(SampleX(loop, 0.05F), 0.5F, 1e-4F);
    EXPECT_NEAR(SampleX(loop, 0.35F), 0.5F, 1e-4F); // From the last key back to the first.
    EXPECT_NEAR(SampleX(loop, 0.45F), 0.5F, 1e-4F);
    EXPECT_NEAR(SampleX(loop, -0.05F), 0.5F, 1e-4F);

    const Clip once = Slide({3.0F, 4.0F, 6.0F}, false);
    EXPECT_FLOAT_EQ(once.Duration(), 0.2F);
    EXPECT_NEAR(SampleX(once, -1.0F), 3.0F, 1e-4F);
    EXPECT_NEAR(SampleX(once, 0.15F), 5.0F, 1e-4F);
    EXPECT_NEAR(SampleX(once, 9.0F), 6.0F, 1e-4F);
}

TEST(Clip, BlendsByWeight) {
    const Clip low = Slide({0.0F}, true);
    const Clip middle = Slide({3.0F}, true);
    const Clip high = Slide({12.0F}, true);
    std::array<JointPose, 1> pose{JointPose{{-7.0F, 0.0F, 0.0F}}};
    BlendClips(std::array{ClipLayer{&low, 0.0F, 0.0F}, ClipLayer{}}, pose);
    EXPECT_FLOAT_EQ(pose[0].position.x, -7.0F);
    BlendClips(std::array{ClipLayer{&low, 0.0F, 1.0F}, ClipLayer{&middle, 0.0F, 2.0F},
                          ClipLayer{&high, 0.0F, 1.0F}},
               pose);
    EXPECT_NEAR(pose[0].position.x, 4.5F, 1e-4F);
}

/// Moves the figure's vertices the way shaders/skin.wgsl does.
std::vector<Vec3> Bend(const Figure& figure, const HumanMotion& motion) {
    std::vector<JointMatrix> matrices;
    figure.Animate(motion, matrices);
    std::vector<Vec3> bent;
    for (std::size_t i = 0; i < figure.Skin().size(); ++i) {
        const SkinVertex& skin = figure.Skin()[i];
        Vec3 position{0.0F};
        for (std::size_t j = 0; j < skin.joints.size(); ++j) {
            position += Move(matrices.at(skin.joints[j]), figure.Mesh().vertices[i].position) *
                        (static_cast<float>(skin.weights[j]) / 255.0F);
        }
        bent.push_back(position);
    }
    return bent;
}

float Lowest(const std::vector<Vec3>& points) {
    return std::ranges::min(points, {}, &Vec3::y).y;
}

TEST(Figure, SkinCoversTheMeshWithFullWeights) {
    const Figure figure;
    ASSERT_EQ(figure.Skin().size(), figure.Mesh().vertices.size());
    for (const SkinVertex& skin : figure.Skin()) {
        int total = 0;
        for (std::size_t i = 0; i < skin.joints.size(); ++i) {
            total += skin.weights[i];
            EXPECT_LT(skin.joints[i], figure.Bones().Size());
        }
        EXPECT_EQ(total, 255);
    }
    const Bounds bounds = figure.Mesh().ComputeBounds();
    EXPECT_NEAR(bounds.min.y, 0.0F, 0.04F);
    EXPECT_NEAR(bounds.max.y, 1.8F, 0.05F);
}

TEST(Figure, KeepsItsFeetNearTheGroundAndMovesSmoothly) {
    const Figure figure;
    for (const float stride : {0.0F, 0.5F, 1.0F, 1.5F, 2.0F}) {
        std::vector<Vec3> previous = Bend(figure, {.stride = stride});
        for (int i = 1; i <= 80; ++i) { // One whole turn, so the loop's seam is included.
            const float phase = static_cast<float>(i) / 80.0F * 4.0F * kQuarterTurn;
            const std::vector<Vec3> bent = Bend(figure, {.phase = phase, .stride = stride});
            EXPECT_NEAR(Lowest(bent), 0.0F, 0.13F) << "stride " << stride << " phase " << phase;
            float jump = 0.0F;
            for (std::size_t j = 0; j < bent.size(); ++j) {
                jump = std::max(jump, glm::distance(bent[j], previous[j]));
            }
            EXPECT_LT(jump, 0.15F) << "stride " << stride << " phase " << phase;
            previous = bent;
        }
    }
}

TEST(Renderer, DrawsSkinnedBodiesWithTheirShadows) {
    rhi::NullDevice device;
    {
        Renderer renderer(device);
        ASSERT_TRUE(renderer.Initialize().has_value());
        ASSERT_TRUE(
            renderer.Configure({640, 480}, SettingsFor(QualityTier::Low), 1.0F).has_value());
        const Figure figure;
        EXPECT_FALSE(renderer.CreateSkinnedMesh("short", figure.Mesh(), {}).has_value());
        const auto mesh = renderer.CreateSkinnedMesh("figure", figure.Mesh(), figure.Skin());
        ASSERT_TRUE(mesh.has_value());

        RenderScene scene;
        SkinnedBatch batch{.mesh = *mesh, .instances = std::vector<Instance>(2)};
        figure.Animate({}, batch.joints);
        figure.Animate({.stride = 1.0F}, batch.joints);
        scene.bodies.push_back(batch);
        const auto stats = renderer.Render(scene);
        ASSERT_TRUE(stats.has_value());
        // Three cascades and the view, then sky, water and post.
        EXPECT_EQ(stats->drawCalls, 7U);
        EXPECT_EQ(stats->instances, 4U * 2U);

        scene.bodies[0].joints.pop_back();
        EXPECT_FALSE(renderer.Render(scene).has_value());
        scene.Clear();
        EXPECT_TRUE(scene.bodies.empty());
        EXPECT_TRUE(renderer.Render(scene).has_value());
    }
    EXPECT_EQ(device.LiveResources(), 0U);
}

} // namespace
} // namespace frontier
