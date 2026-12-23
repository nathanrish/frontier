#include "frontier/gameplay/terrain_chunk.h"

#include <cmath>

namespace frontier::terrain_chunk {

namespace {

constexpr int kSide = kQuads + 1;
constexpr float kSkirtDepth = 7.0F;

std::uint32_t GridIndex(int x, int z) {
    return (static_cast<std::uint32_t>(z) * static_cast<std::uint32_t>(kSide)) +
           static_cast<std::uint32_t>(x);
}

/// Heights on a grid with one extra row on every side, so normals at the border are exact.
class HeightGrid {
public:
    HeightGrid(const TerrainField& field, Vec2 origin, float spacing, int side)
        : spacing_(spacing), stride_(side + 2),
          heights_(static_cast<std::size_t>(stride_) * static_cast<std::size_t>(stride_)) {
        for (int z = -1; z <= side; ++z) {
            for (int x = -1; x <= side; ++x) {
                heights_[Index(x, z)] = field.Height(origin.x + (static_cast<float>(x) * spacing),
                                                     origin.y + (static_cast<float>(z) * spacing));
            }
        }
    }
    [[nodiscard]] float At(int x, int z) const { return heights_[Index(x, z)]; }
    [[nodiscard]] Vec3 NormalAt(int x, int z) const {
        return glm::normalize(
            Vec3{At(x - 1, z) - At(x + 1, z), 2.0F * spacing_, At(x, z - 1) - At(x, z + 1)});
    }

private:
    [[nodiscard]] std::size_t Index(int x, int z) const {
        return (static_cast<std::size_t>(z + 1) * static_cast<std::size_t>(stride_)) +
               static_cast<std::size_t>(x + 1);
    }
    float spacing_;
    int stride_;
    std::vector<float> heights_;
};

Vertex MakeVertex(const TerrainField& field, const Vec3& position, const Vec3& normal) {
    const Vec4 surface = field.Surface(position.x, position.z, position.y, normal);
    return {position, PackNormal(normal), PackColor(Vec3(surface), surface.w)};
}

} // namespace

MeshData BuildMesh(const TerrainField& field, CellCoord coord) {
    constexpr float kSpacing = kSize / static_cast<float>(kQuads);
    const Vec2 origin{static_cast<float>(coord.x) * kSize, static_cast<float>(coord.z) * kSize};
    const HeightGrid grid(field, origin, kSpacing, kSide);
    MeshData mesh;
    mesh.vertices.reserve(static_cast<std::size_t>(kSide) * static_cast<std::size_t>(kSide + 4));
    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            mesh.vertices.push_back(
                MakeVertex(field,
                           {origin.x + (static_cast<float>(x) * kSpacing), grid.At(x, z),
                            origin.y + (static_cast<float>(z) * kSpacing)},
                           grid.NormalAt(x, z)));
        }
    }
    const auto skirt = [&mesh](int x, int z) {
        Vertex vertex = mesh.vertices[GridIndex(x, z)];
        vertex.position.y -= kSkirtDepth;
        mesh.vertices.push_back(vertex);
    };
    for (int i = 0; i < kSide; ++i) {
        skirt(i, 0);
    }
    for (int i = 0; i < kSide; ++i) {
        skirt(i, kQuads);
    }
    for (int i = 0; i < kSide; ++i) {
        skirt(0, i);
    }
    for (int i = 0; i < kSide; ++i) {
        skirt(kQuads, i);
    }
    return mesh;
}

std::array<std::vector<std::uint32_t>, kLevels> IndexLists() {
    constexpr std::array<int, kLevels> kSteps{1, 2, 4, 8};
    std::array<std::vector<std::uint32_t>, kLevels> lists;
    for (std::size_t level = 0; level < kLevels; ++level) {
        std::vector<std::uint32_t>& out = lists[level];
        const int step = kSteps[level];
        const auto quad =
            [&out](std::uint32_t a, std::uint32_t b, std::uint32_t c,
                   std::uint32_t d) { // Split along the same diagonal as the physics height field.
                out.insert(out.end(), {a, b, d, a, d, c});
            };
        for (int z = 0; z < kQuads; z += step) {
            for (int x = 0; x < kQuads; x += step) {
                quad(GridIndex(x, z), GridIndex(x, z + step), GridIndex(x + step, z),
                     GridIndex(x + step, z + step));
            }
        }
        constexpr auto kBase = static_cast<std::uint32_t>(kSide * kSide);
        for (int i = 0; i < kQuads; i += step) {
            const auto at = static_cast<std::uint32_t>(i);
            const std::uint32_t next = at + static_cast<std::uint32_t>(step);
            constexpr auto kRow = static_cast<std::uint32_t>(kSide);
            const std::uint32_t north = kBase;
            const std::uint32_t south = north + kRow;
            const std::uint32_t west = south + kRow;
            const std::uint32_t east = west + kRow;
            quad(GridIndex(i, 0), GridIndex(i + step, 0), north + at, north + next);
            quad(GridIndex(i, kQuads), south + at, GridIndex(i + step, kQuads), south + next);
            quad(GridIndex(0, i), west + at, GridIndex(0, i + step), west + next);
            quad(GridIndex(kQuads, i), GridIndex(kQuads, i + step), east + at, east + next);
        }
    }
    return lists;
}

std::uint8_t LevelFor(float distance) {
    if (distance < 70.0F) {
        return 0;
    }
    if (distance < 200.0F) {
        return 1;
    }
    return distance < 480.0F ? 2 : 3;
}

MeshData BuildFarMesh(const TerrainField& field) {
    constexpr int kFarSide = 161;
    constexpr float kSpacing = 40.0F;
    constexpr float kHalf = kSpacing * static_cast<float>(kFarSide - 1) * 0.5F;
    const HeightGrid grid(field, {-kHalf, -kHalf}, kSpacing, kFarSide);
    MeshData mesh;
    for (int z = 0; z < kFarSide; ++z) {
        for (int x = 0; x < kFarSide; ++x) {
            mesh.vertices.push_back(
                MakeVertex(field,
                           {(static_cast<float>(x) * kSpacing) - kHalf, grid.At(x, z),
                            (static_cast<float>(z) * kSpacing) - kHalf},
                           grid.NormalAt(x, z)));
        }
    }
    for (int z = 0; z + 1 < kFarSide; ++z) {
        for (int x = 0; x + 1 < kFarSide; ++x) {
            const auto a = static_cast<std::uint32_t>((z * kFarSide) + x);
            const std::uint32_t b = a + static_cast<std::uint32_t>(kFarSide);
            mesh.indices.insert(mesh.indices.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }
    return mesh;
}

} // namespace frontier::terrain_chunk
