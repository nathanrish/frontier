#pragma once

#include "frontier/gameplay/skinned_model.h"
#include "frontier/graphics/skeleton.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

/// Reads the files made by tools/pack_people.py and tools/shape_horse.py. They come over the
/// network, so every number is checked before it is used.
namespace frontier {

inline constexpr std::uint32_t kPeopleMagic = 0x504C5046U;
inline constexpr std::uint32_t kMaxJoints = 64;

struct PackedVertex {
    std::array<std::int16_t, 4> position; ///< In tenths of a millimetre; the last one is unused.
    std::uint32_t normal;
    std::uint32_t marks;
    std::uint32_t uv;
    SkinVertex skin;
};
static_assert(sizeof(PackedVertex) == 28);

/// Reads values one after the other, and remembers when the file ends too early.
class Reader {
public:
    explicit Reader(std::span<const std::byte> file) : file_(file) {}

    template <typename T>
    T Take() {
        T value{};
        if (file_.size() < sizeof(T)) {
            good_ = false;
        } else {
            std::memcpy(&value, file_.data(), sizeof(T));
            file_ = file_.subspan(sizeof(T));
        }
        return value;
    }
    void Skip(std::size_t bytes) {
        good_ = good_ && bytes <= file_.size();
        file_ = file_.subspan(std::min(bytes, file_.size()));
    }
    [[nodiscard]] bool Holds(std::size_t count, std::size_t size) const {
        return good_ && count <= file_.size() / size;
    }
    [[nodiscard]] bool Good() const { return good_; }
    [[nodiscard]] bool Done() const { return good_ && file_.empty(); }

private:
    std::span<const std::byte> file_;
    bool good_{true};
};

inline bool ReadModel(Reader& reader, std::size_t joints, SkinnedModel& model) {
    const auto vertices = reader.Take<std::uint32_t>();
    const auto indices = reader.Take<std::uint32_t>();
    if (!reader.Holds(vertices, sizeof(PackedVertex)) || indices % 3 != 0) {
        return false;
    }
    model.mesh.vertices.reserve(vertices);
    model.skin.reserve(vertices);
    for (std::uint32_t i = 0; i < vertices; ++i) {
        const auto packed = reader.Take<PackedVertex>();
        if (std::ranges::any_of(packed.skin.joints, [&](std::uint8_t j) { return j >= joints; })) {
            return false;
        }
        const Vec3 position{packed.position[0], packed.position[1], packed.position[2]};
        model.mesh.vertices.push_back({position * 1e-4F, packed.normal, packed.marks, packed.uv});
        model.skin.push_back(packed.skin);
    }
    if (!reader.Holds(indices, sizeof(std::uint16_t))) {
        return false;
    }
    model.mesh.indices.reserve(indices);
    for (std::uint32_t i = 0; i < indices; ++i) {
        const auto index = reader.Take<std::uint16_t>();
        if (index >= vertices) {
            return false;
        }
        model.mesh.indices.push_back(index);
    }
    reader.Skip((indices % 2) * sizeof(std::uint16_t));
    return reader.Good();
}

/// The start of a file: how the joints hang together. Fails unless it holds this many bodies.
inline bool ReadBones(Reader& reader, std::size_t bodies, std::vector<int>& parents) {
    const auto magic = reader.Take<std::uint32_t>();
    const auto joints = reader.Take<std::uint32_t>();
    if (magic != kPeopleMagic || joints == 0 || joints > kMaxJoints ||
        reader.Take<std::uint32_t>() != bodies) {
        return false;
    }
    for (std::uint32_t i = 0; i < joints; ++i) {
        const auto parent = reader.Take<std::int32_t>();
        // The first joint carries the rest, and everything hangs on something before it.
        if (i == 0 ? parent != Skeleton::kNoParent
                   : parent < 0 || std::cmp_greater_equal(parent, i)) {
            return false;
        }
        parents.push_back(parent);
    }
    return reader.Good();
}

inline void ReadRest(Reader& reader, std::span<const int> parents, Skeleton& skeleton) {
    std::vector<Vec3> places;
    for (const int parent : parents) {
        places.push_back(reader.Take<Vec3>());
        const Vec3 from = parent < 0 ? Vec3{0.0F} : places[static_cast<std::size_t>(parent)];
        skeleton.Add(parent, {places.back() - from});
    }
}

} // namespace frontier
