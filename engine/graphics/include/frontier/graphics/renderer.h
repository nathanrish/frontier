#pragma once

#include "frontier/graphics/camera.h"
#include "frontier/graphics/rhi.h"

#include <cstdint>
#include <vector>

namespace frontier {

struct RenderObject {
    Mat4 transform{1.0F};
    Vec3 color{1.0F};
};

/// Plain data extracted from the simulation. The renderer never reads world state directly.
struct RenderScene {
    Camera camera;
    Vec3 sunDirection{-0.4F, -1.0F, -0.3F}; ///< Direction light travels; need not be normalised.
    Vec3 skyColor{0.55F, 0.68F, 0.82F};
    std::vector<RenderObject> objects;
};

struct RenderStats {
    std::uint32_t drawCalls{0};
    std::uint32_t triangles{0};
};

/// Forward renderer for lit cubes. Borrows the device, which must outlive it. Main thread only.
class Renderer {
public:
    explicit Renderer(rhi::IDevice& device) : device_(device) {}
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    [[nodiscard]] Result<void> Initialize();
    /// Reconfigures the surface and depth buffer. Does nothing when the size is unchanged.
    [[nodiscard]] Result<void> Resize(SurfaceExtent extent);
    [[nodiscard]] Result<RenderStats> Render(const RenderScene& scene);

private:
    rhi::IDevice& device_;
    rhi::PipelineHandle pipeline_;
    rhi::BufferHandle cubeVertices_;
    rhi::BufferHandle cubeIndices_;
    std::uint32_t cubeIndexCount_{0};
    rhi::TextureHandle depth_;
    SurfaceExtent extent_;
};

} // namespace frontier
