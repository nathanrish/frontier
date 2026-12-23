#include "frontier/graphics/camera.h"

#include <cmath>

namespace frontier {

Vec3 Camera::Forward() const {
    return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}

Vec3 Camera::Right() const {
    return {std::cos(yaw), 0.0F, -std::sin(yaw)};
}

Mat4 Camera::View() const {
    return glm::lookAt(position, position + Forward(), Vec3{0.0F, 1.0F, 0.0F});
}

Mat4 Camera::Projection(float aspect) const {
    return glm::perspective(verticalFov, aspect > 0.0F ? aspect : 1.0F, nearPlane, farPlane);
}

} // namespace frontier
