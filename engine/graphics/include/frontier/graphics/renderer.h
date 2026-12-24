#pragma once

#include "frontier/graphics/camera.h"
#include "frontier/graphics/culling.h"
#include "frontier/graphics/mesh.h"
#include "frontier/graphics/quality.h"
#include "frontier/graphics/rhi.h"
#include "frontier/graphics/skeleton.h"

#include <array>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <string_view>
#include <vector>

namespace frontier {

using MeshHandle = Handle<struct GpuMeshTag>;
using InstancesHandle = Handle<struct GpuInstancesTag>;

/// Light, sky and weather for one frame. Colours are linear.
struct Environment {
    Vec3 toSun{0.4F, 0.7F, 0.5F}; ///< Unit vector towards the main light, sun or moon.
    Vec3 sunColor{3.0F, 2.8F, 2.4F};
    Vec3 discColor{40.0F, 36.0F, 28.0F};
    Vec3 skyZenith{0.12F, 0.28F, 0.62F};
    Vec3 skyHorizon{0.55F, 0.68F, 0.82F};
    Vec3 ambientGround{0.20F, 0.17F, 0.13F};
    float stars{0.0F};
    float cloudCover{0.2F};
    float wetness{0.0F};
    float fogDensity{0.0006F};
    float fogFalloff{0.012F};
    float exposure{0.9F};
    float saturation{1.05F};
    float snowLine{1.0e6F}; ///< Snow lies above this height.
    float shimmer{0.0F};    ///< Hot air that bends the light near the horizon, 0 to 1.
    Vec2 wind{0.35F, 0.15F};
    float timeSeconds{0.0F};
};

/// Small lamp or fire without shadows. Reach is where its light ends.
struct PointLight {
    Vec3 position{0.0F};
    float reach{10.0F};
    Vec3 color{1.0F};
};
inline constexpr std::size_t kMaxPointLights = 8;

/// Scanned images for surfaces, one layer per kind. The order matches tools/pack_assets.py and
/// shaders/scans.wgsl, followed by the people from tools/pack_people.py and the
/// trees from tools/picture_trees.py.
inline constexpr std::uint32_t kScanLayers = 24;
inline constexpr std::uint32_t kScanColorSize = 1024;
inline constexpr std::uint32_t kScanDetailSize = 512;
/// Bytes of a square four-byte image with all its smaller copies, largest first.
[[nodiscard]] constexpr std::size_t MipChainBytes(std::uint32_t size) noexcept {
    std::size_t pixels = 0;
    for (; size > 0; size /= 2) {
        pixels += std::size_t{size} * size;
    }
    return pixels * 4;
}

enum class Material : std::uint8_t {
    Terrain,    ///< World-space mesh, no instances.
    FarTerrain, ///< As Terrain, hidden near the camera.
    Object,     ///< Instanced, back faces culled.
    Foliage,    ///< Instanced, both faces drawn.
};

/// A draw of GPU-resident data. Skipped when its bounds are out of view.
struct StaticDraw {
    MeshHandle mesh;
    InstancesHandle instances; ///< Ignored for terrain materials.
    std::uint32_t first{0};    ///< Index of the first instance to draw.
    std::uint32_t count{1};
    Bounds bounds;
    Material material{Material::Object};
    bool cutout{false}; ///< Casts shadows in the shape of its image.
    bool castsShadow{true};
    std::uint8_t lod{0};          ///< For terrain: picks the shared index buffer.
    MeshHandle distantShadowMesh; ///< Optional simpler mesh for all but the nearest cascade.
};

/// Instances that change every frame, uploaded when drawn.
struct DynamicBatch {
    MeshHandle mesh;
    std::vector<Instance> instances;
    bool castsShadow{true};
};

/// Soft, see-through smoke, dust or fire. Laid out as an Instance, which shares its vertex format.
struct Puff {
    Vec3 position{0.0F};
    float size{1.0F}; ///< Metres across.
    float glow{0.0F}; ///< Brightness of its own. At 0 the sun and sky light it.
    float unused{0.0F};
    Vec4 traits{0.0F};               ///< x makes this puff unlike others.
    std::uint32_t tint{0xFF808080U}; ///< As in Instance, with the opacity in alpha.
};
static_assert(sizeof(Puff) == sizeof(Instance));

/// Copies of a mesh made with CreateSkinnedMesh, each bent by its own pose.
struct SkinnedBatch {
    MeshHandle mesh;
    std::vector<Instance> instances;
    std::vector<JointMatrix> joints; ///< All of the first instance, then of the second, and so on.
    bool castsShadow{true};
};

/// Plain data extracted from the simulation. The renderer never reads world state directly.
struct RenderScene {
    Camera camera;
    Environment environment;
    float farTerrainRadius{0.0F}; ///< FarTerrain is hidden within this distance of the camera.
    std::vector<StaticDraw> statics;
    std::vector<DynamicBatch> dynamics;
    std::vector<SkinnedBatch> bodies;
    std::vector<Puff> puffs;        ///< In any order.
    std::vector<PointLight> lights; ///< The nearest kMaxPointLights to the camera are used.

    void Clear() {
        puffs.clear();
        lights.clear();
        statics.clear();
        dynamics.clear();
        bodies.clear();
    }
};

struct RenderStats {
    std::uint32_t drawCalls{0};
    std::uint32_t triangles{0};
    std::uint32_t instances{0};
    std::uint32_t culled{0};
};

/// Forward HDR renderer: cascaded shadow maps, scene pass, light effects, then post-processing at
/// full surface size. Borrows the device, which must outlive it. Main thread only. Every GPU
/// resource made through it dies with it.
class Renderer {
public:
    explicit Renderer(rhi::IDevice& device) : device_(device) {}
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    [[nodiscard]] Result<void> Initialize();
    /// One index list per terrain level of detail, shared by every terrain mesh that was created
    /// without its own. Call at most once.
    [[nodiscard]] Result<void> SetTerrainIndices(std::span<const std::vector<std::uint32_t>> lists);

    /// Applies the surface size and quality. Rebuilds render targets only when something changed.
    [[nodiscard]] Result<void> Configure(SurfaceExtent surface, const QualitySettings& quality,
                                         float renderScale);
    [[nodiscard]] Result<RenderStats> Render(const RenderScene& scene);

    /// Mesh indices may be empty for terrain, which uses the shared lists.
    [[nodiscard]] Result<MeshHandle> CreateMesh(std::string_view label, const MeshData& mesh);
    /// One skin entry per vertex. Only drawn as part of a SkinnedBatch.
    [[nodiscard]] Result<MeshHandle> CreateSkinnedMesh(std::string_view label, const MeshData& mesh,
                                                       std::span<const SkinVertex> skin);
    [[nodiscard]] Result<InstancesHandle> CreateInstances(std::span<const Instance> instances);
    void Destroy(MeshHandle handle);
    void Destroy(InstancesHandle handle);

    /// Hands over one layer of scanned images as mip chains: colour as sRGB with transparency, and
    /// normal x, normal y and roughness. Surfaces switch over once every layer has arrived; until
    /// then they use computed patterns. Call between frames.
    [[nodiscard]] Result<void> SetScan(std::uint32_t layer, std::span<const std::byte> color,
                                       std::span<const std::byte> detail);
    [[nodiscard]] bool ScansReady() const noexcept { return scansReady_; }

    [[nodiscard]] SurfaceExtent SceneExtent() const noexcept { return sceneExtent_; }

private:
    static constexpr std::size_t kCascades = 3;
    static constexpr std::size_t kBloomLevels = 5; ///< From a quarter of the scene size down.

    struct Mesh {
        rhi::BufferHandle vertices;
        rhi::BufferHandle skin; ///< Only for skinned meshes.
        rhi::BufferHandle indices;
        std::uint32_t indexCount{0};
    };
    struct IndexList {
        rhi::BufferHandle buffer;
        std::uint32_t count{0};
    };
    struct Cascade {
        Mat4 matrix{1.0F};
        rhi::TransientSlice uniforms;
    };
    /// A colour texture with its size.
    struct Target {
        rhi::TextureHandle texture;
        SurfaceExtent extent;
    };
    struct BloomLevel {
        Target down;                  ///< The scene, shrunk to this size.
        Target up;                    ///< With all smaller levels added back. Unused on the last.
        rhi::TextureSetHandle source; ///< What `down` is made from.
        rhi::TextureSetHandle merge;  ///< What `up` is made from.
    };
    struct PreparedBatch {
        MeshHandle mesh;
        rhi::TransientSlice instances;
        std::uint32_t count{0};
        bool castsShadow{true};
    };

    [[nodiscard]] Result<void> CreatePipelines();
    [[nodiscard]] Result<void> RebuildTargets();
    void ReleaseTargets();
    [[nodiscard]] Result<Target> CreateTarget(std::string_view label, SurfaceExtent extent);
    [[nodiscard]] Result<rhi::TextureSetHandle>
    CreateSet(std::initializer_list<rhi::TextureBinding> bindings);
    [[nodiscard]] Result<void> CreateScanTextures(std::uint32_t colorSize,
                                                  std::uint32_t detailSize);
    /// What terrain and objects read: the shadow atlas and the scans.
    [[nodiscard]] Result<void> RebuildSurfaceSet();
    /// The light pass reads the shadow atlas and the scene depth, so it follows both.
    [[nodiscard]] Result<void> RebuildLightSet();
    [[nodiscard]] Result<void> DrawScreen(std::string_view label, const Target& target,
                                          rhi::PipelineHandle pipeline,
                                          rhi::TransientSlice uniforms,
                                          rhi::TextureSetHandle textures);
    [[nodiscard]] Result<void> DrawLightEffects(rhi::TransientSlice uniforms);
    /// Uploads what moves this frame into batches_ and bodies_.
    [[nodiscard]] Result<void> PrepareBatches(const RenderScene& scene);
    [[nodiscard]] std::array<Mat4, kCascades> CascadeMatrices(const RenderScene& scene) const;
    [[nodiscard]] Result<void> DrawShadows(const RenderScene& scene,
                                           const std::array<Cascade, kCascades>& cascades);
    [[nodiscard]] Result<void> DrawScene(const RenderScene& scene, const Mat4& viewProjection,
                                         rhi::TransientSlice uniforms);
    [[nodiscard]] Result<void> DrawStatic(const StaticDraw& draw, rhi::PipelineHandle pipeline,
                                          rhi::TransientSlice uniforms,
                                          rhi::TextureSetHandle textures);
    /// Everything prepared by PrepareBatches.
    [[nodiscard]] Result<void> DrawMoving(rhi::TransientSlice uniforms, bool shadow);
    [[nodiscard]] Result<void> DrawBatch(const PreparedBatch& batch, rhi::PipelineHandle pipeline,
                                         rhi::TransientSlice uniforms, bool shadow);

    rhi::IDevice& device_;
    HandlePool<Mesh, GpuMeshTag> meshes_;
    HandlePool<rhi::BufferHandle, GpuInstancesTag> instances_;
    std::vector<MeshHandle> liveMeshes_;
    std::vector<InstancesHandle> liveInstances_;
    std::vector<IndexList> terrainIndices_;

    rhi::PipelineHandle terrain_;
    rhi::PipelineHandle farTerrain_;
    rhi::PipelineHandle object_;
    rhi::PipelineHandle foliage_;
    rhi::PipelineHandle skinned_;
    rhi::PipelineHandle sky_;
    rhi::PipelineHandle water_;
    rhi::PipelineHandle smoke_;
    rhi::PipelineHandle post_;
    rhi::PipelineHandle light_;
    rhi::PipelineHandle lightBlur_;
    rhi::PipelineHandle compose_;
    rhi::PipelineHandle bloomDown_;
    rhi::PipelineHandle bloomUp_;
    rhi::PipelineHandle shadowTerrain_;
    rhi::PipelineHandle shadowObject_;
    rhi::PipelineHandle shadowFoliage_;
    rhi::PipelineHandle shadowCutout_;
    rhi::PipelineHandle shadowSkinned_;

    Target sceneColor_;
    Target lightRaw_;
    Target lightSmooth_;
    Target composed_;
    std::array<BloomLevel, kBloomLevels> bloom_;
    rhi::TextureHandle sceneDepth_;
    rhi::TextureHandle shadowAtlas_;
    rhi::TextureSetHandle plainPostSet_; ///< Scene without light effects.
    rhi::TextureSetHandle postSet_;
    rhi::TextureSetHandle lightSet_;
    rhi::TextureSetHandle lightBlurSet_;
    rhi::TextureSetHandle composeSet_;
    rhi::TextureSetHandle shadowSet_;
    rhi::TextureHandle scanColor_;
    rhi::TextureHandle scanDetail_;
    rhi::TextureSetHandle surfaceSet_;
    rhi::TextureSetHandle cutoutSet_;
    std::uint32_t scansLoaded_{0}; ///< One bit per layer.
    bool scansReady_{false};

    SurfaceExtent surface_;
    SurfaceExtent sceneExtent_;
    QualitySettings quality_;
    std::uint32_t atlasSize_{0};
    std::array<float, kCascades> cascadeEnds_{};
    std::vector<PreparedBatch> batches_;
    std::vector<PreparedBatch> bodies_;
    std::vector<const StaticDraw*> ordered_;
    RenderStats stats_;
};

} // namespace frontier
