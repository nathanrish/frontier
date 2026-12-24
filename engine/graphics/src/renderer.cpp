#include "frontier/graphics/renderer.h"

#include "frontier_shaders.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <string>
#include <tuple>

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
    Vec4 surfaces;
    std::array<Vec4, kMaxPointLights * 2> lights{};
};
static_assert(sizeof(FrameUniforms) == (5 * 64) + (26 * 16));

/// Mirrors `Post` in shaders/post.wgsl. Bloom passes use only the texel size.
struct PostUniforms {
    Vec4 texel;
    Vec4 glow{0.0F};
};

template <typename T>
std::span<const std::byte> Bytes(const T& value) {
    return std::as_bytes(std::span(&value, 1));
}

constexpr std::array kVertexAttributes{
    rhi::VertexAttribute{rhi::VertexFormat::Float32x3, offsetof(Vertex, position), 0},
    rhi::VertexAttribute{rhi::VertexFormat::Snorm8x4, offsetof(Vertex, normal), 1},
    rhi::VertexAttribute{rhi::VertexFormat::Unorm8x4, offsetof(Vertex, color), 2},
    rhi::VertexAttribute{rhi::VertexFormat::Unorm16x2, offsetof(Vertex, uv), 7}};
constexpr std::array kInstanceAttributes{
    rhi::VertexAttribute{rhi::VertexFormat::Float32x3, offsetof(Instance, position), 3},
    rhi::VertexAttribute{rhi::VertexFormat::Float32x3, offsetof(Instance, scale), 4},
    rhi::VertexAttribute{rhi::VertexFormat::Float32x4, offsetof(Instance, rotation), 5},
    rhi::VertexAttribute{rhi::VertexFormat::Unorm8x4, offsetof(Instance, tint), 6}};

/// An instance with the place of its joints in the frame's storage. See shaders/skin.wgsl.
struct SkinnedInstance {
    Instance instance;
    std::uint32_t firstRow{0};
};
static_assert(sizeof(SkinnedInstance) == 48);

constexpr std::array kSkinnedInstanceAttributes{
    kInstanceAttributes[0], kInstanceAttributes[1], kInstanceAttributes[2], kInstanceAttributes[3],
    rhi::VertexAttribute{rhi::VertexFormat::Uint32, offsetof(SkinnedInstance, firstRow), 10}};
constexpr std::array kSkinAttributes{
    rhi::VertexAttribute{rhi::VertexFormat::Uint8x4, offsetof(SkinVertex, joints), 8},
    rhi::VertexAttribute{rhi::VertexFormat::Unorm8x4, offsetof(SkinVertex, weights), 9}};

constexpr float kBloomShare = 0.07F;

SurfaceExtent Shrink(SurfaceExtent extent, std::uint32_t by) {
    return {std::max(1U, (extent.width + by - 1) / by),
            std::max(1U, (extent.height + by - 1) / by)};
}

PostUniforms TexelOf(SurfaceExtent extent) {
    return {.texel = {1.0F / static_cast<float>(extent.width),
                      1.0F / static_cast<float>(extent.height), 0.0F, 0.0F}};
}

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
    for (const rhi::TextureSetHandle set : {shadowSet_, surfaceSet_, cutoutSet_}) {
        device_.Destroy(set);
    }
    for (const rhi::TextureHandle texture : {shadowAtlas_, scanColor_, scanDetail_}) {
        device_.Destroy(texture);
    }
    for (const rhi::PipelineHandle pipeline :
         {terrain_, farTerrain_, object_, foliage_, sky_, water_, smoke_, post_, light_, lightBlur_,
          compose_, bloomDown_, bloomUp_, shadowTerrain_, shadowObject_, shadowFoliage_,
          shadowCutout_, skinned_, shadowSkinned_}) {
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
    if (auto created = CreatePipelines(); !created) {
        return created;
    }
    return CreateScanTextures(1, 1); // Stand-ins, which the shaders never read.
}

Result<void> Renderer::CreateScanTextures(std::uint32_t colorSize, std::uint32_t detailSize) {
    const auto create = [this](std::string_view label, rhi::TextureFormat format,
                               std::uint32_t size) {
        return device_.CreateTexture({.label = label,
                                      .format = format,
                                      .extent = {size, size},
                                      .layers = kScanLayers,
                                      .mips = static_cast<std::uint32_t>(std::bit_width(size))});
    };
    const auto color = create("scan-color", rhi::TextureFormat::Rgba8Srgb, colorSize);
    if (!color) {
        return std::unexpected(color.error());
    }
    const auto detail = create("scan-detail", rhi::TextureFormat::Rgba8Unorm, detailSize);
    if (!detail) {
        device_.Destroy(*color);
        return std::unexpected(detail.error());
    }
    // Sets refer to the textures, so they go first.
    device_.Destroy(surfaceSet_);
    device_.Destroy(cutoutSet_);
    surfaceSet_ = {};
    device_.Destroy(scanColor_);
    device_.Destroy(scanDetail_);
    scanColor_ = *color;
    scanDetail_ = *detail;
    const auto cutout = CreateSet({{scanColor_, rhi::TextureSlot::ImageArray}});
    if (!cutout) {
        return std::unexpected(cutout.error());
    }
    cutoutSet_ = *cutout;
    return RebuildSurfaceSet();
}

Result<void> Renderer::RebuildSurfaceSet() {
    device_.Destroy(surfaceSet_);
    surfaceSet_ = {};
    if (!shadowAtlas_ || !scanColor_) {
        return {};
    }
    const auto set = CreateSet({{shadowAtlas_, rhi::TextureSlot::ShadowMap},
                                {scanColor_, rhi::TextureSlot::ImageArray},
                                {scanDetail_, rhi::TextureSlot::ImageArray}});
    if (!set) {
        return std::unexpected(set.error());
    }
    surfaceSet_ = *set;
    return {};
}

Result<void> Renderer::SetScan(std::uint32_t layer, std::span<const std::byte> color,
                               std::span<const std::byte> detail) {
    if (layer >= kScanLayers || color.size() != MipChainBytes(kScanColorSize) ||
        detail.size() != MipChainBytes(kScanDetailSize)) {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
                                     .subsystem = "graphics",
                                     .message = "scan has the wrong size",
                                     .recoverability = Recoverability::Recoverable,
                                     .resource = {},
                                     .context = {}});
    }
    if (scansLoaded_ == 0) {
        if (auto created = CreateScanTextures(kScanColorSize, kScanDetailSize); !created) {
            return created;
        }
    }
    const auto write = [&](rhi::TextureHandle texture, std::uint32_t size,
                           std::span<const std::byte> chain) -> Result<void> {
        for (std::uint32_t mip = 0; size > 0; ++mip, size /= 2) {
            const std::size_t bytes = std::size_t{4} * size * size;
            if (auto written = device_.WriteTexture(texture, layer, mip, chain.first(bytes));
                !written) {
                return written;
            }
            chain = chain.subspan(bytes);
        }
        return {};
    };
    if (auto written = write(scanColor_, kScanColorSize, color); !written) {
        return written;
    }
    if (auto written = write(scanDetail_, kScanDetailSize, detail); !written) {
        return written;
    }
    scansLoaded_ |= 1U << layer;
    scansReady_ = scansLoaded_ == (1U << kScanLayers) - 1U;
    return {};
}

Result<void> Renderer::CreatePipelines() {
    const std::array instanced{rhi::VertexStream{sizeof(Vertex), false, kVertexAttributes},
                               rhi::VertexStream{sizeof(Instance), true, kInstanceAttributes}};
    const std::array skinnedStreams{
        instanced[0], rhi::VertexStream{sizeof(SkinnedInstance), true, kSkinnedInstanceAttributes},
        rhi::VertexStream{sizeof(SkinVertex), false, kSkinAttributes}};
    const std::span<const rhi::VertexStream> single(instanced.data(), 1);
    static constexpr std::array kShadowSlot{rhi::TextureSlot::ShadowMap};
    static constexpr std::array kSurfaceSlots{
        rhi::TextureSlot::ShadowMap, rhi::TextureSlot::ImageArray, rhi::TextureSlot::ImageArray};
    static constexpr std::array kImageSlot{rhi::TextureSlot::ImageArray};
    static constexpr std::array kColorSlot{rhi::TextureSlot::Color};
    static constexpr std::array kTwoColors{rhi::TextureSlot::Color, rhi::TextureSlot::Color};
    static constexpr std::array kShadowAndDepth{rhi::TextureSlot::ShadowMap,
                                                rhi::TextureSlot::Depth};
    static constexpr std::array kColorAndDepth{rhi::TextureSlot::Color, rhi::TextureSlot::Depth};
    static constexpr std::array kTwoColorsAndDepth{rhi::TextureSlot::Color, rhi::TextureSlot::Color,
                                                   rhi::TextureSlot::Depth};

    rhi::PipelineDesc terrain{.label = "terrain",
                              .wgsl = shaders::kTerrain,
                              .streams = single,
                              .textures = kSurfaceSlots,
                              .uniformSize = sizeof(FrameUniforms)};
    rhi::PipelineDesc farTerrain = terrain;
    farTerrain.label = "far-terrain";
    farTerrain.vertexEntry = "vs_far";
    farTerrain.fragmentEntry = "fs_far";

    rhi::PipelineDesc object = terrain;
    object.label = "object";
    object.wgsl = shaders::kMesh;
    object.streams = instanced;
    rhi::PipelineDesc skinned = object;
    skinned.label = "skinned";
    skinned.wgsl = shaders::kSkinned;
    skinned.vertexEntry = "vs_skinned";
    skinned.fragmentEntry = "fs_skinned";
    skinned.cullBack = false; // Hair, brims and hems are single sheets.
    skinned.streams = skinnedStreams;
    skinned.storage = true;
    rhi::PipelineDesc foliage = object;
    foliage.label = "foliage";
    foliage.fragmentEntry = "fs_foliage";
    foliage.cullBack = false;

    rhi::PipelineDesc water = terrain;
    water.label = "water";
    water.wgsl = shaders::kWater;
    water.streams = {};
    water.textures = kShadowSlot;
    water.depth = rhi::DepthMode::TestOnly;
    water.cullBack = false;
    water.alphaBlend = true;
    rhi::PipelineDesc smoke = water;
    smoke.label = "smoke";
    smoke.wgsl = shaders::kSmoke;
    smoke.streams = std::span(instanced).last(1);
    rhi::PipelineDesc sky = water;
    sky.label = "sky";
    sky.wgsl = shaders::kSky;
    sky.textures = {};
    sky.alphaBlend = false;

    const rhi::PipelineDesc post{.label = "post",
                                 .wgsl = shaders::kPost,
                                 .textures = kTwoColors,
                                 .uniformSize = sizeof(PostUniforms),
                                 .color = rhi::ColorTarget::Surface,
                                 .depth = rhi::DepthMode::None,
                                 .cullBack = false};

    const rhi::PipelineDesc light{.label = "light",
                                  .wgsl = shaders::kLight,
                                  .textures = kShadowAndDepth,
                                  .uniformSize = sizeof(FrameUniforms),
                                  .depth = rhi::DepthMode::None,
                                  .cullBack = false};
    rhi::PipelineDesc lightBlur = light;
    lightBlur.label = "light-blur";
    lightBlur.wgsl = shaders::kLightBlur;
    lightBlur.textures = kColorAndDepth;
    rhi::PipelineDesc compose = light;
    compose.label = "compose";
    compose.wgsl = shaders::kCompose;
    compose.textures = kTwoColorsAndDepth;
    rhi::PipelineDesc bloomDown = light;
    bloomDown.label = "bloom-down";
    bloomDown.wgsl = shaders::kBloom;
    bloomDown.fragmentEntry = "fs_down";
    bloomDown.textures = kColorSlot;
    bloomDown.uniformSize = sizeof(PostUniforms);
    rhi::PipelineDesc bloomUp = bloomDown;
    bloomUp.label = "bloom-up";
    bloomUp.fragmentEntry = "fs_up";
    bloomUp.textures = kTwoColors;

    rhi::PipelineDesc shadowObject{.label = "shadow-object",
                                   .wgsl = shaders::kShadow,
                                   .vertexEntry = "vs_shadow",
                                   .streams = instanced,
                                   .uniformSize = sizeof(FrameUniforms),
                                   .color = rhi::ColorTarget::None,
                                   .shadowBias = true};
    rhi::PipelineDesc shadowSkinned = shadowObject;
    shadowSkinned.label = "shadow-skinned";
    shadowSkinned.wgsl = shaders::kShadowSkinned;
    shadowSkinned.vertexEntry = "vs_skinned_shadow";
    shadowSkinned.streams = skinnedStreams;
    shadowSkinned.storage = true;
    rhi::PipelineDesc shadowFoliage = shadowObject;
    shadowFoliage.label = "shadow-foliage";
    shadowFoliage.cullBack = false;
    rhi::PipelineDesc shadowCutout = shadowFoliage;
    shadowCutout.label = "shadow-cutout";
    shadowCutout.wgsl = shaders::kShadowCutout;
    shadowCutout.vertexEntry = "vs_shadow_cutout";
    shadowCutout.fragmentEntry = "fs_shadow_cutout";
    shadowCutout.textures = kImageSlot;
    shadowCutout.cutout = true;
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
          Request{&object_, &object}, Request{&foliage_, &foliage}, Request{&skinned_, &skinned},
          Request{&water_, &water}, Request{&smoke_, &smoke}, Request{&sky_, &sky},
          Request{&post_, &post}, Request{&light_, &light}, Request{&lightBlur_, &lightBlur},
          Request{&compose_, &compose}, Request{&bloomDown_, &bloomDown},
          Request{&bloomUp_, &bloomUp}, Request{&shadowObject_, &shadowObject},
          Request{&shadowFoliage_, &shadowFoliage}, Request{&shadowCutout_, &shadowCutout},
          Request{&shadowTerrain_, &shadowTerrain}, Request{&shadowSkinned_, &shadowSkinned}}) {
        const auto pipeline = device_.CreatePipeline(*request.desc);
        if (!pipeline) {
            return std::unexpected(pipeline.error());
        }
        *request.target = *pipeline;
    }
    return {};
}

void Renderer::ReleaseTargets() {
    for (const rhi::TextureSetHandle set :
         {plainPostSet_, postSet_, lightSet_, lightBlurSet_, composeSet_}) {
        device_.Destroy(set);
    }
    for (const Target& target : {sceneColor_, lightRaw_, lightSmooth_, composed_}) {
        device_.Destroy(target.texture);
    }
    device_.Destroy(sceneDepth_);
    for (BloomLevel& level : bloom_) {
        device_.Destroy(level.source);
        device_.Destroy(level.merge);
        device_.Destroy(level.down.texture);
        device_.Destroy(level.up.texture);
        level = {};
    }
}

Result<Renderer::Target> Renderer::CreateTarget(std::string_view label, SurfaceExtent extent) {
    const auto texture = device_.CreateTexture(
        {.label = label, .format = rhi::TextureFormat::Rgba16Float, .extent = extent});
    if (!texture) {
        return std::unexpected(texture.error());
    }
    return Target{*texture, extent};
}

Result<rhi::TextureSetHandle>
Renderer::CreateSet(std::initializer_list<rhi::TextureBinding> bindings) {
    return device_.CreateTextureSet(std::span(bindings.begin(), bindings.size()));
}

Result<void> Renderer::RebuildLightSet() {
    device_.Destroy(lightSet_);
    lightSet_ = {};
    if (!sceneDepth_ || !shadowAtlas_) {
        return {};
    }
    const auto set = CreateSet(
        {{shadowAtlas_, rhi::TextureSlot::ShadowMap}, {sceneDepth_, rhi::TextureSlot::Depth}});
    if (!set) {
        return std::unexpected(set.error());
    }
    lightSet_ = *set;
    return {};
}

Result<void> Renderer::RebuildTargets() {
    ReleaseTargets();
    const auto depth = device_.CreateTexture({.label = "scene-depth",
                                              .format = rhi::TextureFormat::Depth32Float,
                                              .extent = sceneExtent_});
    if (!depth) {
        return std::unexpected(depth.error());
    }
    sceneDepth_ = *depth;

    struct TargetRequest {
        Target* target;
        std::string_view label;
        SurfaceExtent extent;
    };
    const SurfaceExtent half = Shrink(sceneExtent_, 2);
    std::vector<TargetRequest> targets{{&sceneColor_, "scene-color", sceneExtent_},
                                       {&lightRaw_, "light-raw", half},
                                       {&lightSmooth_, "light-smooth", half},
                                       {&composed_, "composed", sceneExtent_}};
    std::uint32_t divisor = 4;
    for (BloomLevel& level : bloom_) {
        targets.push_back({&level.down, "bloom-down", Shrink(sceneExtent_, divisor)});
        targets.push_back({&level.up, "bloom-up", Shrink(sceneExtent_, divisor)});
        divisor *= 2;
    }
    for (const TargetRequest& request : targets) {
        const auto target = CreateTarget(request.label, request.extent);
        if (!target) {
            return std::unexpected(target.error());
        }
        *request.target = *target;
    }

    constexpr auto kColor = rhi::TextureSlot::Color;
    constexpr auto kDepth = rhi::TextureSlot::Depth;
    const rhi::TextureHandle glow = bloom_[0].up.texture;
    struct SetRequest {
        rhi::TextureSetHandle* set;
        std::vector<rhi::TextureBinding> bindings;
    };
    std::vector<SetRequest> sets{
        {&plainPostSet_, {{sceneColor_.texture, kColor}, {glow, kColor}}},
        {&postSet_, {{composed_.texture, kColor}, {glow, kColor}}},
        {&lightBlurSet_, {{lightRaw_.texture, kColor}, {sceneDepth_, kDepth}}},
        {&composeSet_,
         {{sceneColor_.texture, kColor}, {lightSmooth_.texture, kColor}, {sceneDepth_, kDepth}}}};
    for (std::size_t i = 0; i < kBloomLevels; ++i) {
        const Target& above = i == 0 ? composed_ : bloom_[i - 1].down;
        sets.push_back({&bloom_[i].source, {{above.texture, kColor}}});
        if (i + 1 < kBloomLevels) {
            const BloomLevel& below = bloom_[i + 1];
            const Target& spread = i + 2 < kBloomLevels ? below.up : below.down;
            sets.push_back(
                {&bloom_[i].merge, {{spread.texture, kColor}, {bloom_[i].down.texture, kColor}}});
        }
    }
    for (const SetRequest& request : sets) {
        const auto set = device_.CreateTextureSet(request.bindings);
        if (!set) {
            return std::unexpected(set.error());
        }
        *request.set = *set;
    }
    return RebuildLightSet();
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
        device_.Destroy(lightSet_); // It refers to the atlas.
        lightSet_ = {};
        device_.Destroy(surfaceSet_);
        surfaceSet_ = {};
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
        if (auto rebuilt = RebuildLightSet(); !rebuilt) {
            return rebuilt;
        }
        if (auto rebuilt = RebuildSurfaceSet(); !rebuilt) {
            return rebuilt;
        }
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

Result<MeshHandle> Renderer::CreateSkinnedMesh(std::string_view label, const MeshData& mesh,
                                               std::span<const SkinVertex> skin) {
    if (skin.size() != mesh.vertices.size()) {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
                                     .subsystem = "renderer",
                                     .message = "skin does not match the mesh",
                                     .recoverability = Recoverability::Recoverable,
                                     .resource = std::string(label),
                                     .context = {}});
    }
    const auto buffer = device_.CreateBuffer(
        {.label = label, .usage = rhi::BufferUsage::Vertex, .data = std::as_bytes(skin)});
    if (!buffer) {
        return std::unexpected(buffer.error());
    }
    const auto handle = CreateMesh(label, mesh);
    if (!handle) {
        device_.Destroy(*buffer);
        return handle;
    }
    meshes_.Get(*handle)->skin = *buffer;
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
        device_.Destroy(mesh->skin);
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
                                  rhi::TransientSlice uniforms, rhi::TextureSetHandle textures) {
    const Mesh* mesh = meshes_.Get(draw.mesh);
    if (mesh == nullptr || draw.count == 0) {
        return {};
    }
    rhi::DrawDesc desc{.pipeline = pipeline,
                       .uniforms = uniforms,
                       .textures = textures,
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
        desc.streams[1].offset = draw.first * static_cast<std::uint32_t>(sizeof(Instance));
        desc.instances = draw.count;
    }
    ++stats_.drawCalls;
    stats_.triangles += desc.count / 3 * desc.instances;
    stats_.instances += desc.instances;
    return device_.Draw(desc);
}

Result<void> Renderer::DrawMoving(rhi::TransientSlice uniforms, bool shadow) {
    for (const PreparedBatch& batch : batches_) {
        if (auto drawn = DrawBatch(batch, shadow ? shadowObject_ : object_, uniforms, shadow);
            !drawn) {
            return drawn;
        }
    }
    for (const PreparedBatch& batch : bodies_) {
        if (auto drawn = DrawBatch(batch, shadow ? shadowSkinned_ : skinned_, uniforms, shadow);
            !drawn) {
            return drawn;
        }
    }
    return {};
}

Result<void> Renderer::DrawBatch(const PreparedBatch& batch, rhi::PipelineHandle pipeline,
                                 rhi::TransientSlice uniforms, bool shadow) {
    const Mesh* mesh = meshes_.Get(batch.mesh);
    if (mesh == nullptr || (shadow && !batch.castsShadow)) {
        return {};
    }
    rhi::DrawDesc desc{.pipeline = pipeline,
                       .uniforms = uniforms,
                       .textures = shadow ? rhi::TextureSetHandle{} : surfaceSet_,
                       .indices = mesh->indices,
                       .count = mesh->indexCount,
                       .instances = batch.count};
    desc.streams[0].buffer = mesh->vertices;
    desc.streams[1].transient = batch.instances;
    desc.streams[2].buffer = mesh->skin;
    ++stats_.drawCalls;
    stats_.triangles += desc.count / 3 * desc.instances;
    stats_.instances += desc.instances;
    return device_.Draw(desc);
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
            const bool simple = i > 0 && draw.distantShadowMesh;
            const bool cutout = draw.cutout && !simple;
            const rhi::PipelineHandle pipeline = IsTerrain(draw.material) ? shadowTerrain_
                                                 : cutout                 ? shadowCutout_
                                                 : draw.material == Material::Foliage
                                                     ? shadowFoliage_
                                                     : shadowObject_;
            StaticDraw caster = draw;
            if (simple) {
                caster.mesh = draw.distantShadowMesh;
            }
            if (auto drawn = DrawStatic(caster, pipeline, cascades[i].uniforms,
                                        cutout ? cutoutSet_ : rhi::TextureSetHandle{});
                !drawn) {
                return drawn;
            }
        }
        if (auto drawn = DrawMoving(cascades[i].uniforms, true); !drawn) {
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
                                        .colorTexture = sceneColor_.texture,
                                        .depth = sceneDepth_});
        !begun) {
        return begun;
    }
    const Frustum view(viewProjection);
    if (auto drawn = DrawMoving(uniforms, false); !drawn) {
        return drawn;
    }
    for (const Material material :
         {Material::Object, Material::Foliage, Material::Terrain, Material::FarTerrain}) {
        const rhi::PipelineHandle pipeline = material == Material::Object    ? object_
                                             : material == Material::Foliage ? foliage_
                                             : material == Material::Terrain ? terrain_
                                                                             : farTerrain_;
        // Nearest first, so that hidden pixels are not shaded.
        ordered_.clear();
        for (const StaticDraw& draw : scene.statics) {
            if (draw.material == material) {
                ordered_.push_back(&draw);
            }
        }
        std::ranges::sort(ordered_, {}, [&](const StaticDraw* draw) {
            const Vec3 closest =
                glm::clamp(scene.camera.position, draw->bounds.min, draw->bounds.max);
            return glm::distance(closest, scene.camera.position);
        });
        for (const StaticDraw* item : ordered_) {
            const StaticDraw& draw = *item;
            if (!view.Intersects(draw.bounds)) {
                ++stats_.culled;
                continue;
            }
            if (auto drawn = DrawStatic(draw, pipeline, uniforms, surfaceSet_); !drawn) {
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
    if (!scene.puffs.empty()) {
        std::vector<Puff> puffs = scene.puffs;
        // Farthest first, since each lets some of what is behind it through.
        std::ranges::sort(puffs, std::ranges::greater{}, [&](const Puff& puff) {
            return glm::distance(puff.position, scene.camera.position);
        });
        const auto slice = device_.PushVertices(std::as_bytes(std::span(puffs)));
        if (!slice) {
            return std::unexpected(slice.error());
        }
        rhi::DrawDesc desc{.pipeline = smoke_,
                           .uniforms = uniforms,
                           .textures = shadowSet_,
                           .count = 6,
                           .instances = static_cast<std::uint32_t>(puffs.size())};
        desc.streams[0].transient = *slice;
        if (auto drawn = device_.Draw(desc); !drawn) {
            return drawn;
        }
        ++stats_.drawCalls;
    }
    device_.EndPass();
    return {};
}

Result<void> Renderer::DrawScreen(std::string_view label, const Target& target,
                                  rhi::PipelineHandle pipeline, rhi::TransientSlice uniforms,
                                  rhi::TextureSetHandle textures) {
    if (auto begun = device_.BeginPass(
            {.label = label, .color = rhi::ColorTarget::Hdr, .colorTexture = target.texture});
        !begun) {
        return begun;
    }
    ++stats_.drawCalls;
    if (auto drawn = device_.Draw(
            {.pipeline = pipeline, .uniforms = uniforms, .textures = textures, .count = 3});
        !drawn) {
        return drawn;
    }
    device_.EndPass();
    return {};
}

Result<void> Renderer::DrawLightEffects(rhi::TransientSlice uniforms) {
    if (auto drawn = DrawScreen("light", lightRaw_, light_, uniforms, lightSet_); !drawn) {
        return drawn;
    }
    if (auto drawn = DrawScreen("light-blur", lightSmooth_, lightBlur_, uniforms, lightBlurSet_);
        !drawn) {
        return drawn;
    }
    if (auto drawn = DrawScreen("compose", composed_, compose_, uniforms, composeSet_); !drawn) {
        return drawn;
    }
    const auto bloom = [&](const Target& target, SurfaceExtent from, rhi::PipelineHandle pipeline,
                           rhi::TextureSetHandle textures) -> Result<void> {
        const auto texel = device_.PushUniforms(Bytes(TexelOf(from)));
        if (!texel) {
            return std::unexpected(texel.error());
        }
        return DrawScreen("bloom", target, pipeline, *texel, textures);
    };
    SurfaceExtent from = composed_.extent;
    for (const BloomLevel& level : bloom_) {
        if (auto drawn = bloom(level.down, from, bloomDown_, level.source); !drawn) {
            return drawn;
        }
        from = level.down.extent;
    }
    for (std::size_t i = kBloomLevels - 1; i-- > 0;) {
        if (auto drawn = bloom(bloom_[i].up, bloom_[i + 1].down.extent, bloomUp_, bloom_[i].merge);
            !drawn) {
            return drawn;
        }
    }
    return {};
}

Result<void> Renderer::PrepareBatches(const RenderScene& scene) {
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

    bodies_.clear();
    std::vector<SkinnedInstance> placed;
    for (const SkinnedBatch& batch : scene.bodies) {
        const Mesh* mesh = meshes_.Get(batch.mesh);
        if (batch.instances.empty() || mesh == nullptr) {
            continue;
        }
        const std::size_t joints = batch.joints.size() / batch.instances.size();
        if (!mesh->skin || joints == 0 || batch.joints.size() % batch.instances.size() != 0) {
            return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
                                         .subsystem = "renderer",
                                         .message = "body without a skin or without joints",
                                         .recoverability = Recoverability::Recoverable,
                                         .resource = {},
                                         .context = {}});
        }
        const auto rows = device_.PushStorage(std::as_bytes(std::span(batch.joints)));
        if (!rows) {
            return std::unexpected(rows.error());
        }
        placed.clear();
        std::size_t row = rows->offset / sizeof(Vec4);
        for (const Instance& instance : batch.instances) {
            placed.push_back({instance, static_cast<std::uint32_t>(row)});
            row += joints * std::tuple_size_v<JointMatrix>;
        }
        const auto slice = device_.PushVertices(std::as_bytes(std::span(placed)));
        if (!slice) {
            return std::unexpected(slice.error());
        }
        bodies_.push_back(
            {batch.mesh, *slice, static_cast<std::uint32_t>(placed.size()), batch.castsShadow});
    }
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

    FrameUniforms uniforms{
        .viewProjection = viewProjection,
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
        .wind = {env.wind.x, env.wind.y, quality_.detailDistance, quality_.grassDistance},
        .discColor = Vec4(env.discColor, scene.farTerrainRadius),
        .surfaces = {scansReady_ ? 1.0F : 0.0F, env.snowLine, 0.0F, 0.0F}};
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
    // Where the horizon is on the screen, from the top.
    const float horizon = 0.5F + (0.5F * std::tan(scene.camera.pitch) /
                                  std::tan(scene.camera.verticalFov * 0.5F));
    const PostUniforms postUniforms{{1.0F / static_cast<float>(sceneExtent_.width),
                                     1.0F / static_cast<float>(sceneExtent_.height), env.exposure,
                                     env.saturation},
                                    {quality_.lightEffects ? kBloomShare : 0.0F, env.shimmer,
                                     horizon, std::fmod(env.timeSeconds, 600.0F)}};
    const auto post = device_.PushUniforms(Bytes(postUniforms));
    if (!post) {
        return std::unexpected(post.error());
    }

    if (auto prepared = PrepareBatches(scene); !prepared) {
        return std::unexpected(prepared.error());
    }
    if (auto drawn = DrawShadows(scene, cascades); !drawn) {
        return std::unexpected(drawn.error());
    }
    if (auto drawn = DrawScene(scene, viewProjection, *main); !drawn) {
        return std::unexpected(drawn.error());
    }
    if (quality_.lightEffects) {
        if (auto drawn = DrawLightEffects(*main); !drawn) {
            return std::unexpected(drawn.error());
        }
    }
    if (auto begun = device_.BeginPass({.label = "post", .color = rhi::ColorTarget::Surface});
        !begun) {
        return std::unexpected(begun.error());
    }
    if (auto drawn = device_.Draw({.pipeline = post_,
                                   .uniforms = *post,
                                   .textures = quality_.lightEffects ? postSet_ : plainPostSet_,
                                   .count = 3});
        !drawn) {
        return std::unexpected(drawn.error());
    }
    ++stats_.drawCalls;
    device_.EndPass();
    return stats_;
}

} // namespace frontier
