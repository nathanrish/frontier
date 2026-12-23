#include "frontier/graphics/culling.h"

namespace frontier {

Frustum::Frustum(const Mat4& m) {
    const Mat4 rows = glm::transpose(m);
    planes_ = {rows[3] + rows[0], rows[3] - rows[0], rows[3] + rows[1],
               rows[3] - rows[1], rows[2],           rows[3] - rows[2]};
}

bool Frustum::Intersects(const Bounds& bounds) const {
    for (const Vec4& plane : planes_) {
        const Vec3 farthest{plane.x > 0.0F ? bounds.max.x : bounds.min.x,
                            plane.y > 0.0F ? bounds.max.y : bounds.min.y,
                            plane.z > 0.0F ? bounds.max.z : bounds.min.z};
        if (glm::dot(Vec3(plane), farthest) + plane.w < 0.0F) {
            return false;
        }
    }
    return true;
}

} // namespace frontier
