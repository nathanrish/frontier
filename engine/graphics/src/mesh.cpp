#include "frontier/graphics/mesh.h"

#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace frontier {

namespace {

constexpr float kTau = 2.0F * std::numbers::pi_v<float>;

std::uint32_t Byte(float value) {
    return static_cast<std::uint32_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}

std::uint32_t SignedByte(float value) {
    const auto rounded = static_cast<int>(std::lround(std::clamp(value, -1.0F, 1.0F) * 127.0F));
    return static_cast<std::uint32_t>(rounded) & 0xFFU;
}

} // namespace

std::uint32_t PackNormal(const Vec3& normal) {
    return SignedByte(normal.x) | (SignedByte(normal.y) << 8U) | (SignedByte(normal.z) << 16U);
}

std::uint32_t PackColor(const Vec3& color, float alpha) {
    return Byte(color.r) | (Byte(color.g) << 8U) | (Byte(color.b) << 16U) | (Byte(alpha) << 24U);
}

Bounds MeshData::ComputeBounds() const {
    if (vertices.empty()) {
        return {};
    }
    Bounds bounds{vertices.front().position, vertices.front().position};
    for (const Vertex& vertex : vertices) {
        bounds.Grow(vertex.position);
    }
    return bounds;
}

void MeshBuilder::SetColor(const Vec3& color, float sway, float swayBase) {
    color_ = color;
    sway_ = sway;
    swayBase_ = swayBase < 0.0F ? sway : swayBase;
}

std::uint32_t MeshBuilder::Add(const Vec3& world, const Vec3& normal, float localHeight) {
    const float t =
        std::clamp((localHeight - swayLow_) / std::max(swayHigh_ - swayLow_, 1e-4F), 0.0F, 1.0F);
    mesh_.vertices.push_back(
        {world, PackNormal(normal), PackColor(color_, std::lerp(swayBase_, sway_, t))});
    return static_cast<std::uint32_t>(mesh_.vertices.size() - 1);
}

void MeshBuilder::Triangle(const Vec3& a, const Vec3& b, const Vec3& c) {
    const Vec3 wa = transform_ * Vec4(a, 1.0F);
    const Vec3 wb = transform_ * Vec4(b, 1.0F);
    const Vec3 wc = transform_ * Vec4(c, 1.0F);
    const Vec3 cross = glm::cross(wb - wa, wc - wa);
    const float length = glm::length(cross);
    if (length < 1e-9F) {
        return;
    }
    const Vec3 normal = cross / length;
    const std::uint32_t i = Add(wa, normal, a.y);
    Add(wb, normal, b.y);
    Add(wc, normal, c.y);
    mesh_.indices.insert(mesh_.indices.end(), {i, i + 1, i + 2});
}

void MeshBuilder::Quad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) {
    Triangle(a, b, c);
    Triangle(a, c, d);
}

void MeshBuilder::Box(const Vec3& center, const Vec3& size) {
    const Vec3 h = size * 0.5F;
    swayLow_ = center.y - h.y;
    swayHigh_ = center.y + h.y;
    constexpr std::array kNormals{Vec3{1, 0, 0},  Vec3{-1, 0, 0}, Vec3{0, 1, 0},
                                  Vec3{0, -1, 0}, Vec3{0, 0, 1},  Vec3{0, 0, -1}};
    for (const Vec3& normal : kNormals) {
        const Vec3 tangent = normal.y != 0.0F ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        const Vec3 bitangent = glm::cross(normal, tangent);
        const Vec3 middle = center + (normal * h);
        const Vec3 u = tangent * h;
        const Vec3 v = bitangent * h;
        Quad(middle - u - v, middle + u - v, middle + u + v, middle - u + v);
    }
}

void MeshBuilder::Cylinder(const Vec3& base, float height, float bottomRadius, float topRadius,
                           int sides) {
    swayLow_ = base.y;
    swayHigh_ = base.y + height;
    const Vec3 top = base + Vec3{0.0F, height, 0.0F};
    const auto ring = [&](const Vec3& center, float radius, int i) {
        const float angle = kTau * static_cast<float>(i) / static_cast<float>(sides);
        return center + Vec3{std::cos(angle) * radius, 0.0F, std::sin(angle) * radius};
    };
    for (int i = 0; i < sides; ++i) {
        const Vec3 b0 = ring(base, bottomRadius, i);
        const Vec3 b1 = ring(base, bottomRadius, i + 1);
        const Vec3 t0 = ring(top, topRadius, i);
        const Vec3 t1 = ring(top, topRadius, i + 1);
        Triangle(b0, t0, b1);
        Triangle(b1, t0, t1);
        Triangle(base, b0, b1);
        Triangle(top, t1, t0);
    }
}

void MeshBuilder::Blob(const Vec3& center, const Vec3& radii, float roughness, std::uint64_t seed,
                       int detail) {
    swayLow_ = center.y - radii.y;
    swayHigh_ = center.y + radii.y;
    const float p = std::numbers::phi_v<float>;
    std::vector<Vec3> points{{-1, p, 0}, {1, p, 0}, {-1, -p, 0}, {1, -p, 0},
                             {0, -1, p}, {0, 1, p}, {0, -1, -p}, {0, 1, -p},
                             {p, 0, -1}, {p, 0, 1}, {-p, 0, -1}, {-p, 0, 1}};
    std::vector<std::array<std::size_t, 3>> faces{
        {0, 11, 5},  {0, 5, 1},  {0, 1, 7},  {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4},
        {11, 10, 2}, {10, 7, 6}, {7, 1, 8},  {3, 9, 4},  {3, 4, 2},   {3, 2, 6}, {3, 6, 8},
        {3, 8, 9},   {4, 9, 5},  {2, 4, 11}, {6, 2, 10}, {8, 6, 7},   {9, 8, 1}};
    for (Vec3& point : points) {
        point = glm::normalize(point);
    }
    for (int level = 0; level < detail; ++level) {
        std::vector<std::array<std::size_t, 3>> finer;
        std::vector<std::pair<std::pair<std::size_t, std::size_t>, std::size_t>> edges;
        const auto midpoint = [&](std::size_t a, std::size_t b) {
            const auto key = std::minmax(a, b);
            for (const auto& [edge, index] : edges) {
                if (edge.first == key.first && edge.second == key.second) {
                    return index;
                }
            }
            points.push_back(glm::normalize(points[a] + points[b]));
            edges.push_back({{key.first, key.second}, points.size() - 1});
            return points.size() - 1;
        };
        for (const auto& [a, b, c] : faces) {
            const std::size_t ab = midpoint(a, b);
            const std::size_t bc = midpoint(b, c);
            const std::size_t ca = midpoint(c, a);
            finer.push_back({a, ab, ca});
            finer.push_back({b, bc, ab});
            finer.push_back({c, ca, bc});
            finer.push_back({ab, bc, ca});
        }
        faces = std::move(finer);
    }
    Random random(seed);
    for (Vec3& point : points) {
        point *= 1.0F + (roughness * random.Range(-1.0F, 1.0F));
    }
    for (const auto& [a, b, c] : faces) {
        Triangle(center + (points[a] * radii), center + (points[b] * radii),
                 center + (points[c] * radii));
    }
}

void MeshBuilder::Limb(const Vec3& from, const Vec3& to, float fromRadius, float toRadius,
                       int sides) {
    swayLow_ = std::min(from.y, to.y);
    swayHigh_ = std::max(from.y, to.y);
    const Vec3 axis = glm::normalize(to - from);
    const Vec3 side =
        glm::normalize(glm::cross(axis, std::abs(axis.y) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
    const Vec3 other = glm::cross(axis, side);
    // Rings from pole to pole: rounded cap, shaft, rounded cap.
    struct Ring {
        float along;
        float radius;
    };
    const float length = glm::length(to - from);
    const std::array<Ring, 6> rings{{{-fromRadius, 0.0F},
                                     {-fromRadius * 0.6F, fromRadius * 0.8F},
                                     {0.0F, fromRadius},
                                     {length, toRadius},
                                     {length + (toRadius * 0.6F), toRadius * 0.8F},
                                     {length + toRadius, 0.0F}}};
    const auto point = [&](const Ring& ring, int i) {
        const float angle = kTau * static_cast<float>(i) / static_cast<float>(sides);
        return from + (axis * ring.along) +
               (((side * std::cos(angle)) + (other * std::sin(angle))) * ring.radius);
    };
    for (std::size_t r = 0; r + 1 < rings.size(); ++r) {
        for (int i = 0; i < sides; ++i) {
            const Vec3 a = point(rings[r], i);
            const Vec3 b = point(rings[r], i + 1);
            const Vec3 c = point(rings[r + 1], i + 1);
            const Vec3 d = point(rings[r + 1], i);
            Triangle(a, b, c);
            Triangle(a, c, d);
        }
    }
}

MeshData MeshBuilder::Take() {
    return std::exchange(mesh_, {});
}

} // namespace frontier
