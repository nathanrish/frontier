#pragma once

#include "frontier/gameplay/terrain_field.h"
#include "frontier/graphics/mesh.h"
#include "frontier/world/cell_streamer.h"

#include <array>
#include <vector>

namespace frontier {

/// Terrain chunks are 128 m squares with a vertex every 2 m. All levels of detail share the same
/// vertices and differ only in which indices are drawn. A skirt around the edge hides the cracks
/// between neighbours at different levels.
namespace terrain_chunk {

inline constexpr float kSize = 128.0F;
inline constexpr int kQuads = 64;
inline constexpr std::size_t kLevels = 4;

/// Vertices only; indices come from IndexLists.
[[nodiscard]] MeshData BuildMesh(const TerrainField& field, CellCoord coord);
[[nodiscard]] std::array<std::vector<std::uint32_t>, kLevels> IndexLists();
[[nodiscard]] std::uint8_t LevelFor(float distance);

/// Coarse mesh of the whole map and the land around it, for the view beyond the streamed chunks.
[[nodiscard]] MeshData BuildFarMesh(const TerrainField& field);

} // namespace terrain_chunk

} // namespace frontier
