#pragma once

#include "frontier/gameplay/scatter.h"
#include "frontier/gameplay/terrain_chunk.h"
#include "frontier/gameplay/terrain_field.h"
#include "frontier/graphics/renderer.h"
#include "frontier/world/cell_streamer.h"

#include <array>
#include <memory>
#include <vector>

namespace frontier {

/// Turns the world description into GPU data around the camera and into draws. Holds no game state:
/// everything here can be thrown away and rebuilt, which is what happens after device loss.
class WorldView {
public:
    explicit WorldView(std::shared_ptr<const TerrainField> field);

    [[nodiscard]] Result<void> OnGraphicsReady(Renderer& renderer);
    void OnGraphicsLost() noexcept;
    [[nodiscard]] Result<void> Stream(Vec3 focus, Renderer& renderer, JobSystem& jobs,
                                      const QualitySettings& quality);
    void Extract(RenderScene& scene) const;

    struct Status {
        CellCounts chunks;
        CellCounts grass;
        float completeRadius{0.0F};
    };
    [[nodiscard]] Status GetStatus() const;

private:
    struct ChunkData {
        MeshData terrain;
        Bounds bounds;
        std::array<std::vector<Instance>, kPropKinds> props;
    };
    struct PropBatch {
        InstancesHandle instances;
        std::uint32_t count{0};
    };
    struct Chunk {
        MeshHandle terrain;
        Bounds bounds;
        std::array<PropBatch, kPropKinds> props;
    };
    struct GrassData {
        std::vector<Instance> instances;
        Bounds bounds;
    };
    struct GrassCell {
        PropBatch batch;
        Bounds bounds;
    };
    struct PropHandles {
        MeshHandle nearby;
        MeshHandle distant;
    };

    std::shared_ptr<const TerrainField> field_;
    MeshData farMesh_;
    CellStreamer<ChunkData, Chunk> chunks_;
    CellStreamer<GrassData, GrassCell> grass_;
    std::array<PropHandles, kPropKinds> props_{};
    MeshHandle grassMesh_;
    MeshHandle farTerrain_;
    QualitySettings quality_;
};

} // namespace frontier
