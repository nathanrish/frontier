#pragma once

#include "frontier/core/error.h"
#include "frontier/core/math.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace frontier {

/// What an object is made of. Picks the pattern in shaders/mesh_shading.wgsl.
enum class SurfaceKind : std::uint8_t {
    Plain,
    Wood,
    Shingle,
    Stone,
    Leaf,
    Cloth,
    Hide,
    Glass,
    Bark,
    // From here on a scanned image is laid out by the mesh's own texture coordinates. Order and
    // offset match the image layers.
    ScannedCrate,
    ScannedBarrel,
    ScannedBoulder,
    LeafCard, ///< Cut out along the image's transparency, as is GrassCard.
    GrassCard,
    /// Part of a dressed body. The colour then holds the image layer, how much the instance's tint
    /// counts, and how much it looks like skin.
    Person,
    /// A picture of a whole tree on a card that turns to the viewer. The image holds eight sides,
    /// and the texture coordinates are those of the first.
    TreePicture
};

/// Snorm8x4 from a direction; w holds the kind of surface.
[[nodiscard]] std::uint32_t PackNormal(const Vec3& normal, SurfaceKind kind = SurfaceKind::Plain);
/// Unorm8x4 from components in [0, 1].
[[nodiscard]] std::uint32_t PackColor(const Vec3& color, float alpha);

/// Unorm16x2 from texture coordinates in [0, 1], with v pointing down the image.
[[nodiscard]] std::uint32_t PackUv(const Vec2& uv);

/// Albedo is linear. Its alpha is the wind sway weight for objects, and rockiness for terrain.
struct Vertex {
    Vec3 position{0.0F};
    std::uint32_t normal{0};
    std::uint32_t color{0};
    std::uint32_t uv{0}; ///< Unorm16x2. Only scanned surfaces use it.
};
static_assert(sizeof(Vertex) == 24);

/// Which joints of a skeleton move a vertex, and how much each counts.
struct SkinVertex {
    std::array<std::uint8_t, 4> joints{};
    std::array<std::uint8_t, 4> weights{255, 0, 0, 0}; ///< Add up to 255.
};
static_assert(sizeof(SkinVertex) == 8);

/// Placement of one copy of a mesh.
struct Instance {
    Vec3 position{0.0F};
    Vec3 scale{1.0F};
    Vec4 rotation{0.0F, 0.0F, 0.0F, 1.0F}; ///< Quaternion as x, y, z, w.
    std::uint32_t tint{0xFF808080U};       ///< Unorm8x4; 0.5 is neutral. Alpha 0 fades as grass.

    void SetRotation(const Quat& q) { rotation = {q.x, q.y, q.z, q.w}; }
};
static_assert(sizeof(Instance) == 44);

/// Indexed triangle list, counter-clockwise when seen from outside.
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;

    [[nodiscard]] Bounds ComputeBounds() const;
};

/// Reads the models packed by tools/pack_assets.py: for each, a vertex and an index count, then the
/// vertices, then the indices. Fails on anything malformed.
[[nodiscard]] Result<std::vector<MeshData>> ParseModels(std::span<const std::byte> file);

/// Changes the kind of surface of a whole mesh.
void SetSurface(MeshData& mesh, SurfaceKind kind);

/// Rounds off edges between faces that meet at less than about 65 degrees.
void SmoothNormals(MeshData& mesh);

/// Builds flat-shaded meshes from simple shapes. Shapes are placed with the current transform.
class MeshBuilder {
public:
    void SetTransform(const Mat4& transform) { transform_ = transform; }
    void ResetTransform() { transform_ = Mat4(1.0F); }
    /// Applies to shapes added from now on.
    void SetSurface(SurfaceKind kind) { surface_ = kind; }
    /// Sway is the wind weight at the top of the shape; the bottom gets swayBase.
    void SetColor(const Vec3& color, float sway = 0.0F, float swayBase = -1.0F);

    void Triangle(const Vec3& a, const Vec3& b, const Vec3& c);
    void Quad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d);
    /// A quad showing part of an image. a and b are its bottom corners, c and d the top ones.
    void Card(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, const Vec2& uvTopLeft,
              const Vec2& uvBottomRight);
    void Box(const Vec3& center, const Vec3& size);
    /// Vertical tapered prism with caps. A zero top radius makes a cone.
    void Cylinder(const Vec3& base, float height, float bottomRadius, float topRadius, int sides);
    /// Rounded shape; roughness displaces vertices by up to that fraction of the radius.
    void Blob(const Vec3& center, const Vec3& radii, float roughness, std::uint64_t seed,
              int detail = 1);
    /// Tapered limb between two points with rounded ends.
    void Limb(const Vec3& from, const Vec3& to, float fromRadius, float toRadius, int sides = 7);

    [[nodiscard]] MeshData Take();

private:
    std::uint32_t Add(const Vec3& world, const Vec3& normal, float localHeight);

    MeshData mesh_;
    Mat4 transform_{1.0F};
    Vec3 color_{0.5F};
    SurfaceKind surface_{SurfaceKind::Plain};
    float sway_{0.0F};
    float swayBase_{0.0F};
    float swayLow_{0.0F};
    float swayHigh_{1.0F};
};

} // namespace frontier
