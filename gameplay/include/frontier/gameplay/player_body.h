#pragma once

#include "frontier/gameplay/skinned_model.h"
#include "frontier/graphics/skeleton.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace frontier {

/// The build of the player's own character. Everyone is an adult: age runs from 20 to 80 years.
struct PlayerShape {
    static constexpr std::size_t kFeatures = 7;

    float sex{1.0F}; ///< 0 a woman's build, 1 a man's, and everything between.
    float age{0.22F};
    /// Shares of three sets of features. They are scaled to add up to one.
    std::array<float, 3> ancestry{0.0F, 0.0F, 1.0F};
    float muscle{0.35F}; ///< -1 to 1, as are the next two.
    float weight{-0.1F};
    float height{0.25F};
    /// Jaw, chin, cheeks, nose width, nose length, lips and brow, each -1 to 1.
    std::array<float, kFeatures> face{};

    /// Reads the numbers in the order above. Anything missing or out of range becomes harmless.
    [[nodiscard]] static PlayerShape From(std::span<const float> numbers);
};

/// The player's body and what it wears, as packed by tools/pack_player.py. Every piece knows how
/// it moves when the body under it changes, so any build can wear anything (ADR-032).
class PlayerBody {
public:
    /// What can be worn or changed by itself, in the order the page uses.
    enum class Slot : std::uint8_t { Outfit, Face, Hair, Beard, Hat, Neck, kCount };
    static constexpr std::size_t kSlots = static_cast<std::size_t>(Slot::kCount);

    /// Reads the shapes and the skeleton. Fails on anything malformed, as does Wear.
    [[nodiscard]] static Result<PlayerBody> Parse(std::span<const std::byte> file);
    [[nodiscard]] Result<void> Wear(Slot slot, std::span<const std::byte> file);
    void TakeOff(Slot slot) { pieces_[static_cast<std::size_t>(slot)] = {}; }
    /// True once there is a face and something to wear.
    [[nodiscard]] bool Complete() const;

    struct Shaped {
        Skeleton skeleton;
        SkinnedModel model;
    };
    [[nodiscard]] Shaped Shape(const PlayerShape& shape) const;

private:
    struct Piece {
        SkinnedModel model;
        std::vector<Vec3> normals;
        std::vector<std::uint16_t> weld;      ///< Corners with the same number share a place.
        std::vector<std::vector<Vec3>> moves; ///< For each change, how it moves each corner.
        std::size_t bare{0};                  ///< Indices from here on lie under a hat.
    };

    [[nodiscard]] std::vector<float> Amounts(const PlayerShape& shape) const;

    std::vector<int> parents_;
    std::vector<Vec3> joints_;
    std::vector<Vec3> jointMoves_; ///< Joint by joint, one for each change.
    std::size_t changes_{0};       ///< Without the sliders for the face.
    std::vector<float> mix_;       ///< Weighted shape by weighted shape, one for each change.
    std::vector<float> middle_;    ///< The amounts that the stored body already has.
    std::array<Piece, kSlots> pieces_;
};

} // namespace frontier
