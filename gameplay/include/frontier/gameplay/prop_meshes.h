#pragma once

#include "frontier/gameplay/scatter.h"
#include "frontier/graphics/mesh.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace frontier {

/// The models in assets/models/scanned.bin, in file order.
enum class ScannedModel : std::uint8_t { Crate, Barrel, Boulder, DistantBoulder, Count };
inline constexpr auto kScannedModels = static_cast<std::size_t>(ScannedModel::Count);

/// Made in code. Each prop has a detailed mesh and a cheap one for the distance.
struct PropMesh {
    MeshData nearby;
    MeshData distant;
    MeshData middle;  ///< Only for props with leaf cards.
    MeshData picture; ///< Only for trees: stands in for `distant` in view, but not in shadows.
};
[[nodiscard]] PropMesh BuildPropMesh(PropKind kind);
[[nodiscard]] MeshData BuildGrassMesh();

/// The same props for when the scanned images are loaded: leaves are pictures on cards, and the
/// boulder is a scan. Cards need Material::Foliage.
[[nodiscard]] PropMesh BuildScannedPropMesh(PropKind kind, std::span<const MeshData> models,
                                            int shape = 0);
[[nodiscard]] MeshData BuildGrassCards();
[[nodiscard]] constexpr bool HasLeafCards(PropKind kind) noexcept {
    return kind == PropKind::Pine || kind == PropKind::Oak || kind == PropKind::Shrub;
}
/// The crate or barrel, resized to fill its physics shape.
[[nodiscard]] MeshData FitScannedModel(ScannedModel model, std::span<const MeshData> models);

} // namespace frontier
