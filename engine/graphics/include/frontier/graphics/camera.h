#pragma once

#include "frontier/core/math.h"

namespace frontier {

/// Right-handed perspective camera. Yaw 0 looks along -Z; angles are radians.
struct Camera {
    Vec3 position{0.0F, 0.0F, 0.0F};
    float yaw{0.0F};
    float pitch{0.0F};
    float verticalFov{glm::radians(60.0F)};
    float nearPlane{0.1F};
    float farPlane{500.0F};

    [[nodiscard]] Vec3 Forward() const;
    [[nodiscard]] Vec3 Right() const;
    [[nodiscard]] Mat4 View() const;
    /// Depth maps to [0, 1]. A non-positive aspect ratio is treated as 1.
    [[nodiscard]] Mat4 Projection(float aspect) const;
};

} // namespace frontier
