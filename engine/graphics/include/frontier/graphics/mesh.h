#pragma once

#include "frontier/core/math.h"

#include <cstdint>
#include <vector>

namespace frontier {

struct Vertex {
    Vec3 position;
    Vec3 normal;
};
static_assert(sizeof(Vertex) == 24);

/// Indexed triangle list, counter-clockwise when seen from outside.
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
};

/// Unit cube centred on the origin with flat normals.
[[nodiscard]] MeshData MakeCube();

} // namespace frontier
