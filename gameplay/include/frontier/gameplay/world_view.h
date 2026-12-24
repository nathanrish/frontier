#pragma once

#include "frontier/gameplay/scatter.h"
#include "frontier/gameplay/terrain_chunk.h"
#include "frontier/gameplay/terrain_field.h"
#include "frontier/graphics/renderer.h"
#include "frontier/world/cell_streamer.h"

#include <array>
#include <memory>
#include <span>
#include <vector>

namespace frontier {

/// Turns the world description into GPU data around the camera and into draws. Holds no game state:
/// everything here can be thrown away and rebuilt, which is what happens after device loss.
class WorldView {
public:
    explicit WorldView(std::shared_ptr<const TerrainField> field);

    [[nodiscard]] Result<void> OnGraphicsReady(Renderer& renderer);
    void OnGraphicsLost() noexcept;
    /// Swaps in the meshes that need scanned images. Call once the renderer has them.
    [[nodiscard]] Result<void> UseScans(Renderer& renderer, std::span<const MeshData> models);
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
    /// One shape of one kind of prop: what has its own meshes and draws.
    struct Look {
        PropKind kind{PropKind::Pine};
        int shape{0};
    };
    static constexpr std::size_t kLooks = [] {
        std::size_t looks = 0;
        for (std::size_t kind = 0; kind < kPropKinds; ++kind) {
            looks += static_cast<std::size_t>(ShapesOf(static_cast<PropKind>(kind)));
        }
        return looks;
    }();
    [[nodiscard]] static constexpr std::array<Look, kLooks> Looks() {
        std::array<Look, kLooks> looks{};
        std::size_t next = 0;
        for (std::size_t kind = 0; kind < kPropKinds; ++kind) {
            for (int shape = 0; shape < ShapesOf(static_cast<PropKind>(kind)); ++shape) {
                looks.at(next++) = {static_cast<PropKind>(kind), shape};
            }
        }
        return looks;
    }

    /// Neighbouring props that share a level of detail.
    struct PropBlock {
        std::uint32_t first{0};
        std::uint32_t count{0};
        Bounds bounds;
    };
    /// One look of prop in a chunk, ordered by block.
    struct PropGroup {
        std::vector<Instance> instances;
        std::vector<PropBlock> blocks;
    };
    struct ChunkData {
        MeshData terrain;
        Bounds bounds;
        std::array<PropGroup, kLooks> props;
    };
    struct PropBatch {
        InstancesHandle instances;
        std::uint32_t count{0};
    };
    struct Chunk {
        MeshHandle terrain;
        Bounds bounds;
        std::array<PropBatch, kLooks> props;
        std::array<std::vector<PropBlock>, kLooks> blocks;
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
        MeshHandle middle;
        MeshHandle picture;
    };

    [[nodiscard]] static PropGroup GroupProps(CellCoord coord, std::vector<Instance> instances);
    void ExtractProps(const Chunk& chunk, float distance, RenderScene& scene) const;

    std::shared_ptr<const TerrainField> field_;
    MeshData farMesh_;
    CellStreamer<ChunkData, Chunk> chunks_;
    CellStreamer<GrassData, GrassCell> grass_;
    bool scanned_{false};
    std::array<PropHandles, kLooks> props_{};
    MeshHandle grassMesh_;
    MeshHandle farTerrain_;
    QualitySettings quality_;
};

} // namespace frontier
