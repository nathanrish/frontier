#pragma once

#include "frontier/gameplay/scatter.h"
#include "frontier/graphics/mesh.h"

namespace frontier {

/// All art is made in code. Each prop has a detailed mesh and a cheap one for the distance.
struct PropMesh {
    MeshData nearby;
    MeshData distant;
};
[[nodiscard]] PropMesh BuildPropMesh(PropKind kind);
[[nodiscard]] MeshData BuildGrassMesh();

} // namespace frontier
