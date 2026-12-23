#pragma once

#include "frontier/core/math.h"

#include <array>

namespace frontier {

/// Six planes of a view volume, taken from a view-projection matrix with zero-to-one depth.
class Frustum {
public:
    explicit Frustum(const Mat4& viewProjection);
    /// Conservative: may accept a box that is just outside, never rejects one that is inside.
    [[nodiscard]] bool Intersects(const Bounds& bounds) const;

private:
    std::array<Vec4, 6> planes_{};
};

} // namespace frontier
