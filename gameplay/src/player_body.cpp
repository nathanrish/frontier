#include "frontier/gameplay/player_body.h"

#include "model_file.h"
#include "posture.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace frontier {

namespace {

// MakeHuman's own ends are 1.15 and 2.5 m tall. Saddles and doors here fit people in between.
constexpr float kHeightReach = 0.4F;
// Its heaviest people are only stout, so the slider goes on past them. Without muscle
// they are heavy enough, and more would pull clothes out of shape.
constexpr float kWeightReach = 0.65F;
constexpr std::uint32_t kShapeMagic = 0x534C5946U;
constexpr std::uint32_t kPieceMagic = 0x504C5946U;
constexpr std::uint32_t kMaxChanges = 64;

/// Three ancestries, two sexes, two ages; then muscle and weight for each sex and age; then short
/// and tall for each. In the order of corners_of_shape() in tools/pack_player.py.
constexpr std::size_t kCorners = 12 + 36 + 8;

std::unexpected<Error> Damaged() {
    return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
                                 .subsystem = "game",
                                 .message = "a file of the player's body is damaged",
                                 .recoverability = Recoverability::Recoverable,
                                 .resource = {},
                                 .context = {}});
}

/// Shares of the lowest, the usual and the highest.
std::array<float, 3> Spread(float value) {
    return {std::max(-value, 0.0F), 1.0F - std::abs(value), std::max(value, 0.0F)};
}

std::array<float, kCorners> CornerWeights(const PlayerShape& shape) {
    const std::array sexes{1.0F - shape.sex, shape.sex};
    const std::array ages{1.0F - shape.age, shape.age};
    std::array<float, kCorners> weights{};
    std::size_t next = 0;
    for (const float kind : shape.ancestry) {
        for (const float sex : sexes) {
            for (const float age : ages) {
                weights[next++] = kind * sex * age;
            }
        }
    }
    const float firm = 1.0F + std::min(shape.muscle, 0.0F);
    const float reach = shape.weight > 0.0F ? 1.0F + (kWeightReach * firm) : 1.0F;
    for (const float sex : sexes) {
        for (const float age : ages) {
            for (const float muscle : Spread(shape.muscle)) {
                for (const float weight : Spread(shape.weight * reach)) {
                    weights[next++] = sex * age * muscle * weight;
                }
            }
        }
    }
    for (const float sex : sexes) {
        for (const float age : ages) {
            weights[next++] = sex * age * kHeightReach * std::max(-shape.height, 0.0F);
            weights[next++] = sex * age * kHeightReach * std::max(shape.height, 0.0F);
        }
    }
    return weights;
}

Vec3 UnpackNormal(std::uint32_t packed) {
    const auto part = [packed](std::uint32_t shift) {
        return static_cast<float>(static_cast<std::int8_t>((packed >> shift) & 0xFFU)) / 127.0F;
    };
    return {part(0U), part(8U), part(16U)};
}

/// Normals of a welded mesh, one per corner, as the triangles have them.
std::vector<Vec3> Facing(std::span<const Vec3> places, std::span<const std::uint32_t> indices,
                         std::span<const std::uint16_t> weld) {
    std::vector<Vec3> sums(places.size(), Vec3{0.0F}); // There are no more welds than corners.
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const Vec3& a = places[indices[i]];
        const Vec3 face = glm::cross(places[indices[i + 1]] - a, places[indices[i + 2]] - a);
        for (std::size_t k = 0; k < 3; ++k) {
            sums[weld[indices[i + k]]] += face;
        }
    }
    std::vector<Vec3> normals(places.size());
    for (std::size_t i = 0; i < places.size(); ++i) {
        const Vec3& sum = sums[weld[i]];
        const float length = glm::length(sum);
        normals[i] = length > 0.0F ? sum / length : Vec3{0.0F};
    }
    return normals;
}

} // namespace

PlayerShape PlayerShape::From(std::span<const float> numbers) {
    const auto take = [&numbers](float low, float high, float otherwise) {
        if (numbers.empty()) {
            return otherwise;
        }
        const float value = numbers.front();
        numbers = numbers.subspan(1);
        return std::isfinite(value) ? std::clamp(value, low, high) : otherwise;
    };
    PlayerShape shape;
    shape.sex = take(0.0F, 1.0F, shape.sex);
    shape.age = take(0.0F, 1.0F, shape.age);
    float total = 0.0F;
    for (float& share : shape.ancestry) {
        share = take(0.0F, 1.0F, share);
        total += share;
    }
    for (float& share : shape.ancestry) {
        share = total > 0.0F ? share / total : 1.0F / 3.0F;
    }
    shape.muscle = take(-1.0F, 1.0F, 0.0F);
    shape.weight = take(-1.0F, 1.0F, 0.0F);
    shape.height = take(-1.0F, 1.0F, 0.0F);
    for (float& feature : shape.face) {
        feature = take(-1.0F, 1.0F, 0.0F);
    }
    return shape;
}

Result<PlayerBody> PlayerBody::Parse(std::span<const std::byte> file) {
    Reader reader(file);
    const auto magic = reader.Take<std::uint32_t>();
    const auto joints = reader.Take<std::uint32_t>();
    const auto corners = reader.Take<std::uint32_t>();
    const auto changes = reader.Take<std::uint32_t>();
    const auto features = reader.Take<std::uint32_t>();
    if (magic != kShapeMagic || joints != Posture::kJoints || corners != kCorners || changes == 0 ||
        changes > kMaxChanges || features != PlayerShape::kFeatures) {
        return Damaged();
    }
    PlayerBody body;
    body.changes_ = changes;
    for (std::uint32_t i = 0; i < joints; ++i) {
        const auto parent = reader.Take<std::int32_t>();
        if (i == 0 ? parent != Skeleton::kNoParent
                   : parent < 0 || std::cmp_greater_equal(parent, i)) {
            return Damaged();
        }
        body.parents_.push_back(parent);
    }
    const auto fill = [&reader]<typename T>(std::vector<T>& values, std::size_t count) {
        values.resize(count);
        std::ranges::generate(values, [&reader] { return reader.Take<T>(); });
    };
    fill(body.mix_, std::size_t{corners} * changes);
    fill(body.middle_, changes);
    fill(body.joints_, joints);
    fill(body.jointMoves_, std::size_t{joints} * (changes + features));
    if (!reader.Done()) {
        return Damaged();
    }
    return body;
}

Result<void> PlayerBody::Wear(Slot slot, std::span<const std::byte> file) {
    Reader reader(file);
    const auto magic = reader.Take<std::uint32_t>();
    const auto corners = reader.Take<std::uint32_t>();
    const auto bare = reader.Take<std::uint32_t>();
    const auto moves = reader.Take<std::uint32_t>();
    // Hair has one change more: how it lies under a hat.
    const std::size_t usual = changes_ + PlayerShape::kFeatures;
    Piece piece;
    if (magic != kPieceMagic || moves != usual + (slot == Slot::Hair ? 1 : 0) ||
        !ReadModel(reader, parents_.size(), piece.model) ||
        piece.model.mesh.vertices.size() != corners || bare % 3 != 0 ||
        bare > piece.model.mesh.indices.size() || !reader.Holds(corners, sizeof(std::uint16_t))) {
        return Damaged();
    }
    piece.bare = bare;
    for (std::uint32_t i = 0; i < corners; ++i) {
        piece.weld.push_back(reader.Take<std::uint16_t>());
        if (piece.weld.back() >= corners) {
            return Damaged();
        }
        piece.normals.push_back(UnpackNormal(piece.model.mesh.vertices[i].normal));
    }
    reader.Skip((corners % 2) * sizeof(std::uint16_t));
    for (std::uint32_t i = 0; i < moves; ++i) {
        const auto width = reader.Take<std::uint32_t>();
        const auto step = reader.Take<float>();
        if ((width != 1 && width != 2) || !std::isfinite(step) ||
            !reader.Holds(corners, std::size_t{3} * width)) {
            return Damaged();
        }
        const auto number = [&] {
            return static_cast<float>(width == 2 ? reader.Take<std::int16_t>()
                                                 : reader.Take<std::int8_t>()) *
                   step;
        };
        std::vector<Vec3>& column = piece.moves.emplace_back(corners);
        for (Vec3& move : column) {
            move.x = number();
            move.y = number();
            move.z = number();
        }
        reader.Skip((4 - (std::size_t{corners} * 3 * width % 4)) % 4);
    }
    if (!reader.Done()) {
        return Damaged();
    }
    SetSurface(piece.model.mesh, SurfaceKind::Person);
    pieces_[static_cast<std::size_t>(slot)] = std::move(piece);
    return {};
}

bool PlayerBody::Complete() const {
    const auto worn = [this](Slot slot) {
        return !pieces_[static_cast<std::size_t>(slot)].weld.empty();
    };
    return worn(Slot::Outfit) && worn(Slot::Face);
}

std::vector<float> PlayerBody::Amounts(const PlayerShape& shape) const {
    const std::array<float, kCorners> weights = CornerWeights(shape);
    std::vector<float> amounts(changes_, 0.0F);
    for (std::size_t change = 0; change < changes_; ++change) {
        for (std::size_t corner = 0; corner < kCorners; ++corner) {
            amounts[change] += weights[corner] * mix_[(corner * changes_) + change];
        }
        amounts[change] -= middle_[change];
    }
    amounts.insert(amounts.end(), shape.face.begin(), shape.face.end());
    return amounts;
}

PlayerBody::Shaped PlayerBody::Shape(const PlayerShape& shape) const {
    std::vector<float> amounts = Amounts(shape);
    const std::size_t usual = amounts.size();
    Shaped out;

    std::vector<Vec3> places = joints_;
    for (std::size_t joint = 0; joint < places.size(); ++joint) {
        for (std::size_t change = 0; change < usual; ++change) {
            places[joint] += jointMoves_[(joint * usual) + change] * amounts[change];
        }
        const int parent = parents_[joint];
        const Vec3 from = parent < 0 ? Vec3{0.0F} : places[static_cast<std::size_t>(parent)];
        out.skeleton.Add(parent, {places[joint] - from});
    }

    const bool hatted = !pieces_[static_cast<std::size_t>(Slot::Hat)].weld.empty();
    amounts.push_back(hatted ? 1.0F : 0.0F);
    for (const Piece& piece : pieces_) {
        const std::vector<Vertex>& corners = piece.model.mesh.vertices;
        const std::span<const std::uint32_t> all = piece.model.mesh.indices;
        std::vector<Vec3> before(corners.size());
        std::ranges::transform(corners, before.begin(), &Vertex::position);
        std::vector<Vec3> after = before;
        for (std::size_t change = 0; change < piece.moves.size(); ++change) {
            if (amounts[change] != 0.0F) {
                for (std::size_t i = 0; i < after.size(); ++i) {
                    after[i] += piece.moves[change][i] * amounts[change];
                }
            }
        }
        // The stored normals come from a finer mesh. Only their change is worked out here.
        const std::vector<Vec3> was = Facing(before, all, piece.weld);
        const std::vector<Vec3> is = Facing(after, all, piece.weld);
        const auto base = static_cast<std::uint32_t>(out.model.mesh.vertices.size());
        for (std::size_t i = 0; i < after.size(); ++i) {
            Vertex corner = corners[i];
            corner.position = after[i];
            const Vec3 normal = piece.normals[i] + is[i] - was[i];
            const float length = glm::length(normal);
            corner.normal =
                PackNormal(length > 0.1F ? normal / length : piece.normals[i], SurfaceKind::Person);
            out.model.mesh.vertices.push_back(corner);
        }
        out.model.skin.insert(out.model.skin.end(), piece.model.skin.begin(),
                              piece.model.skin.end());
        for (const std::uint32_t index : hatted ? all.first(piece.bare) : all) {
            out.model.mesh.indices.push_back(base + index);
        }
    }
    return out;
}

} // namespace frontier
