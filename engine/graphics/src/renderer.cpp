#include "frontier/graphics/renderer.h"

#include "frontier_shaders.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace frontier {

namespace {

/// Mirrors `Frame` in shaders/common.wgsl.
struct FrameUniforms {
    Mat4 viewProjection;
    Mat4 inverseViewProjection;
    std::array<Mat4, 3> shadowMatrices;
    Vec4 cameraTime;
    Vec4 sunDirection;
    Vec4 sunColor;
    Vec4 skyZenith;
    Vec4 skyHorizon;
    Vec4 ambientGround;
    Vec4 cascadeEnds;
    Vec4 wind;
    Vec4 discColor;
    std::array<Vec4, kMaxPointLights * 2> lights{};
};
static_assert(sizeof(FrameUniforms) == (5 * 64) + (25 * 16));

/// Mirrors `Post` in shaders/post.wgsl.
struct PostUniforms {
    Vec4 texel;
};

template <typename T>
std::span<const std::byte> Bytes(const T& value) {
    return std::as_bytes(std::span(&value, 1));
}

constexpr std::array kVertexAttributes{
    rhi::VertexAttribute{rhi::VertexFormat::Float32x3, offsetof(Vertex, position), 0},
    rhi::VertexAttribute{rhi::VertexFormat::Snorm8x4, offsetof(Vertex, normal), 1},
    rhi::VertexAttribute{rhi::VertexFormat::Unorm8x4, offsetof(Vertex, color), 2}};
constexpr std::array kInstanceAttributes{
    rhi::VertexAttribute{rhi::VertexFormat::Float32x3, offsetof(Instance, position), 3},
    rhi::VertexAttribute{rhi::VertexFormat::Float32x3, offsetof(Instance, scale), 4},
    rhi::VertexAttribute{rhi::VertexFormat::Float32x4, offsetof(Instance, rotation), 5},
    rhi::VertexAttribute{rhi::VertexFormat::Unorm8x4, offsetof(Instance, tint), 6}};

bool IsTerrain(Material material) {
    return material == Material::Terrain || material == Material::FarTerrain;
}

} // namespace

Renderer::~Renderer() {
    for (const MeshHandle handle : std::vector(liveMeshes_)) {
        Destroy(handle);
    }
    for (const InstancesHandle handle : std::vector(liveInstances_)) {
        Destroy(handle);
    }
    for (const IndexList& list : terrainIndices_) {
        device_.Destroy(list.buffer);
    }
    ReleaseTargets();
    device_.Destroy(shadowSet_);
    device_.Destroy(shadowAtlas_);
    for (const rhi::PipelineHandle pipeline :
         {terrain_, farTerrain_, object_, foliage_, sky_, water_, post_, shadowTerrain_,
          shadowObject_, shadowFoliage_}) {
        device_.Destroy(pipeline);
    }
}

Result<void> Renderer::SetTerrainIndices(std::span<const std::vector<std::uint32_t>> lists) {
    for (const std::vector<std::uint32_t>& indices : lists) {
        const auto buffer = device_.CreateBuffer({.label = "terrain-indices",
                                                  .usage = rhi::BufferUsage::Index,
                                                  .data = std::as_bytes(std::span(indices))});
        if (!buffer) {
            return std::unexpected(buffer.error());
        }
        terrainIndices_.push_back({*buffer, static_cast<std::uint32_t>(indices.size())});
    }
    return {};
}

Result<void> Renderer::Initialize() {
    return CreatePipelines();
}

Result<void> Renderer::CreatePipelines() {
    const std::array instanced{rhi::VertexStream{sizeof(Vertex), false, kVertexAttributes},
                               rhi::VertexStream{sizeof(Instance), true, kInstanceAttributes}};
    const std::span<const rhi::VertexStream> single(instanced.data(), 1);
    static constexpr std::array kShadowSlot{rhi::TextureSlot::ShadowMap};
    static constexpr std::array kColorSlot{rhi::TextureSlot::Color};

    rhi::PipelineDesc terrain{.label = "terrain",
                              .wgsl = shaders::kTerrain,
                              .streams = single,
                              .textures = kShadowSlot,
                              .uniformSize = sizeof(FrameUniforms)};
    rhi::PipelineDesc farTerrain = terrain;
    farTerrain.label = "far-terrain";
    farTerrain.vertexEntry = "vs_far";
    farTerrain.fragmentEntry = "fs_far";

    rhi::PipelineDesc object = terrain;
    object.label = "object";
    object.wgsl = shaders::kMesh;
    object.streams = instanced;
    rhi::PipelineDesc foliage = object;
    foliage.label = "foliage";
    foliage.cullBack = false;

    rhi::PipelineDesc water = terrain;
    water.label = "water";
    water.wgsl = shaders::kWater;
    water.streams = {};
    water.depth = rhi::DepthMode::TestOnly;
    water.cullBack = false;
    water.alphaBlend = true;
    rhi::PipelineDesc sky = water;
    sky.label = "sky";
    sky.wgsl = shaders::kSky;
    sky.textures = {};
    sky.alphaBlend = false;

    const rhi::PipelineDesc post{.label = "post",
                                 .wgsl = shaders::kPost,
                                 .textures = kColorSlot,
                                 .uniformSize = sizeof(PostUniforms),
                                 .color = rhi::ColorTarget::Surface,
                                 .depth = rhi::DepthMode::None,
                                 .cullBack = false};

    rhi::PipelineDesc shadowObject{.label = "shadow-object",
                                   .wgsl = shaders::kShadow,
                                   .vertexEntry = "vs_shadow",
                                   .streams = instanced,
                                   .uniformSize = sizeof(FrameUniforms),
                                   .color = rhi::ColorTarget::None,
                                   .shadowBias = true};
    rhi::PipelineDesc shadowFoliage = shadowObject;
    shadowFoliage.label = "shadow-foliage";
    shadowFoliage.cullBack = false;
    rhi::PipelineDesc shadowTerrain = shadowObject;
    shadowTerrain.label = "shadow-terrain";
    shadowTerrain.vertexEntry = "vs_shadow_terrain";
    shadowTerrain.streams = single;

    struct Request {
        rhi::PipelineHandle* target;
        const rhi::PipelineDesc* desc;
    };
    for (const Request& request :
         {Request{&terrain_, &terrain}, Request{&farTerrain_, &farTerrain},
          Request{&object_, &object}, Request{&foliage_, &foliage}, Request{&water_, &water},
          Request{&sky_, &sky}, Request{&post_, &post}, Request{&shadowObject_, &shadowObject},
          Request{&shadowFoliage_, &shadowFoliage}, Request{&shadowTerrain_, &shadowTerrain}}) {
        const auto pipeline = device_.CreatePipeline(*request.desc);
        if (!pipeline) {
            return std::unexpected(pipeline.error());
        }
        *request.target = *pipeline;
    }
    return {};
}

void Renderer::ReleaseTargets() {
    device_.Destroy(sceneSet_);
    device_.Destroy(sceneColor_);
    device_.Destroy(sceneDepth_);
}

Result<void> Renderer::RebuildTargets() {
    ReleaseTargets();
    const auto color = device_.CreateTexture({.label = "scene-color",
                                              .format = rhi::TextureFormat::Rgba16Float,
                                              .extent = sceneExtent_});
    if (!color) {
        return std::unexpected(color.error());
    }
    sceneColor_ = *color;
    const auto depth = device_.CreateTexture({.label = "scene-depth",
                                              .format = rhi::TextureFormat::Depth32Float,
                                              .extent = sceneExtent_});
    if (!depth) {
        return std::unexpected(depth.error());
    }
    sceneDepth_ = *depth;
    const std::array binding{rhi::TextureBinding{sceneColor_, rhi::TextureSlot::Color}};
    const auto set = device_.CreateTextureSet(binding);
    if (!set) {
        return std::unexpected(set.error());
    }
    sceneSet_ = *set;
    return {};
}

Result<void> Renderer::Configure(SurfaceExtent surface, const QualitySettings& quality,
                                 float renderScale) {
    if (surface != surface_) {
        if (auto configured = device_.ConfigureSurface(surface); !configured) {
            return configured;
        }
        surface_ = surface;
    }
    quality_ = quality;

    const float scale = std::clamp(renderScale * quality.maxRenderScale, 0.25F, 1.0F);
    const auto scaled = [scale](std::uint32_t size) {
        return std::max(1U,
                        static_cast<std::uint32_t>(std::lround(static_cast<float>(size) * scale)));
    };
    const SurfaceExtent extent{scaled(surface.width), scaled(surface.height)};
    if (extent != sceneExtent_) {
        sceneExtent_ = extent;
        if (auto rebuilt = RebuildTargets(); !rebuilt) {
            sceneExtent_ = {};
            return rebuilt;
        }
    }

    const std::uint32_t atlas =
        std::min(quality.shadowMapSize,
                 device_.Info().maxTextureDimension2D / static_cast<std::uint32_t>(kCascades));
    if (atlas != atlasSize_) {
        device_.Destroy(shadowSet_);
        device_.Destroy(shadowAtlas_);
        const auto texture = device_.CreateTexture(
            {.label = "shadow-atlas",
             .format = rhi::TextureFormat::Depth32Float,
             .extent = {atlas * static_cast<std::uint32_t>(kCascades), atlas}});
        if (!texture) {
            return std::unexpected(texture.error());
        }
        shadowAtlas_ = *texture;
        const std::array binding{rhi::TextureBinding{shadowAtlas_, rhi::TextureSlot::ShadowMap}};
        const auto set = device_.CreateTextureSet(binding);
        if (!set) {
            return std::unexpected(set.error());
        }
        shadowSet_ = *set;
        atlasSize_ = atlas;
    }
    cascadeEnds_ = {quality.shadowDistance * 0.11F, quality.shadowDistance * 0.36F,
                    quality.shadowDistance};
    return {};
}

Result<MeshHandle> Renderer::CreateMesh(std::string_view label, const MeshData& mesh) {
    Mesh created;
    const auto vertices = device_.CreateBuffer({.label = label,
                                                .usage = rhi::BufferUsage::Vertex,
                                                .data = std::as_bytes(std::span(mesh.vertices))});
    if (!vertices) {
        return std::unexpected(vertices.error());
    }
    created.vertices = *vertices;
    if (!mesh.indices.empty()) {
        const auto indices = device_.CreateBuffer({.label = label,
                                                   .usage = rhi::BufferUsage::Index,
                                                   .data = std::as_bytes(std::span(mesh.indices))});
        if (!indices) {
            device_.Destroy(created.vertices);
            return std::unexpected(indices.error());
        }
        created.indices = *indices;
        created.indexCount = static_cast<std::uint32_t>(mesh.indices.size());
    }
    const MeshHandle handle = meshes_.Insert(created);
    liveMeshes_.push_back(handle);
    return handle;
}

Result<InstancesHandle> Renderer::CreateInstances(std::span<const Instance> instances) {
    const auto buffer = device_.CreateBuffer({.label = "instances",
                                              .usage = rhi::BufferUsage::Vertex,
                                              .data = std::as_bytes(instances)});
    if (!buffer) {
        return std::unexpected(buffer.error());
    }
    const InstancesHandle handle = instances_.Insert(*buffer);
    liveInstances_.push_back(handle);
    return handle;
}

void Renderer::Destroy(MeshHandle handle) {
    if (const Mesh* mesh = meshes_.Get(handle)) {
        device_.Destroy(mesh->vertices);
        device_.Destroy(mesh->indices);
        meshes_.Remove(handle);
        std::erase(liveMeshes_, handle);
    }
}

void Renderer::Destroy(InstancesHandle handle) {
    if (const rhi::BufferHandle* buffer = instances_.Get(handle)) {
        device_.Destroy(*buffer);
        instances_.Remove(handle);
        std::erase(liveInstances_, handle);
    }
}

std::array<Mat4, Renderer::kCascades> Renderer::CascadeMatrices(const RenderScene& scene) const {
    const Vec3 toSun = scene.environment.toSun;
    const Vec3 up = std::abs(toSun.y) > 0.99F ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
    const Mat4 orientation = glm::lookAt(Vec3{0.0F}, -toSun, up);
    std::array<Mat4, kCascades> matrices{};
    for (std::size_t i = 0; i < kCascades; ++i) {
        // A sphere around the camera, pushed forwards, covers the slice at any view angle. Its
        // size never changes and it moves in whole texels, so shadow edges do not shimmer.
        const float radius = cascadeEnds_[i];
        const Vec3 center = scene.camera.position;
        const float texel = 2.0F * radius / static_cast<float>(std::max(atlasSize_, 1U));
        Vec3 light = orientation * Vec4(center, 1.0F);
        light.x = std::floor(light.x / texel) * texel;
        light.y = std::floor(light.y / texel) * texel;
        // Casters well behind the volume, such as hills, still count.
        constexpr float kCasterReach = 400.0F;
        const Mat4 projection =
            glm::ortho(light.x - radius, light.x + radius, light.y - radius, light.y + radius,
                       -light.z - radius - kCasterReach, -light.z + radius);
        matrices[i] = projection * orientation;
    }
    return matrices;
}

Result<void> Renderer::DrawStatic(const StaticDraw& draw, rhi::PipelineHandle pipeline,
                                  rhi::TransientSlice uniforms, bool shadow) {
    const Mesh* mesh = meshes_.Get(draw.mesh);
    if (mesh == nullptr || draw.count == 0) {
        return {};
    }
    rhi::DrawDesc desc{.pipeline = pipeline,
                       .uniforms = uniforms,
                       .textures = shadow ? rhi::TextureSetHandle{} : shadowSet_,
                       .indices = mesh->indices,
                       .count = mesh->indexCount};
    desc.streams[0].buffer = mesh->vertices;
    if (IsTerrain(draw.material)) {
        if (mesh->indexCount == 0) {
            if (draw.lod >= terrainIndices_.size()) {
                return {};
            }
            desc.indices = terrainIndices_[draw.lod].buffer;
            desc.count = terrainIndices_[draw.lod].count;
        }
    } else {
        const rhi::BufferHandle* instances = instances_.Get(draw.instances);
        if (instances == nullptr) {
            return {};
        }
        desc.streams[1].buffer = *instances;
        desc.instances = draw.count;
    }
    ++stats_.drawCalls;
    stats_.triangles += desc.count / 3 * desc.instances;
    stats_.instances += desc.instances;
    return device_.Draw(desc);
}

Result<void> Renderer::DrawBatches(rhi::PipelineHandle pipeline, rhi::TransientSlice uniforms,
                                   bool shadow) {
    for (const PreparedBatch& batch : batches_) {
        const Mesh* mesh = meshes_.Get(batch.mesh);
        if (mesh == nullptr || (shadow && !batch.castsShadow)) {
            continue;
        }
        rhi::DrawDesc desc{.pipeline = pipeline,
                           .uniforms = uniforms,
                           .textures = shadow ? rhi::TextureSetHandle{} : shadowSet_,
                           .indices = mesh->indices,
                           .count = mesh->indexCount,
                           .instances = batch.count};
        desc.streams[0].buffer = mesh->vertices;
        desc.streams[1].transient = batch.instances;
        ++stats_.drawCalls;
        stats_.triangles += desc.count / 3 * desc.instances;
        stats_.instances += desc.instances;
        if (auto drawn = device_.Draw(desc); !drawn) {
            return drawn;
        }
    }
    return {};
}

Result<void> Renderer::DrawShadows(const RenderScene& scene,
                                   const std::array<Cascade, kCascades>& cascades) {
    if (auto begun = device_.BeginPass(
            {.label = "shadows", .color = rhi::ColorTarget::None, .depth = shadowAtlas_});
        !begun) {
        return begun;
    }
    for (std::size_t i = 0; i < kCascades; ++i) {
        device_.SetViewport(static_cast<std::uint32_t>(i) * atlasSize_, 0, atlasSize_, atlasSize_);
        const Frustum volume(cascades[i].matrix);
        for (const StaticDraw& draw : scene.statics) {
            if (!draw.castsShadow || !volume.Intersects(draw.bounds)) {
                continue;
            }
            const rhi::PipelineHandle pipeline = IsTerrain(draw.material) ? shadowTerrain_
                                                 : draw.material == Material::Foliage
                                                     ? shadowFoliage_
                                                     : shadowObject_;
            if (auto drawn = DrawStatic(draw, pipeline, cascades[i].uniforms, true); !drawn) {
                return drawn;
            }
        }
        if (auto drawn = DrawBatches(shadowObject_, cascades[i].uniforms, true); !drawn) {
            return drawn;
        }
    }
    device_.EndPass();
    return {};
}

Result<void> Renderer::DrawScene(const RenderScene& scene, const Mat4& viewProjection,
                                 rhi::TransientSlice uniforms) {
    if (auto begun = device_.BeginPass({.label = "scene",
                                        .color = rhi::ColorTarget::Hdr,
                                        .colorTexture = sceneColor_,
                                        .depth = sceneDepth_});
        !begun) {
        return begun;
    }
    const Frustum view(viewProjection);
    if (auto drawn = DrawBatches(object_, uniforms, false); !drawn) {
        return drawn;
    }
    for (const Material material :
         {Material::Object, Material::Foliage, Material::Terrain, Material::FarTerrain}) {
        const rhi::PipelineHandle pipeline = material == Material::Object    ? object_
                                             : material == Material::Foliage ? foliage_
                                             : material == Material::Terrain ? terrain_
                                                                             : farTerrain_;
        for (const StaticDraw& draw : scene.statics) {
            if (draw.material != material) {
                continue;
            }
            if (!view.Intersects(draw.bounds)) {
                ++stats_.culled;
                continue;
            }
            if (auto drawn = DrawStatic(draw, pipeline, uniforms, false); !drawn) {
                return drawn;
            }
        }
    }
    if (auto drawn = device_.Draw({.pipeline = sky_, .uniforms = uniforms, .count = 3}); !drawn) {
        return drawn;
    }
    if (auto drawn = device_.Draw(
            {.pipeline = water_, .uniforms = uniforms, .textures = shadowSet_, .count = 6});
        !drawn) {
        return drawn;
    }
    stats_.drawCalls += 2;
    device_.EndPass();
    return {};
}

Result<RenderStats> Renderer::Render(const RenderScene& scene) {
    stats_ = {};
    if (auto begun = device_.BeginFrame(); !begun) {
        return std::unexpected(begun.error());
    }
    // Every early return below must still close the frame.
    struct FrameGuard {
        rhi::IDevice& device;
        ~FrameGuard() { device.EndFrame(); }
    } const guard{device_};

    const Environment& env = scene.environment;
    const float aspect =
        static_cast<float>(sceneExtent_.width) / static_cast<float>(sceneExtent_.height);
    const Mat4 viewProjection = scene.camera.Projection(aspect) * scene.camera.View();
    const std::array<Mat4, kCascades> matrices = CascadeMatrices(scene);

    FrameUniforms uniforms{.viewProjection = viewProjection,
                           .inverseViewProjection = glm::inverse(viewProjection),
                           .shadowMatrices = matrices,
                           .cameraTime = Vec4(scene.camera.position, env.timeSeconds),
                           .sunDirection = Vec4(env.toSun, env.cloudCover),
                           .sunColor = Vec4(env.sunColor, env.stars),
                           .skyZenith = Vec4(env.skyZenith, env.wetness),
                           .skyHorizon = Vec4(env.skyHorizon, env.fogDensity),
                           .ambientGround = Vec4(env.ambientGround, env.fogFalloff),
                           .cascadeEnds = {cascadeEnds_[0], cascadeEnds_[1], cascadeEnds_[2],
                                           1.0F / static_cast<float>(std::max(atlasSize_, 1U))},
                           .wind = {env.wind.x, env.wind.y, 0.0F, quality_.grassDistance},
                           .discColor = Vec4(env.discColor, scene.farTerrainRadius)};
    std::vector<PointLight> lights = scene.lights;
    std::ranges::sort(lights, {}, [&](const PointLight& light) {
        return glm::distance(light.position, scene.camera.position) - light.reach;
    });
    for (std::size_t i = 0; i < std::min(lights.size(), kMaxPointLights); ++i) {
        uniforms.lights[i * 2] = Vec4(lights[i].position, lights[i].reach);
        uniforms.lights[(i * 2) + 1] = Vec4(lights[i].color, 0.0F);
    }
    const auto main = device_.PushUniforms(Bytes(uniforms));
    if (!main) {
        return std::unexpected(main.error());
    }
    std::array<Cascade, kCascades> cascades{};
    for (std::size_t i = 0; i < kCascades; ++i) {
        uniforms.viewProjection = matrices[i];
        const auto slice = device_.PushUniforms(Bytes(uniforms));
        if (!slice) {
            return std::unexpected(slice.error());
        }
        cascades[i] = {matrices[i], *slice};
    }
    const PostUniforms postUniforms{{1.0F / static_cast<float>(sceneExtent_.width),
                                     1.0F / static_cast<float>(sceneExtent_.height), env.exposure,
                                     env.saturation}};
    const auto post = device_.PushUniforms(Bytes(postUniforms));
    if (!post) {
        return std::unexpected(post.error());
    }

    batches_.clear();
    for (const DynamicBatch& batch : scene.dynamics) {
        if (batch.instances.empty()) {
            continue;
        }
        const auto slice = device_.PushVertices(std::as_bytes(std::span(batch.instances)));
        if (!slice) {
            return std::unexpected(slice.error());
        }
        batches_.push_back({batch.mesh, *slice, static_cast<std::uint32_t>(batch.instances.size()),
                            batch.castsShadow});
    }

    if (auto drawn = DrawShadows(scene, cascades); !drawn) {
        return std::unexpected(drawn.error());
    }
    if (auto drawn = DrawScene(scene, viewProjection, *main); !drawn) {
        return std::unexpected(drawn.error());
    }
    if (auto begun = device_.BeginPass({.label = "post", .color = rhi::ColorTarget::Surface});
        !begun) {
        return std::unexpected(begun.error());
    }
    if (auto drawn =
            device_.Draw({.pipeline = post_, .uniforms = *post, .textures = sceneSet_, .count = 3});
        !drawn) {
        return std::unexpected(drawn.error());
    }
    ++stats_.drawCalls;
    device_.EndPass();
    return stats_;
}

} // namespace frontier
