#include "frontier/graphics/renderer.h"

#include "frontier/graphics/mesh.h"
#include "frontier_shaders.h"

#include <array>
#include <cstddef>
#include <span>

namespace frontier {

namespace {

/// Mirrors `Uniforms` in shaders/lit.wgsl.
struct LitUniforms {
    Mat4 modelViewProjection;
    Mat4 model;
    Vec4 color;
    Vec4 sunDirection;
    Vec4 cameraPosition;
    Vec4 skyColor;
};
static_assert(sizeof(LitUniforms) == 192);

} // namespace

Renderer::~Renderer() {
    device_.Destroy(depth_);
    device_.Destroy(cubeIndices_);
    device_.Destroy(cubeVertices_);
    device_.Destroy(pipeline_);
}

Result<void> Renderer::Initialize() {
    constexpr std::array kAttributes{
        rhi::VertexAttribute{rhi::VertexFormat::Float32x3, offsetof(Vertex, position), 0},
        rhi::VertexAttribute{rhi::VertexFormat::Float32x3, offsetof(Vertex, normal), 1}};
    const auto pipeline = device_.CreatePipeline({.label = "lit",
                                                  .wgsl = shaders::kLit,
                                                  .vertexStride = sizeof(Vertex),
                                                  .attributes = kAttributes,
                                                  .uniformSize = sizeof(LitUniforms)});
    if (!pipeline) {
        return std::unexpected(pipeline.error());
    }
    pipeline_ = *pipeline;

    const MeshData cube = MakeCube();
    const auto vertices = device_.CreateBuffer({.label = "cube-vertices",
                                                .usage = rhi::BufferUsage::Vertex,
                                                .data = std::as_bytes(std::span(cube.vertices))});
    if (!vertices) {
        return std::unexpected(vertices.error());
    }
    cubeVertices_ = *vertices;
    const auto indices = device_.CreateBuffer({.label = "cube-indices",
                                               .usage = rhi::BufferUsage::Index,
                                               .data = std::as_bytes(std::span(cube.indices))});
    if (!indices) {
        return std::unexpected(indices.error());
    }
    cubeIndices_ = *indices;
    cubeIndexCount_ = static_cast<std::uint32_t>(cube.indices.size());
    return {};
}

Result<void> Renderer::Resize(SurfaceExtent extent) {
    if (extent == extent_) {
        return {};
    }
    if (auto configured = device_.ConfigureSurface(extent); !configured) {
        return configured;
    }
    const auto depth = device_.CreateTexture(
        {.label = "depth", .format = rhi::TextureFormat::Depth24Plus, .extent = extent});
    if (!depth) {
        return std::unexpected(depth.error());
    }
    device_.Destroy(depth_);
    depth_ = *depth;
    extent_ = extent;
    return {};
}

Result<RenderStats> Renderer::Render(const RenderScene& scene) {
    const float aspect = extent_.height == 0 ? 1.0F
                                             : static_cast<float>(extent_.width) /
                                                   static_cast<float>(extent_.height);
    const Mat4 viewProjection = scene.camera.Projection(aspect) * scene.camera.View();

    const auto begun = device_.BeginFrame(
        {.clearColor = {scene.skyColor.r, scene.skyColor.g, scene.skyColor.b, 1.0F},
         .depth = depth_});
    if (!begun) {
        return std::unexpected(begun.error());
    }

    RenderStats stats;
    for (const RenderObject& object : scene.objects) {
        const LitUniforms uniforms{.modelViewProjection = viewProjection * object.transform,
                                   .model = object.transform,
                                   .color = Vec4(object.color, 1.0F),
                                   .sunDirection = Vec4(glm::normalize(scene.sunDirection), 0.0F),
                                   .cameraPosition = Vec4(scene.camera.position, 1.0F),
                                   .skyColor = Vec4(scene.skyColor, 1.0F)};
        const auto drawn =
            device_.DrawIndexed({.pipeline = pipeline_,
                                 .vertices = cubeVertices_,
                                 .indices = cubeIndices_,
                                 .indexCount = cubeIndexCount_,
                                 .uniforms = std::as_bytes(std::span(&uniforms, 1))});
        if (!drawn) {
            device_.EndFrame();
            return std::unexpected(drawn.error());
        }
        ++stats.drawCalls;
        stats.triangles += cubeIndexCount_ / 3;
    }
    device_.EndFrame();
    return stats;
}

} // namespace frontier
