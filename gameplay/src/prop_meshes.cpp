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
constexpr Vec3 kScannedBark{0.150F, 0.118F, 0.088F};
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
            mesh.vertices[j].normal = PackNormal(glm::normalize(glm::mix(face, outward, amount))) |
                                      (mesh.vertices[j].normal & 0xFF000000U);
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

/// A mass of leaves at the end of an oak's branch.
struct Clump {
    Vec3 center;
    Vec3 radii;
    float shade;
};
/// How an oak has grown. Every level of detail uses the same one, so a tree keeps its outline when
/// it changes.
struct OakShape {
    Vec3 fork;    ///< Where the trunk ends.
    float girth;  ///< Radius of the trunk at the ground.
    Vec3 heart;   ///< Middle of the crown, for its light.
    float lowest; ///< Height of the lowest leaves whose branch leaves the trunk early.
    std::uint64_t seed;
    std::array<Clump, 9> clumps;
};
constexpr std::array<OakShape, ShapesOf(PropKind::Oak)> kOaks{{
    // Wide and uneven, with gaps between the masses.
    {{0.1F, 2.5F, 0.0F},
     0.40F,
     {0.0F, 4.6F, 0.0F},
     4.0F,
     83,
     {{{{2.9F, 4.3F, 0.5F}, {1.25F, 0.75F, 1.20F}, 0.90F},
       {{1.5F, 4.9F, -1.9F}, {1.30F, 0.80F, 1.15F}, 0.95F},
       {{-1.1F, 4.5F, -2.3F}, {1.15F, 0.70F, 1.10F}, 0.88F},
       {{-2.8F, 5.0F, -0.4F}, {1.30F, 0.85F, 1.30F}, 1.00F},
       {{-1.7F, 4.6F, 1.9F}, {1.20F, 0.75F, 1.10F}, 0.92F},
       {{1.0F, 5.2F, 2.2F}, {1.35F, 0.85F, 1.15F}, 1.00F},
       {{1.6F, 6.3F, 0.2F}, {1.35F, 0.90F, 1.30F}, 1.08F},
       {{-0.9F, 6.6F, -0.8F}, {1.40F, 0.90F, 1.30F}, 1.12F},
       {{0.2F, 7.5F, 0.5F}, {1.15F, 0.75F, 1.10F}, 1.18F}}}},
    // Grown among others: tall and narrow, with a long trunk.
    {{-0.15F, 3.5F, 0.1F},
     0.34F,
     {0.0F, 5.8F, 0.0F},
     4.6F,
     131,
     {{{{1.7F, 4.9F, 0.7F}, {1.05F, 0.75F, 1.00F}, 0.88F},
       {{-1.6F, 5.3F, -0.9F}, {1.10F, 0.80F, 1.05F}, 0.92F},
       {{0.3F, 5.5F, -1.7F}, {1.05F, 0.80F, 1.00F}, 0.94F},
       {{-0.7F, 5.8F, 1.6F}, {1.10F, 0.80F, 1.05F}, 0.96F},
       {{1.5F, 6.5F, -0.6F}, {1.10F, 0.85F, 1.05F}, 1.02F},
       {{-1.3F, 6.9F, 0.3F}, {1.10F, 0.85F, 1.10F}, 1.05F},
       {{0.7F, 7.4F, 0.9F}, {1.10F, 0.85F, 1.05F}, 1.08F},
       {{-0.2F, 8.1F, -0.6F}, {1.10F, 0.80F, 1.05F}, 1.14F},
       {{0.3F, 8.8F, 0.2F}, {0.80F, 0.65F, 0.80F}, 1.20F}}}},
    // Old and bent by the wind: low, leaning, with one long branch.
    {{0.75F, 1.9F, -0.2F},
     0.48F,
     {0.8F, 3.6F, 0.0F},
     3.0F,
     197,
     {{{{3.45F, 3.5F, -0.3F}, {1.15F, 0.65F, 1.10F}, 0.92F},
       {{2.7F, 4.4F, 1.5F}, {1.25F, 0.70F, 1.15F}, 0.98F},
       {{2.4F, 4.0F, -2.0F}, {1.20F, 0.65F, 1.10F}, 0.94F},
       {{-1.9F, 3.7F, 0.9F}, {1.15F, 0.65F, 1.10F}, 0.88F},
       {{-1.2F, 4.2F, -1.4F}, {1.15F, 0.70F, 1.10F}, 0.94F},
       {{0.5F, 4.5F, 2.4F}, {1.10F, 0.65F, 1.00F}, 0.97F},
       {{2.1F, 5.4F, -0.3F}, {1.35F, 0.75F, 1.25F}, 1.10F},
       {{0.3F, 5.6F, 0.7F}, {1.30F, 0.75F, 1.20F}, 1.12F},
       {{0.9F, 5.2F, -1.4F}, {1.10F, 0.70F, 1.10F}, 1.06F}}}},
}};

MeshData Oak(int detail, int shape = 0) {
    const OakShape& oak = kOaks.at(static_cast<std::size_t>(shape));
    MeshBuilder builder;
    builder.SetColor(kBark);
    builder.SetSurface(SurfaceKind::Bark);
    const Vec3 fork = oak.fork;
    builder.Limb({0.0F, -0.4F, 0.0F}, fork, oak.girth, oak.girth * 0.68F, detail > 0 ? 7 : 4);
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
        std::uint64_t seed = 1;
        for (const Clump& clump : oak.clumps) {
            crown(clump.center, clump.radii * 1.12F, seed++);
        }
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

/// Corners of a picture in the foliage or grass image.
struct Picture {
    Vec2 topLeft;
    Vec2 bottomRight;
};
constexpr Picture Cell(int column, int row) {
    // A small margin keeps neighbours out of the smaller copies.
    const Vec2 corner = Vec2{static_cast<float>(column), static_cast<float>(row)} * 0.5F;
    return {corner + 0.008F, corner + 0.492F};
}
constexpr Picture kNeedleBough = Cell(0, 1);
constexpr Picture kNarrowSpray = Cell(1, 1);

/// A picture standing on its stem, bent at the middle so that it has some depth.
void LeafCard(MeshBuilder& builder, const Vec3& stem, const Vec3& tip, const Vec3& outward,
              float width, const Picture& picture, float bend) {
    const Vec3 along = tip - stem;
    const Vec3 across = glm::cross(along, outward);
    const float length = glm::length(across);
    if (length < 1e-5F) {
        return;
    }
    const Vec3 side = across * (width * 0.5F / length);
    if (bend == 0.0F) {
        builder.Card(stem - side, stem + side, tip + side, tip - side, picture.topLeft,
                     picture.bottomRight);
        return;
    }
    const Vec3 middle = stem + (along * 0.5F) + (outward * (glm::length(along) * bend));
    const float halfway = (picture.topLeft.y + picture.bottomRight.y) * 0.5F;
    builder.Card(stem - side, stem + side, middle + side, middle - side,
                 {picture.topLeft.x, halfway}, picture.bottomRight);
    builder.Card(middle - side, middle + side, tip + side, tip - side, picture.topLeft,
                 {picture.bottomRight.x, halfway});
}

/// Leaf sprays all over a rounded mass, growing outwards and up.
void LeafCards(MeshBuilder& builder, Random& random, const Vec3& center, const Vec3& radii,
               const Vec3& color, int count, float size, float sway, bool narrow, bool full) {
    for (int i = 0; i < count; ++i) {
        const float y = 1.0F - (1.75F * (static_cast<float>(i) + 0.5F) / static_cast<float>(count));
        const float ring = std::sqrt(std::max(0.0F, 1.0F - (y * y)));
        const float angle = (static_cast<float>(i) * 2.39996F) + random.Range(-0.3F, 0.3F);
        const Vec3 out{std::cos(angle) * ring, y, std::sin(angle) * ring};
        const Vec3 jitter{random.Range(-1.0F, 1.0F), random.Range(-0.4F, 1.0F),
                          random.Range(-1.0F, 1.0F)};
        const Vec3 grow = glm::normalize((out * 0.55F) + (jitter * 0.9F));
        const Vec3 at = center + (out * radii * random.Range(0.45F, 1.18F));
        const float length = size * random.Range(0.8F, 1.25F);
        builder.SetColor(color * random.Range(0.75F, 1.25F) * (0.84F + (0.24F * y)), sway);
        const Vec3 facing = glm::normalize(out + (jitter * 0.3F) + Vec3{0.0F, 0.02F, 0.0F});
        LeafCard(builder, at - (grow * length * 0.4F), at + (grow * length * 0.6F), facing, length,
                 narrow ? kNarrowSpray : Cell(i % 2, 0), full ? 0.12F : 0.0F);
    }
}

struct PineShape {
    float reach;  ///< Length of the lowest boughs, in metres.
    float taper;  ///< Below 1 the crown is full, above 1 it narrows early.
    float lowest; ///< Height of the lowest boughs.
    int whorls;   ///< Rings of boughs on a full tree.
    int boughs;   ///< In the lowest ring.
    std::uint64_t seed;
};
/// One that stands free, and one that grew in a crowd: slim, open and bare further up.
constexpr std::array<PineShape, ShapesOf(PropKind::Pine)> kPines{
    PineShape{2.55F, 0.8F, 1.7F, 15, 8, 61}, PineShape{1.75F, 0.55F, 3.1F, 11, 6, 149}};

/// Full trees are for close up. The others have fewer, flat and larger cards.
MeshData CardPine(bool full, int shape) {
    const PineShape& pine = kPines.at(static_cast<std::size_t>(shape));
    MeshBuilder builder;
    builder.SetColor(kScannedBark);
    builder.SetSurface(SurfaceKind::Bark);
    builder.Cylinder({0.0F, -0.4F, 0.0F}, 9.6F, 0.27F, 0.04F, full ? 8 : 4);
    MeshData mesh = builder.Take();
    SmoothNormals(mesh);
    builder.SetSurface(SurfaceKind::LeafCard);
    Random random(pine.seed);
    const int whorls = full ? pine.whorls : pine.whorls * 2 / 3;
    for (int i = 0; i < whorls; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(whorls);
        const float reach = (pine.reach * std::pow(1.0F - t, pine.taper)) + 0.25F;
        const int count = std::max(3, pine.boughs - (full ? 0 : 2) - (i / 4));
        for (int k = 0; k < count; ++k) {
            const float angle = (static_cast<float>(k) + random.Range(-0.3F, 0.3F)) *
                                    (2.0F * std::numbers::pi_v<float> / static_cast<float>(count)) +
                                (static_cast<float>(i) * 1.7F);
            const Vec3 out{std::cos(angle), 0.0F, std::sin(angle)};
            const float length = reach * random.Range(0.8F, 1.15F);
            const Vec3 root{
                0.0F, pine.lowest + (t * (9.9F - pine.lowest)) + random.Range(-0.2F, 0.2F), 0.0F};
            const Vec3 tip =
                root + (out * length) - Vec3{0.0F, length * random.Range(0.18F, 0.45F), 0.0F};
            const float roll = random.Range(-0.35F, 0.35F);
            const Vec3 up = glm::normalize((out * 0.3F) + Vec3{-out.z * roll, 1.0F, out.x * roll});
            builder.SetColor(kPineNeedles * random.Range(0.9F, 1.5F) * (0.85F + (0.3F * t)),
                             0.08F + (0.14F * t));
            LeafCard(builder, root, tip, up, length * (full ? 0.95F : 1.15F), kNeedleBough,
                     full ? 0.06F : 0.0F);
        }
    }
    builder.SetColor(kPineNeedles * 1.5F, 0.24F);
    for (const Vec3& side : {Vec3{1.0F, 0.0F, 0.0F}, Vec3{0.0F, 0.0F, 1.0F}}) {
        LeafCard(builder, {0.0F, 8.7F, 0.0F}, {0.0F, 10.6F, 0.0F}, side, 0.9F, kNeedleBough, 0.0F);
    }
    MeshData needles = builder.Take();
    RoundNormals(needles, 0, {0.0F, 3.0F, 0.0F}, 0.6F);
    Append(mesh, needles);
    return mesh;
}

MeshData CardOak(bool full, int shape) {
    const OakShape& oak = kOaks.at(static_cast<std::size_t>(shape));
    MeshBuilder builder;
    builder.SetColor(kScannedBark);
    builder.SetSurface(SurfaceKind::Bark);
    const Vec3 fork = oak.fork;
    builder.Limb({0.0F, -0.4F, 0.0F}, fork, oak.girth, oak.girth * 0.68F, full ? 9 : 5);
    for (const Clump& clump : oak.clumps) {
        // Branches leave the trunk at different heights and reach into their leaves.
        const float late = std::clamp((clump.center.y - oak.lowest) / 3.5F, 0.0F, 1.0F);
        const Vec3 start = fork * glm::mix(0.76F, 1.0F, late);
        const Vec3 knee = glm::mix(start, clump.center, 0.5F) + Vec3{0.0F, -0.35F, 0.0F};
        builder.Limb(start, knee, 0.17F, 0.10F, full ? 6 : 3);
        builder.Limb(knee, clump.center, 0.10F, 0.03F, full ? 5 : 3);
    }
    MeshData mesh = builder.Take();
    SmoothNormals(mesh);
    Random random(oak.seed);
    for (const Clump& clump : oak.clumps) {
        builder.SetSurface(SurfaceKind::LeafCard);
        LeafCards(builder, random, clump.center, clump.radii, kOakLeaves * clump.shade,
                  full ? 38 : 19, full ? 1.30F : 1.65F, 0.14F, false, full);
        MeshData part = builder.Take();
        // Lit partly as one crown, partly as separate masses.
        RoundNormals(part, 0, glm::mix(clump.center, oak.heart, 0.35F), 0.72F);
        Append(mesh, part);
    }
    return mesh;
}

/// The simple pine, as tall and wide as a detailed one, whose shadow it casts.
MeshData PineShadow(const MeshData& tree) {
    MeshData mesh = Pine(4, 7, false);
    const Vec3 scale = tree.ComputeBounds().max / mesh.ComputeBounds().max;
    for (Vertex& vertex : mesh.vertices) {
        vertex.position *= Vec3{scale.x, vertex.position.y > 0.0F ? scale.y : 1.0F, scale.x};
    }
    return mesh;
}

/// One flat outline that shows a whole tree from any side. Size, foot and rows match
/// tools/picture_trees.py.
MeshData TreePicture(const MeshData& tree, int row) {
    constexpr float kSize = 11.4F;
    constexpr float kFoot = -0.5F;
    constexpr int kBands = 6;
    const float top = tree.ComputeBounds().max.y;
    const float step = (top - kFoot) / static_cast<float>(kBands);
    // Half as wide, at each height, as the tree's furthest point in the bands next to it.
    std::array<float, kBands + 1> reach{};
    for (const Vertex& vertex : tree.vertices) {
        const float band = std::clamp((vertex.position.y - kFoot) / step, 0.0F, kBands - 0.001F);
        const float out = std::min(std::hypot(vertex.position.x, vertex.position.z), kSize * 0.5F);
        const auto below = static_cast<std::size_t>(band);
        reach.at(below) = std::max(reach.at(below), out);
        reach.at(below + 1) = std::max(reach.at(below + 1), out);
    }
    MeshData mesh;
    for (std::size_t i = 0; i < reach.size(); ++i) {
        const float up = step * static_cast<float>(i);
        const float sway = 0.14F * std::clamp((up - 1.5F) / 7.0F, 0.0F, 1.0F);
        for (const float side : {-reach.at(i), reach.at(i)}) {
            const Vec2 uv{0.5F + (side / kSize), 1.0F - (up / kSize) + static_cast<float>(row)};
            mesh.vertices.push_back({{side, kFoot + up, 0.0F},
                                     PackNormal({0.0F, 0.0F, 1.0F}, SurfaceKind::TreePicture),
                                     PackColor(Vec3{1.0F}, sway),
                                     PackUv(uv * 0.125F)});
        }
        if (i > 0) {
            const auto at = static_cast<std::uint32_t>(i * 2);
            mesh.indices.insert(mesh.indices.end(), {at - 2, at - 1, at + 1, at - 2, at + 1, at});
        }
    }
    return mesh;
}

MeshData CardShrub(bool full) {
    MeshBuilder builder;
    builder.SetSurface(SurfaceKind::LeafCard);
    Random random(29);
    for (int i = 0; i < 4; ++i) {
        const float angle = 1.5708F * static_cast<float>(i);
        const float size = random.Range(0.32F, 0.46F);
        LeafCards(builder, random, {std::cos(angle) * 0.32F, size * 0.6F, std::sin(angle) * 0.32F},
                  Vec3{size}, kSage * 1.3F, full ? 13 : 6, full ? 0.62F : 0.80F, 0.04F, true, full);
    }
    MeshData mesh = builder.Take();
    RoundNormals(mesh, 0, {0.0F, -0.1F, 0.0F}, 0.7F);
    return mesh;
}

MeshData Resized(MeshData mesh, SurfaceKind kind, const Vec3& color, const Vec3& scale,
                 const Vec3& offset) {
    SetSurface(mesh, kind);
    for (Vertex& vertex : mesh.vertices) {
        vertex.position = (vertex.position * scale) + offset;
        vertex.color = PackColor(color, 0.0F);
    }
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
    case PropKind::Pine: return {Pine(5, 9, true), Pine(4, 7, false), {}, {}};
    case PropKind::Oak: return {Oak(1), Oak(0), {}, {}};
    case PropKind::DeadTree: return {DeadTree(6), DeadTree(3), {}, {}};
    case PropKind::Cactus: return {Cactus(8), Cactus(4), {}, {}};
    case PropKind::Boulder: return {Boulder(2), Boulder(0), {}, {}};
    case PropKind::Shrub: return {Shrub(4, 0), Shrub(1, 0), {}, {}};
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

PropMesh BuildScannedPropMesh(PropKind kind, std::span<const MeshData> models, int shape) {
    const auto boulder = [&](ScannedModel model) {
        return Resized(models[static_cast<std::size_t>(model)], SurfaceKind::ScannedBoulder, kStone,
                       {0.88F, 1.45F, 1.6F}, {-0.07F, -0.12F, 0.0F});
    };
    switch (kind) {
    case PropKind::Pine: {
        MeshData full = CardPine(true, shape);
        MeshData picture = TreePicture(full, ShapesOf(PropKind::Oak) + shape);
        MeshData shadow = PineShadow(full);
        return {std::move(full), std::move(shadow), CardPine(false, shape), std::move(picture)};
    }
    case PropKind::Oak: {
        MeshData full = CardOak(true, shape);
        MeshData picture = TreePicture(full, shape);
        return {std::move(full), Oak(0, shape), CardOak(false, shape), std::move(picture)};
    }
    case PropKind::Shrub: return {CardShrub(true), Shrub(1, 0), CardShrub(false), {}};
    case PropKind::Boulder:
        return {boulder(ScannedModel::Boulder), boulder(ScannedModel::DistantBoulder), {}, {}};
    default: return BuildPropMesh(kind);
    }
}

MeshData BuildGrassCards() {
    MeshBuilder builder;
    builder.SetSurface(SurfaceKind::GrassCard);
    Random random(7);
    for (int i = 0; i < 3; ++i) {
        const float angle = (static_cast<float>(i) * 2.094F) + random.Range(-0.3F, 0.3F);
        const Vec3 side{std::cos(angle), 0.0F, std::sin(angle)};
        const Vec3 ahead{-side.z, 0.0F, side.x};
        const Vec3 root = (ahead * random.Range(-0.28F, 0.28F)) - Vec3{0.0F, 0.05F, 0.0F};
        const Vec3 top = root + Vec3{0.0F, random.Range(0.50F, 0.78F), 0.0F} +
                         (ahead * random.Range(-0.16F, 0.16F));
        const Vec3 half = side * random.Range(0.36F, 0.50F);
        builder.SetColor(
            glm::mix(Vec3{0.185F, 0.190F, 0.060F}, Vec3{0.355F, 0.275F, 0.115F}, random.Unit()));
        const Picture tuft = Cell(i % 2, (i / 2) % 2);
        builder.Card(root - half, root + half, top + half, top - half, tuft.topLeft,
                     tuft.bottomRight);
    }
    MeshData mesh = builder.Take();
    for (Vertex& vertex : mesh.vertices) {
        const float t = std::clamp(vertex.position.y / 0.7F, 0.0F, 1.0F);
        vertex.normal = PackNormal({0.0F, 1.0F, 0.0F}, SurfaceKind::GrassCard);
        const auto channel = [&](unsigned shift) {
            return static_cast<float>((vertex.color >> shift) & 0xFFU) / 255.0F *
                   (0.55F + (0.65F * t));
        };
        vertex.color = PackColor({channel(0), channel(8), channel(16)}, 0.004F + (0.17F * t * t));
    }
    return mesh;
}

MeshData FitScannedModel(ScannedModel model, std::span<const MeshData> models) {
    const MeshData& source = models[static_cast<std::size_t>(model)];
    const bool crate = model == ScannedModel::Crate;
    const Vec3 size = crate ? Vec3{0.80F} : Vec3{0.66F, 0.90F, 0.66F};
    const Bounds bounds = source.ComputeBounds();
    const Vec3 scale = size / (bounds.max - bounds.min);
    return Resized(source, crate ? SurfaceKind::ScannedCrate : SurfaceKind::ScannedBarrel,
                   crate ? Vec3{0.235F, 0.150F, 0.090F} : Vec3{0.190F, 0.115F, 0.068F}, scale,
                   (bounds.min + bounds.max) * scale * -0.5F);
}

} // namespace frontier
