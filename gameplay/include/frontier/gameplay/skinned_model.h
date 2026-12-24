#pragma once

#include "frontier/graphics/mesh.h"

#include <vector>

namespace frontier {

/// A mesh with the joints that move each of its corners.
struct SkinnedModel {
    MeshData mesh;
    std::vector<SkinVertex> skin;
};

} // namespace frontier
