#pragma once

#include "frontier/gameplay/rigs.h"
#include "frontier/graphics/mesh.h"
#include "frontier/graphics/skeleton.h"

#include <optional>
#include <vector>

namespace frontier {

/// A person to draw this frame.
struct HumanDraw {
    Pose root;
    HumanLook look;
    HumanMotion motion;
    std::optional<HumanLimbs> limbs{}; ///< In the world. When set, it replaces root and motion.
};

/// A horse to draw this frame.
struct HorseDraw {
    Pose root;
    Vec3 coat{0.215F, 0.105F, 0.055F};
    AnimalMotion motion;
    std::optional<HorseLimbs> limbs{}; ///< In the world. When set, it replaces root and motion.
};

/// A plain jointed figure made in code. It exercises skeletons, skinning and blending of movements
/// in the running game, and stands in for people when the `figures` setting is on.
class Figure {
public:
    Figure();

    [[nodiscard]] const MeshData& Mesh() const noexcept { return mesh_; }
    [[nodiscard]] const std::vector<SkinVertex>& Skin() const noexcept { return skin_; }
    [[nodiscard]] const Skeleton& Bones() const noexcept { return skeleton_; }

    /// Appends the joint matrices for a motion, blended from the figure's movements.
    void Animate(const HumanMotion& motion, std::vector<JointMatrix>& matrices) const;

private:
    enum Movement : std::uint8_t { Idle, Talk, Walk, Run, Jump, Swim, Ride, kMovements };
    struct Ring {
        Vec3 center;
        float radius;
        int joint;
        int next{0};       ///< Shares the ring with `joint`.
        float share{0.0F}; ///< How much `next` counts.
    };

    void BuildSkeleton();
    void BuildMovements();
    void BuildMesh();
    /// A closed tube through the rings.
    void AddTube(const std::vector<Ring>& rings, const Vec3& color);

    Skeleton skeleton_;
    std::array<Clip, kMovements> clips_;
    MeshData mesh_;
    std::vector<SkinVertex> skin_;
};

/// The end of the barrel for a person drawn as a jointed figure.
[[nodiscard]] Vec3 MuzzleOf(const HumanDraw& person);

} // namespace frontier
