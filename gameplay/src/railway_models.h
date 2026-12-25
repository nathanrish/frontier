#pragma once

#include "frontier/gameplay/models.h"

namespace frontier {

/// The mesh of one of the parts from `ModelPart::Engine` to `ModelPart::WaterTank`.
[[nodiscard]] MeshData BuildRailwayPart(ModelPart part);

} // namespace frontier
