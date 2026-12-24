#include "frontier/gameplay/prop_meshes.h"

#include <cmath>
#include <numbers>

namespace frontier {

namespace {

constexpr Vec3 kBark{0.150F, 0.095F, 0.060F};
constexpr Vec3 kPineNeedles{0.050F, 0.090F, 0.045F};
constexpr Vec3 kOakLeaves{0.085F, 0.112F, 0.030F};
constexpr Vec3 kDeadWood{0.280F, 0.230F, 0.180F};
constexpr Vec3 kCactus{0.130F, 0.200F, 0.085F};
constexpr Vec3 kStone{0.300F, 0.265F, 0.225F};
constexpr Vec3 kSage{0.150F, 0.158F, 0.082F};

/// Foliage looks softer when lit as a rounded mass rather than facet by facet.
void RoundNormals(MeshData& mesh, std::size_t firstVertex, const Vec3& center, float amount) {
    for (std::size_t i = firstVertex; i + 2 < mesh.vertices.size(); i += 3) {
        const Vec3 a = mesh.vertices[i].position;
        const Vec3 b = mesh.vertices[i + 1].position;
        const Vec3 c = mesh.vertices[i + 2].position;
        const Vec3 face = glm::normalize(glm::cross(b - a, c - a));
        for (std::size_t j = i; j < i + 3; ++j) {
            const Vec3 outward = glm::normalize(mesh.vertices[j].position - center);
            mesh.vertices[j].normal =
                PackNormal(glm::normalize(glm::mix(face, outward, amount)), SurfaceKind::Leaf);
        }
    }
}

/// A leafy sprig: a folded kite from its stem to its tip.
void Sprig(MeshBuilder& builder, const Vec3& stem, const Vec3& tip, const Vec3& outward,
           float width) {
    const Vec3 along = tip - stem;
    const Vec3 across = glm::cross(outward, along);
    const float length = glm::length(across);
    if (length < 1e-5F) {
        return;
    }
    const Vec3 side = across * (width * 0.5F / length);
    const Vec3 middle = stem + (along * 0.45F);
    const Vec3 fold = outward * (width * -0.18F);
    builder.Triangle(stem, tip, middle + side + fold);
    builder.Triangle(stem, middle - side + fold, tip);
}

/// Covers a rounded mass with sprigs that mostly face outwards.
void Leaves(MeshBuilder& builder, Random& random, const Vec3& center, const Vec3& radii,
            const Vec3& color, int count, float size, float sway) {
    for (int i = 0; i < count; ++i) {
        // Evenly spread directions, then jittered.
        const float y = 1.0F - (2.0F * (static_cast<float>(i) + 0.5F) / static_cast<float>(count));
        const float ring = std::sqrt(1.0F - (y * y));
        const float angle = (static_cast<float>(i) * 2.39996F) + random.Range(-0.3F, 0.3F);
        const Vec3 out{std::cos(angle) * ring, y, std::sin(angle) * ring};
        const Vec3 at = center + (out * radii * random.Range(0.86F, 1.08F));
        const Vec3 jitter{random.Range(-1.0F, 1.0F), random.Range(-0.9F, 0.5F),
                          random.Range(-1.0F, 1.0F)};
        const Vec3 drift = glm::normalize(jitter - (out * glm::dot(jitter, out) * 0.75F));
        const float length = size * random.Range(0.75F, 1.3F);
        // Leaves deep underneath get less light.
        builder.SetColor(color * random.Range(0.72F, 1.30F) * (0.86F + (0.22F * y)), sway);
        Sprig(builder, at - (drift * length * 0.5F), at + (drift * length * 0.5F),
              glm::normalize(out + (jitter * 0.35F)), length * 0.62F);
    }
}

void Append(MeshData& mesh, const MeshData& part) {
    const auto offset = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.insert(mesh.vertices.end(), part.vertices.begin(), part.vertices.end());
    for (const std::uint32_t index : part.indices) {
        mesh.indices.push_back(index + offset);
    }
}

MeshData Pine(int tiers, int sides, bool boughs) {
    MeshBuilder builder;
    builder.SetColor(kBark);
    builder.SetSurface(SurfaceKind::Bark);
    builder.Cylinder({0.0F, -0.4F, 0.0F}, 3.2F, 0.30F, 0.18F, std::max(4, sides - 2));
    MeshData mesh = builder.Take();
    SmoothNormals(mesh);
    builder.SetSurface(SurfaceKind::Leaf);
    // Up close the cones are only the dark heart of the tree, inside its boughs.
    const float heart = boughs ? 0.62F : 1.0F;
    for (int i = 0; i < tiers; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(tiers);
        const float base = 1.7F + (t * 7.0F);
        const float height = (9.8F - base) * (tiers > 2 ? 0.52F : 0.95F);
        const float radius = 2.25F * (1.0F - (t * 0.82F)) * heart;
        const Vec3 shade = kPineNeedles * (0.8F + (0.5F * t)) * (boughs ? 0.6F : 1.0F);
        builder.SetColor(shade, 0.10F + (0.18F * t), 0.05F + (0.12F * t));
        builder.SetTransform(glm::mat4_cast(YawRotation(t * 5.0F)));
        builder.Cylinder({0.0F, base, 0.0F}, height, radius, 0.0F, sides);
    }
    builder.ResetTransform();
    if (boughs) {
        Random random(61);
        constexpr int kWhorls = 11;
        for (int i = 0; i < kWhorls; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kWhorls);
            const float reach = 2.45F * std::pow(1.0F - t, 0.85F);
            const int count = 11 - (i / 2);
            for (int k = 0; k < count; ++k) {
                const float angle =
                    (static_cast<float>(k) + random.Range(-0.3F, 0.3F)) *
                        (2.0F * std::numbers::pi_v<float> / static_cast<float>(count)) +
                    (static_cast<float>(i) * 1.7F);
                const Vec3 out{std::cos(angle), 0.0F, std::sin(angle)};
                const Vec3 side{-out.z, 0.0F, out.x};
                const float length = reach * random.Range(0.82F, 1.15F);
                const Vec3 root = Vec3{0.0F, 2.1F + (t * 7.6F) + random.Range(-0.15F, 0.15F), 0.0F};
                const Vec3 tip = root + (out * length) - Vec3{0.0F, length * 0.42F, 0.0F};
                const Vec3 up = glm::normalize((out * 0.45F) + Vec3{0.0F, 1.0F, 0.0F});
                const float sway = 0.08F + (0.14F * t);
                builder.SetColor(kPineNeedles * random.Range(0.85F, 1.45F), sway);
                Sprig(builder, root, tip, up, length * 0.42F);
                builder.SetColor(kPineNeedles * random.Range(0.85F, 1.45F), sway);
                const Vec3 fork = glm::mix(root, tip, 0.38F);
                const Vec3 drop{0.0F, length * 0.20F, 0.0F};
                Sprig(builder, fork, fork + (((out * 0.7F) + side) * length * 0.38F) - drop, up,
                      length * 0.26F);
                Sprig(builder, fork, fork + (((out * 0.7F) - side) * length * 0.38F) - drop, up,
                      length * 0.26F);
            }
        }
        builder.SetColor(kPineNeedles * 1.2F, 0.24F);
        builder.Cylinder({0.0F, 9.0F, 0.0F}, 1.2F, 0.22F, 0.0F, 5);
    }
    MeshData needles = builder.Take();
    if (boughs) {
        RoundNormals(needles, 0, {0.0F, 3.0F, 0.0F}, 0.45F);
    }
    Append(mesh, needles);
    return mesh;
}

MeshData Oak(int detail) {
    MeshBuilder builder;
    builder.SetColor(kBark);
    builder.SetSurface(SurfaceKind::Bark);
    const Vec3 fork{0.1F, 2.5F, 0.0F};
    builder.Limb({0.0F, -0.4F, 0.0F}, fork, 0.40F, 0.27F, detail > 0 ? 7 : 4);
    if (detail > 0) {
        builder.Limb(fork, {1.4F, 4.2F, 0.4F}, 0.20F, 0.10F, 5);
        builder.Limb(fork, {-1.2F, 4.4F, -0.6F}, 0.20F, 0.10F, 5);
        builder.Limb(fork, {0.1F, 4.9F, 1.0F}, 0.18F, 0.09F, 5);
    }
    MeshData mesh = builder.Take();
    SmoothNormals(mesh);
    Random random(83);
    const auto crown = [&](const Vec3& center, const Vec3& radii, std::uint64_t seed) {
        MeshBuilder leaves;
        const float shade = 0.85F + (0.1F * static_cast<float>(seed % 4));
        // Up close a dark core sits inside a shell of leaves.
        leaves.SetColor(kOakLeaves * shade * (detail > 0 ? 0.72F : 1.0F), 0.16F, 0.08F);
        leaves.Blob(center, radii * (detail > 0 ? 0.92F : 1.0F), 0.18F, seed, detail);
        if (detail > 0) {
            Leaves(leaves, random, center, radii, kOakLeaves * shade * 1.12F, 430, 0.40F, 0.14F);
        }
        MeshData part = leaves.Take();
        RoundNormals(part, 0, center - Vec3{0.0F, 1.0F, 0.0F}, 0.62F);
        Append(mesh, part);
    };
    if (detail > 0) {
        crown({1.7F, 4.8F, 0.5F}, {1.9F, 1.4F, 1.8F}, 1);
        crown({-1.5F, 5.1F, -0.7F}, {2.0F, 1.5F, 1.9F}, 2);
        crown({0.1F, 5.7F, 1.2F}, {1.9F, 1.5F, 1.8F}, 3);
        crown({0.2F, 6.6F, -0.2F}, {1.9F, 1.3F, 1.9F}, 4);
    } else {
        crown({1.5F, 5.0F, 0.5F}, {2.1F, 1.6F, 2.0F}, 5);
        crown({-1.3F, 5.2F, -0.4F}, {2.2F, 1.7F, 2.1F}, 2);
        crown({0.2F, 6.2F, 0.2F}, {2.1F, 1.6F, 2.1F}, 4);
    }
    return mesh;
}

MeshData DeadTree(int sides) {
    MeshBuilder builder;
    builder.SetColor(kDeadWood);
    builder.SetSurface(SurfaceKind::Bark);
    builder.Limb({0.0F, -0.4F, 0.0F}, {0.15F, 2.4F, 0.1F}, 0.28F, 0.17F, sides);
    builder.Limb({0.15F, 2.4F, 0.1F}, {-0.3F, 4.9F, 0.2F}, 0.17F, 0.05F, sides);
    builder.Limb({0.12F, 2.0F, 0.1F}, {1.4F, 3.7F, -0.4F}, 0.12F, 0.04F, sides);
    builder.Limb({0.05F, 3.0F, 0.1F}, {-1.3F, 3.9F, 0.7F}, 0.10F, 0.03F, sides);
    return builder.Take();
}

MeshData Cactus(int sides) {
    MeshBuilder builder;
    builder.SetColor(kCactus);
    builder.Limb({0.0F, -0.3F, 0.0F}, {0.0F, 3.4F, 0.0F}, 0.27F, 0.22F, sides);
    builder.Limb({0.0F, 1.5F, 0.0F}, {0.85F, 1.6F, 0.0F}, 0.15F, 0.16F, sides);
    builder.Limb({0.85F, 1.6F, 0.0F}, {0.88F, 2.7F, 0.0F}, 0.17F, 0.13F, sides);
    builder.Limb({0.0F, 1.1F, 0.0F}, {-0.75F, 1.2F, 0.1F}, 0.15F, 0.15F, sides);
    builder.Limb({-0.75F, 1.2F, 0.1F}, {-0.78F, 2.1F, 0.1F}, 0.16F, 0.12F, sides);
    MeshData mesh = builder.Take();
    SmoothNormals(mesh);
    return mesh;
}

MeshData Boulder(int detail) {
    MeshBuilder builder;
    builder.SetColor(kStone);
    builder.SetSurface(SurfaceKind::Stone);
    builder.Blob({0.0F, 0.35F, 0.0F}, {1.1F, 0.8F, 0.95F}, 0.17F, 17, detail);
    return builder.Take();
}

MeshData Shrub(int blobs, int detail) {
    MeshBuilder builder;
    Random random(29);
    for (int i = 0; i < blobs; ++i) {
        const float angle =
            2.0F * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(blobs);
        const float reach = blobs > 1 ? 0.35F : 0.0F;
        builder.SetColor(kSage * random.Range(0.8F, 1.2F), 0.05F, 0.01F);
        const float size = blobs > 1 ? random.Range(0.32F, 0.46F) : 0.62F;
        builder.Blob({std::cos(angle) * reach, size * 0.7F, std::sin(angle) * reach},
                     Vec3{size, size * 0.95F, size} * (blobs > 1 ? 0.92F : 1.0F), 0.24F,
                     40U + static_cast<std::uint64_t>(i), detail);
        if (blobs > 1) {
            Leaves(builder, random, {std::cos(angle) * reach, size * 0.7F, std::sin(angle) * reach},
                   Vec3{size * 1.05F}, kSage * 1.15F, 60, 0.19F, 0.04F);
        }
    }
    MeshData mesh = builder.Take();
    RoundNormals(mesh, 0, {0.0F, -0.1F, 0.0F}, 0.55F);
    return mesh;
}

} // namespace

PropMesh BuildPropMesh(PropKind kind) {
    switch (kind) {
    case PropKind::Pine: return {Pine(5, 9, true), Pine(4, 7, false)};
    case PropKind::Oak: return {Oak(1), Oak(0)};
    case PropKind::DeadTree: return {DeadTree(6), DeadTree(3)};
    case PropKind::Cactus: return {Cactus(8), Cactus(4)};
    case PropKind::Boulder: return {Boulder(2), Boulder(0)};
    case PropKind::Shrub: return {Shrub(4, 0), Shrub(1, 0)};
    case PropKind::Count: break;
    }
    return {};
}

MeshData BuildGrassMesh() {
    MeshBuilder builder;
    Random random(7);
    for (int i = 0; i < 14; ++i) {
        const float angle = random.Range(0.0F, 6.28F);
        const float reach = random.Range(0.0F, 0.42F);
        const float height = random.Range(0.35F, 0.72F);
        const float lean = random.Range(0.08F, 0.26F);
        const Vec3 root{std::cos(angle * 3.1F) * reach, -0.05F, std::sin(angle * 3.1F) * reach};
        const Vec3 side{std::cos(angle) * 0.032F, 0.0F, std::sin(angle) * 0.032F};
        const Vec3 bend{-std::sin(angle) * lean, 0.0F, std::cos(angle) * lean};
        const Vec3 middle = root + (bend * 0.35F) + Vec3{0.0F, height * 0.55F, 0.0F};
        const Vec3 tip = root + bend + Vec3{0.0F, height, 0.0F};
        const Vec3 color =
            glm::mix(Vec3{0.185F, 0.190F, 0.060F}, Vec3{0.355F, 0.275F, 0.115F}, random.Unit());
        builder.SetColor(color, 0.0F);
        builder.Quad(root - side, root + side, middle + (side * 0.7F), middle - (side * 0.7F));
        builder.Triangle(middle - (side * 0.7F), middle + (side * 0.7F), tip);
    }
    MeshData mesh = builder.Take();
    for (Vertex& vertex : mesh.vertices) {
        const float t = std::clamp(vertex.position.y / 0.7F, 0.0F, 1.0F);
        // Lit like the ground it grows from, and darker near the roots.
        vertex.normal = PackNormal({0.0F, 1.0F, 0.0F});
        const auto channel = [&](unsigned shift) {
            const auto byte = static_cast<float>((vertex.color >> shift) & 0xFFU) / 255.0F;
            return byte * (0.62F + (0.55F * t));
        };
        vertex.color = PackColor({channel(0), channel(8), channel(16)}, 0.004F + (0.17F * t * t));
    }
    return mesh;
}

} // namespace frontier
