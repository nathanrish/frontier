// Writes the detailed trees to a file, for tools/picture_trees.py to take their pictures.
#include "frontier/gameplay/prop_meshes.h"

#include <array>
#include <cstdio>
#include <fstream>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: frontier_tree_meshes <file>\n");
        return 2;
    }
    std::ofstream file(argv[1], std::ios::binary);
    const auto write = [&file](const auto* data, std::size_t count) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        file.write(reinterpret_cast<const char*>(data),
                   static_cast<std::streamsize>(count * sizeof(*data)));
    };
    for (const frontier::PropKind kind : {frontier::PropKind::Oak, frontier::PropKind::Pine}) {
        for (int shape = 0; shape < frontier::ShapesOf(kind); ++shape) {
            const frontier::MeshData mesh = frontier::BuildScannedPropMesh(kind, {}, shape).nearby;
            const std::array counts{static_cast<std::uint32_t>(mesh.vertices.size()),
                                    static_cast<std::uint32_t>(mesh.indices.size())};
            write(counts.data(), counts.size());
            write(mesh.vertices.data(), mesh.vertices.size());
            write(mesh.indices.data(), mesh.indices.size());
        }
    }
    return file.good() ? 0 : 1;
}
