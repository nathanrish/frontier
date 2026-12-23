#include "frontier/graphics/camera.h"
#include "frontier/graphics/mesh.h"
#include "frontier/graphics/null_device.h"
#include "frontier/graphics/renderer.h"

#include <gtest/gtest.h>

namespace frontier {
namespace {

TEST(Camera, DefaultLooksDownNegativeZ) {
    const Camera camera;
    EXPECT_NEAR(camera.Forward().z, -1.0F, 1e-6F);
    EXPECT_NEAR(camera.Right().x, 1.0F, 1e-6F);
}

TEST(Camera, ProjectionUsesZeroToOneDepth) {
    const Camera camera;
    const Mat4 projection = camera.Projection(16.0F / 9.0F);
    const Vec4 nearPoint = projection * Vec4(0.0F, 0.0F, -camera.nearPlane, 1.0F);
    const Vec4 farPoint = projection * Vec4(0.0F, 0.0F, -camera.farPlane, 1.0F);
    EXPECT_NEAR(nearPoint.z / nearPoint.w, 0.0F, 1e-5F);
    EXPECT_NEAR(farPoint.z / farPoint.w, 1.0F, 1e-4F);
}

TEST(Mesh, CubeTrianglesFaceOutwards) {
    const MeshData cube = MakeCube();
    ASSERT_EQ(cube.indices.size(), 36U);
    for (std::size_t i = 0; i < cube.indices.size(); i += 3) {
        const Vertex& a = cube.vertices.at(cube.indices[i]);
        const Vertex& b = cube.vertices.at(cube.indices[i + 1]);
        const Vertex& c = cube.vertices.at(cube.indices[i + 2]);
        const Vec3 face = glm::cross(b.position - a.position, c.position - a.position);
        EXPECT_GT(glm::dot(face, a.normal), 0.0F) << "triangle " << i / 3;
    }
}

TEST(Renderer, DrawsSceneAndReleasesEverything) {
    rhi::NullDevice device;
    {
        Renderer renderer(device);
        ASSERT_TRUE(renderer.Initialize().has_value());
        ASSERT_TRUE(renderer.Resize({640, 480}).has_value());
        RenderScene scene;
        scene.objects.resize(3);
        const auto stats = renderer.Render(scene);
        ASSERT_TRUE(stats.has_value());
        EXPECT_EQ(stats->drawCalls, 3U);
        EXPECT_EQ(stats->triangles, 36U);
        const std::size_t before = device.LiveResources();
        ASSERT_TRUE(renderer.Resize({800, 600}).has_value());
        EXPECT_EQ(device.LiveResources(), before);
        EXPECT_FALSE(renderer.Resize({0, 600}).has_value());
        EXPECT_TRUE(renderer.Render(scene).has_value());
    }
    EXPECT_EQ(device.LiveResources(), 0U);
    EXPECT_EQ(device.FramesPresented(), 2U);
}

TEST(NullDevice, RejectsStaleHandles) {
    rhi::NullDevice device;
    const auto texture = device.CreateTexture({.label = "depth", .extent = {4, 4}});
    ASSERT_TRUE(texture.has_value());
    ASSERT_TRUE(device.ConfigureSurface({4, 4}).has_value());
    device.Destroy(*texture);
    const auto frame = device.BeginFrame({.depth = *texture});
    ASSERT_FALSE(frame.has_value());
    EXPECT_EQ(frame.error().code, ErrorCode::StaleHandle);
}

} // namespace
} // namespace frontier
