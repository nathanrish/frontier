#include "frontier/gameplay/world_view.h"

#include "frontier/gameplay/prop_meshes.h"

#include <cmath>
#include <utility>

namespace frontier {

namespace {

constexpr float kShrubDistance = 230.0F;
constexpr float kNearPropDistance = 60.0F;

CellStreamerConfig ChunkConfig() {
    constexpr int kEdge = static_cast<int>(TerrainField::kHalfExtent / terrain_chunk::kSize);
    return {.cellSize = terrain_chunk::kSize,
            .keepMargin = terrain_chunk::kSize,
            .maxLoading = 6,
            .maxActivationsPerUpdate = 2,
            .minCell = {-kEdge, -kEdge},
            .maxCell = {kEdge - 1, kEdge - 1}};
}

CellStreamerConfig GrassConfig() {
    return {.cellSize = kGrassCellSize,
            .keepMargin = kGrassCellSize,
            .maxLoading = 4,
            .maxActivationsPerUpdate = 2};
}

/// Bounds of the instances, with room for their size.
Bounds InstanceBounds(const std::vector<Instance>& instances, float reach) {
    if (instances.empty()) {
        return {};
    }
    Bounds bounds{instances.front().position, instances.front().position};
    for (const Instance& instance : instances) {
        bounds.Grow(instance.position);
    }
    bounds.min -= Vec3{reach};
    bounds.max += Vec3{reach};
    return bounds;
}

} // namespace

WorldView::WorldView(std::shared_ptr<const TerrainField> field)
    : field_(std::move(field)), farMesh_(terrain_chunk::BuildFarMesh(*field_)),
      chunks_(ChunkConfig(),
              [terrain = field_](CellCoord coord) {
                  ChunkData data;
                  data.terrain = terrain_chunk::BuildMesh(*terrain, coord);
                  data.bounds = data.terrain.ComputeBounds();
                  const ScatteredProps props = ScatterProps(*terrain, coord);
                  for (std::size_t kind = 0; kind < kPropKinds; ++kind) {
                      data.props[kind].reserve(props[kind].size());
                      for (const PropPlacement& placement : props[kind]) {
                          data.props[kind].push_back(ToInstance(placement));
                      }
                  }
                  return data;
              }),
      grass_(GrassConfig(), [terrain = field_](CellCoord coord) {
          GrassData data;
          data.instances = ScatterGrass(*terrain, coord);
          data.bounds = InstanceBounds(data.instances, 1.5F);
          return data;
      }) {}

Result<void> WorldView::OnGraphicsReady(Renderer& renderer) {
    const auto lists = terrain_chunk::IndexLists();
    if (auto uploaded = renderer.SetTerrainIndices(lists); !uploaded) {
        return uploaded;
    }
    const auto upload = [&renderer](std::string_view label, const MeshData& mesh,
                                    MeshHandle& target) -> Result<void> {
        const auto handle = renderer.CreateMesh(label, mesh);
        if (!handle) {
            return std::unexpected(handle.error());
        }
        target = *handle;
        return {};
    };
    for (std::size_t kind = 0; kind < kPropKinds; ++kind) {
        const PropMesh mesh = BuildPropMesh(static_cast<PropKind>(kind));
        if (auto done = upload("prop", mesh.nearby, props_[kind].nearby); !done) {
            return done;
        }
        if (auto done = upload("prop-distant", mesh.distant, props_[kind].distant); !done) {
            return done;
        }
    }
    if (auto done = upload("grass", BuildGrassMesh(), grassMesh_); !done) {
        return done;
    }
    return upload("far-terrain", farMesh_, farTerrain_);
}

void WorldView::OnGraphicsLost() noexcept {
    chunks_.Clear([](Chunk&) {});
    grass_.Clear([](GrassCell&) {});
}

Result<void> WorldView::Stream(Vec3 focus, Renderer& renderer, JobSystem& jobs,
                               const QualitySettings& quality) {
    quality_ = quality;
    const auto batch = [&renderer](const std::vector<Instance>& instances) -> Result<PropBatch> {
        if (instances.empty()) {
            return PropBatch{};
        }
        const auto handle = renderer.CreateInstances(instances);
        if (!handle) {
            return std::unexpected(handle.error());
        }
        return PropBatch{*handle, static_cast<std::uint32_t>(instances.size())};
    };
    const Vec2 center{focus.x, focus.z};
    const auto chunks = chunks_.Update(
        center, quality.viewDistance, jobs,
        [&](CellCoord, ChunkData& data) -> Result<Chunk> {
            Chunk chunk;
            const auto terrain = renderer.CreateMesh("terrain-chunk", data.terrain);
            if (!terrain) {
                return std::unexpected(terrain.error());
            }
            chunk.terrain = *terrain;
            chunk.bounds = data.bounds;
            for (std::size_t kind = 0; kind < kPropKinds; ++kind) {
                const auto props = batch(data.props[kind]);
                if (!props) {
                    return std::unexpected(props.error());
                }
                chunk.props[kind] = *props;
            }
            return chunk;
        },
        [&renderer](Chunk& chunk) {
            renderer.Destroy(chunk.terrain);
            for (const PropBatch& props : chunk.props) {
                renderer.Destroy(props.instances);
            }
        });
    if (!chunks) {
        return chunks;
    }
    return grass_.Update(
        center, quality.grassDistance, jobs,
        [&](CellCoord, GrassData& data) -> Result<GrassCell> {
            const auto grass = batch(data.instances);
            if (!grass) {
                return std::unexpected(grass.error());
            }
            return GrassCell{*grass, data.bounds};
        },
        [&renderer](GrassCell& cell) { renderer.Destroy(cell.batch.instances); });
}

void WorldView::Extract(RenderScene& scene) const {
    chunks_.ForEachActive([&](CellCoord, const Chunk& chunk, float distance) {
        scene.statics.push_back({.mesh = chunk.terrain,
                                 .instances = {},
                                 .bounds = chunk.bounds,
                                 .material = Material::Terrain,
                                 .castsShadow = true,
                                 .lod = terrain_chunk::LevelFor(distance)});
        Bounds props = chunk.bounds;
        props.min -= Vec3{4.0F, 0.0F, 4.0F};
        props.max += Vec3{4.0F, 14.0F, 4.0F};
        for (std::size_t kind = 0; kind < kPropKinds; ++kind) {
            const PropBatch& batch = chunk.props[kind];
            const bool shrub = static_cast<PropKind>(kind) == PropKind::Shrub;
            if (batch.count == 0 || (shrub && distance > kShrubDistance)) {
                continue;
            }
            // Only decoration thins out with quality. Anything solid always shows.
            const float density = shrub ? quality_.vegetationDensity : 1.0F;
            const bool nearby = distance < kNearPropDistance;
            scene.statics.push_back({.mesh = nearby ? props_[kind].nearby : props_[kind].distant,
                                     .instances = batch.instances,
                                     .count = static_cast<std::uint32_t>(
                                         std::ceil(static_cast<float>(batch.count) * density)),
                                     .bounds = props,
                                     .material = Material::Object,
                                     .castsShadow = !shrub || nearby,
                                     .distantShadowMesh = props_[kind].distant});
        }
    });
    grass_.ForEachActive([&](CellCoord, const GrassCell& cell, float) {
        if (cell.batch.count > 0) {
            scene.statics.push_back(
                {.mesh = grassMesh_,
                 .instances = cell.batch.instances,
                 .count = static_cast<std::uint32_t>(
                     std::ceil(static_cast<float>(cell.batch.count) * quality_.vegetationDensity)),
                 .bounds = cell.bounds,
                 .material = Material::Foliage,
                 .castsShadow = false});
        }
    });
    constexpr float kReach = 4000.0F;
    scene.farTerrainRadius = std::max(0.0F, chunks_.CompleteRadius() - 20.0F);
    scene.statics.push_back({.mesh = farTerrain_,
                             .instances = {},
                             .bounds = {Vec3{-kReach}, Vec3{kReach}},
                             .material = Material::FarTerrain,
                             .castsShadow = false});
}

WorldView::Status WorldView::GetStatus() const {
    return {chunks_.Counts(), grass_.Counts(), chunks_.CompleteRadius()};
}

} // namespace frontier
