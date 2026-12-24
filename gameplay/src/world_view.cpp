#include "frontier/gameplay/world_view.h"

#include "frontier/gameplay/prop_meshes.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

namespace frontier {

namespace {

constexpr float kShrubDistance = 230.0F;
constexpr float kNearPropDistance = 60.0F;
constexpr float kBlockSize = 32.0F;
constexpr float kFullCardDistance = 16.0F;
constexpr float kCardDistance = 120.0F; // Leaf cards have few triangles, so they reach further.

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
Bounds InstanceBounds(std::span<const Instance> instances, float reach) {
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

Result<void> Replace(Renderer& renderer, std::string_view label, const MeshData& mesh,
                     MeshHandle& target) {
    const auto handle = renderer.CreateMesh(label, mesh);
    if (!handle) {
        return std::unexpected(handle.error());
    }
    renderer.Destroy(target);
    target = *handle;
    return {};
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
                  for (std::size_t i = 0; i < kLooks; ++i) {
                      const Look look = Looks()[i];
                      std::vector<Instance> instances;
                      for (const PropPlacement& place :
                           props[static_cast<std::size_t>(look.kind)]) {
                          if (ShapeAt(look.kind, place) == look.shape) {
                              instances.push_back(ToInstance(place));
                          }
                      }
                      data.props[i] = GroupProps(coord, std::move(instances));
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
                                    MeshHandle& target) {
        target = {}; // Whatever it was, it went with the last renderer.
        return Replace(renderer, label, mesh, target);
    };
    for (std::size_t look = 0; look < kLooks; ++look) {
        const PropMesh mesh = BuildPropMesh(Looks()[look].kind);
        if (auto done = upload("prop", mesh.nearby, props_[look].nearby); !done) {
            return done;
        }
        if (auto done = upload("prop-distant", mesh.distant, props_[look].distant); !done) {
            return done;
        }
    }
    if (auto done = upload("grass", BuildGrassMesh(), grassMesh_); !done) {
        return done;
    }
    return upload("far-terrain", farMesh_, farTerrain_);
}

Result<void> WorldView::UseScans(Renderer& renderer, std::span<const MeshData> models) {
    for (std::size_t look = 0; look < kLooks; ++look) {
        const PropMesh mesh = BuildScannedPropMesh(Looks()[look].kind, models, Looks()[look].shape);
        if (auto done = Replace(renderer, "prop", mesh.nearby, props_[look].nearby); !done) {
            return done;
        }
        if (auto done = Replace(renderer, "prop-distant", mesh.distant, props_[look].distant);
            !done) {
            return done;
        }
        if (mesh.middle.vertices.empty()) {
            continue;
        }
        if (auto done = Replace(renderer, "prop-middle", mesh.middle, props_[look].middle); !done) {
            return done;
        }
        if (mesh.picture.vertices.empty()) {
            continue;
        }
        if (auto done = Replace(renderer, "prop-picture", mesh.picture, props_[look].picture);
            !done) {
            return done;
        }
    }
    if (auto done = Replace(renderer, "grass", BuildGrassCards(), grassMesh_); !done) {
        return done;
    }
    scanned_ = true;
    return {};
}

void WorldView::OnGraphicsLost() noexcept {
    scanned_ = false;
    props_ = {};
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
            for (std::size_t look = 0; look < kLooks; ++look) {
                const auto props = batch(data.props[look].instances);
                if (!props) {
                    return std::unexpected(props.error());
                }
                chunk.props[look] = *props;
                chunk.blocks[look] = std::move(data.props[look].blocks);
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

WorldView::PropGroup WorldView::GroupProps(CellCoord coord, std::vector<Instance> instances) {
    constexpr int kSide = static_cast<int>(terrain_chunk::kSize / kBlockSize);
    const Vec2 corner{static_cast<float>(coord.x) * terrain_chunk::kSize,
                      static_cast<float>(coord.z) * terrain_chunk::kSize};
    const auto block = [&](const Instance& instance) {
        const auto along = [](float value) {
            return std::clamp(static_cast<int>(value / kBlockSize), 0, kSide - 1);
        };
        return (along(instance.position.z - corner.y) * kSide) +
               along(instance.position.x - corner.x);
    };
    // Order within a block stays as it was, so thinning out by count still looks random.
    std::ranges::stable_sort(instances, {}, block);
    PropGroup group;
    for (std::size_t i = 0; i < instances.size();) {
        std::size_t end = i;
        while (end < instances.size() && block(instances[end]) == block(instances[i])) {
            ++end;
        }
        const std::span<const Instance> members(instances.data() + i, end - i);
        Bounds bounds = InstanceBounds(members, 4.0F);
        bounds.max.y += 10.0F; // Trees are tall.
        group.blocks.push_back(
            {static_cast<std::uint32_t>(i), static_cast<std::uint32_t>(members.size()), bounds});
        i = end;
    }
    group.instances = std::move(instances);
    return group;
}

void WorldView::ExtractProps(const Chunk& chunk, float distance, RenderScene& scene) const {
    Bounds all = chunk.bounds;
    all.min -= Vec3{4.0F, 0.0F, 4.0F};
    all.max += Vec3{4.0F, 14.0F, 4.0F};
    for (std::size_t look = 0; look < kLooks; ++look) {
        const PropBatch& batch = chunk.props[look];
        const bool shrub = Looks()[look].kind == PropKind::Shrub;
        if (batch.count == 0 || (shrub && distance > kShrubDistance)) {
            continue;
        }
        const PropHandles& meshes = props_[look];
        const bool leafy = scanned_ && HasLeafCards(Looks()[look].kind);
        const float detailed = leafy ? kCardDistance : kNearPropDistance;
        // Only decoration thins out with quality. Anything solid always shows.
        const float density = shrub ? quality_.vegetationDensity : 1.0F;
        const auto draw = [&](const PropBlock& block, float away) {
            const bool nearby = away < detailed;
            const bool pictured = scanned_ && !nearby && meshes.picture;
            const bool cards = (leafy && nearby) || pictured;
            scene.statics.push_back({.mesh = pictured                            ? meshes.picture
                                             : !nearby                           ? meshes.distant
                                             : cards && away > kFullCardDistance ? meshes.middle
                                                                                 : meshes.nearby,
                                     .instances = batch.instances,
                                     .first = block.first,
                                     .count = static_cast<std::uint32_t>(
                                         std::ceil(static_cast<float>(block.count) * density)),
                                     .bounds = block.bounds,
                                     .material = cards ? Material::Foliage : Material::Object,
                                     .cutout = cards,
                                     .castsShadow = !shrub || nearby,
                                     .distantShadowMesh = meshes.distant});
        };
        if (distance > detailed && !shrub) {
            draw({0, batch.count, all}, distance);
            continue;
        }
        const Vec3 eye = scene.camera.position;
        for (const PropBlock& block : chunk.blocks[look]) {
            draw(block, glm::distance(glm::clamp(eye, block.bounds.min, block.bounds.max), eye));
        }
    }
}

void WorldView::Extract(RenderScene& scene) const {
    chunks_.ForEachActive([&](CellCoord, const Chunk& chunk, float distance) {
        scene.statics.push_back({.mesh = chunk.terrain,
                                 .instances = {},
                                 .bounds = chunk.bounds,
                                 .material = Material::Terrain,
                                 .castsShadow = true,
                                 .lod = terrain_chunk::LevelFor(distance)});
        ExtractProps(chunk, distance, scene);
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
