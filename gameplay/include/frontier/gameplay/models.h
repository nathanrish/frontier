#pragma once

#include "frontier/core/math.h"
#include "frontier/graphics/mesh.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace frontier {

/// Meshes for things that move, one per rigid part. Limbs hang down from their joint at the
/// origin. Everything faces -Z. Parts marked "tinted" are mid-grey, so the tint is their colour.
enum class ModelPart : std::uint8_t {
    HumanTorso,    ///< Tinted. From the hips up.
    HumanVest,     ///< Tinted. Worn over the torso.
    HumanSkirt,    ///< Tinted.
    HumanHead,     ///< Tinted.
    HumanHair,     ///< Tinted.
    HumanHat,      ///< Tinted.
    HumanUpperArm, ///< Tinted.
    HumanForearm,  ///< Tinted.
    HumanHand,     ///< Tinted.
    HumanThigh,    ///< Tinted.
    HumanShin,     ///< Tinted.
    HumanBoot,     ///< Tinted.
    HorseBody,     ///< Tinted.
    HorseNeck,     ///< Tinted. Includes the head.
    HorseMane,     ///< Tinted.
    HorseUpperLeg, ///< Tinted.
    HorseLowerLeg, ///< Tinted.
    HorseTail,     ///< Tinted.
    Saddle,
    DeerBody, ///< Tinted.
    DeerNeck, ///< Tinted. Includes the head.
    Antlers,
    Rabbit,
    BirdBody,
    BirdWing,
    Barrel,
    Crate,
    WindmillBlades,
    Lantern,
    Flame,
    Satchel,
    Letter,
    RainDrop,
    Revolver, ///< Grip at the origin, barrel along -Z.
    Beam,     ///< Tinted. A wooden block 1 m each way, for scaling.
    Dynamite, ///< One bundle of sticks, along Y.
    Spark,    ///< Tinted. A short streak along Z.
    Bolt,     ///< Tinted. A block 1 m each way, for lightning.
    SnowFlake,
    SnowLump,
    HoofPrint, ///< Tinted. Flat, facing up.
    // The railway. Cars stand on the rails at y 0, with their middle at the origin.
    Engine,
    Tender,
    ExpressCar,
    Boxcar,
    FlatCar,     ///< With freight at the front.
    TrainWheels, ///< One axle, 1 m in radius.
    Track,       ///< 6 m of it.
    WaterTank,
    Count
};
inline constexpr std::size_t kModelParts = static_cast<std::size_t>(ModelPart::Count);

[[nodiscard]] MeshData BuildModelPart(ModelPart part);

/// Rigid placement that composes: parent * child.
struct Pose {
    Vec3 position{0.0F};
    Quat rotation{1.0F, 0.0F, 0.0F, 0.0F};

    friend Pose operator*(const Pose& parent, const Pose& child) {
        return {parent.position + (parent.rotation * child.position),
                parent.rotation * child.rotation};
    }
};

/// Collects this frame's moving parts, grouped by mesh.
class DrawList {
public:
    void Clear();
    void Add(ModelPart part, const Pose& pose, const Vec3& tint = Vec3{0.5F},
             const Vec3& scale = Vec3{1.0F}, bool glowing = false);
    [[nodiscard]] const std::vector<Instance>& Instances(ModelPart part) const {
        return instances_[static_cast<std::size_t>(part)];
    }

private:
    std::array<std::vector<Instance>, kModelParts> instances_;
};

} // namespace frontier
