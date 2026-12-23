#include "frontier/graphics/mesh.h"

#include <array>

namespace frontier {

MeshData MakeCube() {
    constexpr std::array kNormals{Vec3{1, 0, 0},  Vec3{-1, 0, 0}, Vec3{0, 1, 0},
                                  Vec3{0, -1, 0}, Vec3{0, 0, 1},  Vec3{0, 0, -1}};
    MeshData mesh;
    mesh.vertices.reserve(24);
    mesh.indices.reserve(36);
    for (const Vec3& normal : kNormals) {
        const Vec3 tangent = normal.y != 0.0F ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        const Vec3 bitangent = glm::cross(normal, tangent);
        const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
        const Vec3 centre = normal * 0.5F;
        const Vec3 u = tangent * 0.5F;
        const Vec3 v = bitangent * 0.5F;
        mesh.vertices.push_back({centre - u - v, normal});
        mesh.vertices.push_back({centre + u - v, normal});
        mesh.vertices.push_back({centre + u + v, normal});
        mesh.vertices.push_back({centre - u + v, normal});
        for (const std::uint32_t offset : {0U, 1U, 2U, 0U, 2U, 3U}) {
            mesh.indices.push_back(base + offset);
        }
    }
    return mesh;
}

} // namespace frontier
