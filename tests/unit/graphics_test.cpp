#include "frontier/graphics/camera.h"
#include "frontier/graphics/mesh.h"
#include "frontier/graphics/null_device.h"
#include "frontier/graphics/renderer.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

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

/// Every triangle of a convex shape must wind so that its normal points away from the middle.
void ExpectOutward(const MeshData& mesh, const Vec3& center) {
    ASSERT_FALSE(mesh.indices.empty());
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const Vec3 a = mesh.vertices.at(mesh.indices[i]).position;
        const Vec3 b = mesh.vertices.at(mesh.indices[i + 1]).position;
        const Vec3 c = mesh.vertices.at(mesh.indices[i + 2]).position;
        EXPECT_GT(glm::dot(glm::cross(b - a, c - a), ((a + b + c) / 3.0F) - center), 0.0F)
            << "triangle " << i / 3;
    }
}

TEST(MeshBuilder, ShapesFaceOutwards) {
    MeshBuilder builder;
    builder.Box({1.0F, 2.0F, 3.0F}, {1.0F, 2.0F, 3.0F});
    ExpectOutward(builder.Take(), {1.0F, 2.0F, 3.0F});
    builder.Cylinder({0.0F, 0.0F, 0.0F}, 2.0F, 1.0F, 0.5F, 7);
    ExpectOutward(builder.Take(), {0.0F, 1.0F, 0.0F});
    builder.Blob({0.0F, 1.0F, 0.0F}, {1.0F, 2.0F, 1.0F}, 0.1F, 3);
    ExpectOutward(builder.Take(), {0.0F, 1.0F, 0.0F});
    builder.Limb({0.0F, 0.0F, 0.0F}, {1.0F, 2.0F, 0.5F}, 0.3F, 0.3F);
    ExpectOutward(builder.Take(), {0.5F, 1.0F, 0.25F});
}

TEST(Mesh, PacksNormalsAndColors) {
    EXPECT_EQ(PackNormal({1.0F, -1.0F, 0.0F}), 0x0000817FU);
    EXPECT_EQ(PackColor({1.0F, 0.0F, 0.5F}, 1.0F), 0xFF8000FFU);
}

TEST(Frustum, KeepsWhatIsInViewAndRejectsTheRest) {
    const Camera camera;
    const Frustum frustum(camera.Projection(1.0F) * camera.View());
    const auto box = [](const Vec3& center) { return Bounds{center - 1.0F, center + 1.0F}; };
    EXPECT_TRUE(frustum.Intersects(box({0.0F, 0.0F, -10.0F})));
    EXPECT_TRUE(frustum.Intersects(box({0.0F, 0.0F, 0.0F})));
    EXPECT_FALSE(frustum.Intersects(box({0.0F, 0.0F, 10.0F})));
    EXPECT_FALSE(frustum.Intersects(box({50.0F, 0.0F, -10.0F})));
    EXPECT_FALSE(frustum.Intersects(box({0.0F, 0.0F, -900.0F})));
}

TEST(AdaptiveQuality, StepsDownUnderLoadAndRecoversSlowly) {
    AdaptiveQuality quality(std::nullopt);
    const auto run = [&](int frames, double frameMs, double gpuMs) {
        for (int i = 0; i < frames; ++i) {
            quality.Update(frameMs, 1.0, gpuMs);
        }
    };
    run(3000, 16.6, 4.0);
    EXPECT_EQ(quality.Tier(), QualityTier::Ultra);
    EXPECT_FLOAT_EQ(quality.RenderScale(), 1.0F);
    run(3000, 40.0, 38.0);
    EXPECT_EQ(quality.Tier(), QualityTier::Low);
    EXPECT_FLOAT_EQ(quality.RenderScale(), 0.5F);
    run(100, 5000.0, 38.0); // Hitches are ignored.
    EXPECT_FLOAT_EQ(quality.RenderScale(), 0.5F);

    AdaptiveQuality fixed(QualityTier::High);
    for (int i = 0; i < 3000; ++i) {
        fixed.Update(40.0, 1.0, 38.0);
    }
    EXPECT_EQ(fixed.Tier(), QualityTier::High);
    EXPECT_FLOAT_EQ(fixed.RenderScale(), 0.5F);
}

TEST(Renderer, DrawsCullsAndReleasesEverything) {
    rhi::NullDevice device;
    {
        Renderer renderer(device);
        ASSERT_TRUE(renderer.Initialize().has_value());
        const QualitySettings quality = SettingsFor(QualityTier::Low);
        ASSERT_TRUE(renderer.Configure({640, 480}, quality, 1.0F).has_value());
        MeshBuilder builder;
        builder.Box({0.0F, 0.0F, 0.0F}, {1.0F, 1.0F, 1.0F});
        const auto mesh = renderer.CreateMesh("box", builder.Take());
        ASSERT_TRUE(mesh.has_value());
        const auto instances = renderer.CreateInstances(std::vector<Instance>(3));
        ASSERT_TRUE(instances.has_value());

        RenderScene scene;
        const auto place = [&](float z) {
            scene.statics.push_back({.mesh = *mesh,
                                     .instances = *instances,
                                     .count = 3,
                                     .bounds = {Vec3{-1.0F, -1.0F, z - 1.0F}, {1.0F, 1.0F, z}},
                                     .castsShadow = false});
        };
        place(-5.0F);
        place(50.0F);
        scene.dynamics.push_back({.mesh = *mesh, .instances = std::vector<Instance>(2)});
        const auto stats = renderer.Render(scene);
        ASSERT_TRUE(stats.has_value());
        EXPECT_EQ(stats->culled, 1U);
        // One visible static, the batch in three cascades and the view, then sky, water and post.
        EXPECT_EQ(stats->drawCalls, 8U);
        EXPECT_EQ(stats->instances, 3U + (4U * 2U));

        const std::size_t before = device.LiveResources();
        ASSERT_TRUE(renderer.Configure({800, 600}, quality, 0.7F).has_value());
        EXPECT_EQ(device.LiveResources(), before);
        EXPECT_FALSE(renderer.Configure({0, 600}, quality, 1.0F).has_value());

        // Draws of things that no longer exist are skipped.
        renderer.Destroy(*mesh);
        renderer.Destroy(*instances);
        EXPECT_TRUE(renderer.Render(scene).has_value());
    }
    EXPECT_EQ(device.LiveResources(), 0U);
    EXPECT_EQ(device.FramesPresented(), 2U);
}

TEST(Mesh, SmoothingRoundsLimbsAndKeepsBoxEdgesAndSurface) {
    MeshBuilder builder;
    builder.SetSurface(SurfaceKind::Wood);
    builder.Box({0.0F, 0.0F, 0.0F}, {1.0F, 1.0F, 1.0F});
    MeshData box = builder.Take();
    const std::vector<Vertex> before = box.vertices;
    SmoothNormals(box);
    for (std::size_t i = 0; i < before.size(); ++i) {
        EXPECT_EQ(box.vertices[i].normal, before[i].normal);
    }
    EXPECT_EQ(box.vertices.front().normal >> 24U, 8U);

    // Every corner of a finely divided ball now has one normal, whichever face it belongs to.
    builder.Blob({0.0F, 0.0F, 0.0F}, Vec3{1.0F}, 0.0F, 1, 2);
    MeshData ball = builder.Take();
    SmoothNormals(ball);
    const Vertex& first = ball.vertices.front();
    for (const Vertex& vertex : ball.vertices) {
        if (glm::distance(vertex.position, first.position) < 1e-5F) {
            EXPECT_EQ(vertex.normal, first.normal);
        }
    }
}

TEST(Renderer, LightEffectsFollowTheQualityTier) {
    rhi::NullDevice device;
    {
        Renderer renderer(device);
        ASSERT_TRUE(renderer.Initialize().has_value());
        const auto passes = [&](QualityTier tier, SurfaceExtent size) {
            EXPECT_TRUE(renderer.Configure(size, SettingsFor(tier), 1.0F).has_value());
            const auto stats = renderer.Render(RenderScene{});
            EXPECT_TRUE(stats.has_value());
            return stats ? stats->drawCalls : 0U;
        };
        EXPECT_EQ(passes(QualityTier::Low, {640, 480}), 3U); // Sky, water and post.
        const std::size_t live = device.LiveResources();
        // Three light passes, five steps down and four up.
        EXPECT_EQ(passes(QualityTier::High, {640, 480}), 3U + 12U);
        EXPECT_EQ(passes(QualityTier::Ultra, {3, 1}), 3U + 12U);
        EXPECT_EQ(device.LiveResources(), live);
    }
    EXPECT_EQ(device.LiveResources(), 0U);
}

TEST(NullDevice, RejectsStaleHandles) {
    rhi::NullDevice device;
    const auto texture = device.CreateTexture(
        {.label = "depth", .format = rhi::TextureFormat::Depth32Float, .extent = {4, 4}});
    ASSERT_TRUE(texture.has_value());
    ASSERT_TRUE(device.ConfigureSurface({4, 4}).has_value());
    device.Destroy(*texture);
    ASSERT_TRUE(device.BeginFrame().has_value());
    const auto pass = device.BeginPass({.color = rhi::ColorTarget::None, .depth = *texture});
    ASSERT_FALSE(pass.has_value());
    EXPECT_EQ(pass.error().code, ErrorCode::StaleHandle);
    device.EndFrame();
}

TEST(NullDevice, ChecksImageWrites) {
    rhi::NullDevice device;
    const auto images = device.CreateTexture({.label = "images",
                                              .format = rhi::TextureFormat::Rgba8Srgb,
                                              .extent = {4, 4},
                                              .layers = 2,
                                              .mips = 3});
    ASSERT_TRUE(images.has_value());
    const std::vector<std::byte> pixels(std::size_t{4} * 4 * 4);
    const std::span<const std::byte> all(pixels);
    EXPECT_TRUE(device.WriteTexture(*images, 1, 0, all).has_value());
    EXPECT_TRUE(device.WriteTexture(*images, 0, 2, all.first(4)).has_value());
    EXPECT_FALSE(device.WriteTexture(*images, 0, 1, all).has_value());
    EXPECT_FALSE(device.WriteTexture(*images, 2, 0, all).has_value());
    EXPECT_FALSE(device.WriteTexture(*images, 0, 3, all.first(4)).has_value());
    device.Destroy(*images);
    const auto stale = device.WriteTexture(*images, 0, 0, all);
    ASSERT_FALSE(stale.has_value());
    EXPECT_EQ(stale.error().code, ErrorCode::StaleHandle);
}

TEST(Renderer, UsesScansOnceEveryLayerHasArrived) {
    rhi::NullDevice device;
    {
        Renderer renderer(device);
        ASSERT_TRUE(renderer.Initialize().has_value());
        ASSERT_TRUE(
            renderer.Configure({640, 480}, SettingsFor(QualityTier::High), 1.0F).has_value());
        const std::size_t before = device.LiveResources();
        const std::vector<std::byte> color(MipChainBytes(kScanColorSize));
        const std::vector<std::byte> detail(MipChainBytes(kScanDetailSize));
        EXPECT_FALSE(renderer.SetScan(kScanLayers, color, detail).has_value());
        EXPECT_FALSE(renderer.SetScan(0, detail, detail).has_value());
        for (std::uint32_t layer = 0; layer < kScanLayers; ++layer) {
            EXPECT_FALSE(renderer.ScansReady());
            ASSERT_TRUE(renderer.SetScan(layer, color, detail).has_value());
        }
        EXPECT_TRUE(renderer.ScansReady());
        EXPECT_EQ(device.LiveResources(), before); // The stand-ins are gone.
        EXPECT_TRUE(renderer.Render(RenderScene{}).has_value());
    }
    EXPECT_EQ(device.LiveResources(), 0U);
}

TEST(Mesh, ReadsPackedModelsAndRejectsDamage) {
    // One triangle: two counts, three vertices of five words, three indices.
    std::vector<std::uint32_t> words(2 + (3 * 5) + 3);
    words[0] = 3;
    words[1] = 3;
    words[18] = 1;
    words[19] = 2;
    const auto parse = [&](std::size_t bytes) {
        return ParseModels(std::as_bytes(std::span(words)).first(bytes));
    };
    const std::size_t size = words.size() * 4;
    const auto models = parse(size);
    ASSERT_TRUE(models.has_value());
    ASSERT_EQ(models->size(), 1U);
    EXPECT_EQ(models->front().vertices.size(), 3U);
    EXPECT_EQ(models->front().indices, (std::vector<std::uint32_t>{0, 1, 2}));
    for (const std::size_t cut : {std::size_t{4}, std::size_t{8}, size - 4, size - 1}) {
        EXPECT_FALSE(parse(cut).has_value()) << cut;
    }
    words[19] = 3; // Past the last vertex.
    EXPECT_FALSE(parse(size).has_value());
    words[0] = 0xFFFFFFFFU;
    EXPECT_FALSE(parse(size).has_value());
}

TEST(MeshBuilder, CardsShowTheirPartOfTheImage) {
    MeshBuilder builder;
    builder.SetSurface(SurfaceKind::LeafCard);
    builder.Card({0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {1.0F, 1.0F, 0.0F}, {0.0F, 1.0F, 0.0F},
                 {0.0F, 0.0F}, {0.5F, 1.0F});
    const MeshData mesh = builder.Take();
    ASSERT_EQ(mesh.indices.size(), 6U);
    for (const Vertex& vertex : mesh.vertices) {
        EXPECT_EQ(vertex.uv,
                  PackUv({vertex.position.x * 0.5F, 1.0F - vertex.position.y})); // v points down.
        EXPECT_EQ(vertex.normal >> 24U, static_cast<std::uint32_t>(SurfaceKind::LeafCard) * 8U);
    }
}

} // namespace
} // namespace frontier
