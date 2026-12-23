#pragma once

#include "frontier/graphics/camera.h"
#include "frontier/platform/input.h"

namespace frontier {

inline constexpr float kLookRadiansPerPixel = 0.0032F;

/// Free camera for looking around the world (camera=fly). Moves with WASD or arrows, Q and E
/// change height, and Shift is faster.
void UpdateFlyCamera(Camera& camera, const InputState& input, float deltaSeconds,
                     float groundHeight);

} // namespace frontier
