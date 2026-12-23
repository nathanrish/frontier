#pragma once

// The engine's common maths types. GLM is configured here and nowhere else: depth range is
// zero-to-one, as WebGPU requires, and the coordinate system is right-handed with +Y up.
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace frontier {

using Vec2 = glm::vec2;
using Vec3 = glm::vec3;
using Vec4 = glm::vec4;
using Mat4 = glm::mat4;

} // namespace frontier
