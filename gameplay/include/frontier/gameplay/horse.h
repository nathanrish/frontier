#pragma once

#include "frontier/gameplay/rigs.h"
#include "frontier/gameplay/skinned_model.h"
#include "frontier/graphics/skeleton.h"

#include <array>
#include <cstddef>
#include <functional>
#include <span>
#include <vector>

namespace frontier {

/// The realistic horse, as shaped by tools/shape_horse.py. Its gaits are worked out from the ground
/// up: each hoof follows a path that stands still on the ground while it carries weight, and the
/// joints above bend to reach it.
class HorseBody {
public:
    static constexpr std::size_t kLevels = 2; ///< Full detail, and a light version for afar.
    enum Leg : std::uint8_t { RightFore, LeftFore, RightHind, LeftHind, kLegs };

    /// Fails on anything malformed.
    [[nodiscard]] static Result<HorseBody> Parse(std::span<const std::byte> file);

    [[nodiscard]] const SkinnedModel& ModelOf(std::size_t level) const { return levels_[level]; }
    [[nodiscard]] const Skeleton& Bones() const { return skeleton_; }

    /// Appends the joint matrices for a motion.
    void Animate(const AnimalMotion& motion, std::vector<JointMatrix>& matrices) const;

    /// The same for a horse whose limbs are moved by something else.
    void Animate(const HorseLimbs& limbs, std::vector<JointMatrix>& matrices) const;

    /// The ground under the hooves in this motion. `height` gives the ground at a point, and both
    /// are relative to the horse root.
    [[nodiscard]] Footing FootingOn(const AnimalMotion& motion,
                                    const std::function<float(const Vec3&)>& height) const;

    /// Where the rider sits, relative to the horse root.
    [[nodiscard]] static Pose Seat(const AnimalMotion& motion);
    /// Metres covered in one turn of the phase. Must match the tuning that advances the phase.
    [[nodiscard]] static float StrideLength(float speed);
    /// True while a hoof should carry weight.
    [[nodiscard]] static bool Planted(Leg leg, const AnimalMotion& motion);

private:
    Skeleton skeleton_;
    std::array<SkinnedModel, kLevels> levels_;
};

} // namespace frontier
