#include "frontier/gameplay/tumble.h"

namespace frontier {

namespace {

struct PartShape {
    int parent;
    ShapeDesc shape;
    Vec3 center;
    float mass;
    float swing;
    float twist;
};

// In the order of HumanLimb.
constexpr std::array<PartShape, std::tuple_size_v<HumanLimbs>> kHuman{
    {{-1, SphereShape{0.13F}, {0.0F, 0.0F, 0.0F}, 14.0F, 0.0F, 0.0F},
     {0, CapsuleShape{0.14F, 0.12F}, {0.0F, 0.31F, 0.0F}, 26.0F, 0.55F, 0.35F},
     {1, SphereShape{0.115F}, {0.0F, 0.13F, 0.0F}, 5.0F, 0.60F, 0.60F},
     {1, CapsuleShape{0.050F, 0.090F}, {0.0F, -0.145F, 0.0F}, 3.0F, 1.40F, 0.80F},
     {3, CapsuleShape{0.045F, 0.110F}, {0.0F, -0.165F, 0.0F}, 2.5F, 1.10F, 0.60F},
     {0, CapsuleShape{0.075F, 0.140F}, {0.0F, -0.215F, 0.0F}, 9.0F, 0.95F, 0.35F},
     {5, CapsuleShape{0.060F, 0.170F}, {0.0F, -0.235F, 0.0F}, 5.0F, 0.90F, 0.20F},
     {1, CapsuleShape{0.050F, 0.090F}, {0.0F, -0.145F, 0.0F}, 3.0F, 1.40F, 0.80F},
     {7, CapsuleShape{0.045F, 0.110F}, {0.0F, -0.165F, 0.0F}, 2.5F, 1.10F, 0.60F},
     {0, CapsuleShape{0.075F, 0.140F}, {0.0F, -0.215F, 0.0F}, 9.0F, 0.95F, 0.35F},
     {9, CapsuleShape{0.060F, 0.170F}, {0.0F, -0.235F, 0.0F}, 5.0F, 0.90F, 0.20F}}};

constexpr PartShape kHorseUpperLeg{
    0, CapsuleShape{0.085F, 0.170F}, {0.0F, -0.26F, 0.0F}, 16.0F, 0.75F, 0.15F};
constexpr PartShape kHorseLowerLeg{
    0, CapsuleShape{0.050F, 0.210F}, {0.0F, -0.28F, 0.0F}, 9.0F, 0.90F, 0.15F};

Vec3 Scaled(const Vec3& v, float scale) {
    return v * scale;
}
ShapeDesc Scaled(const ShapeDesc& shape, float scale) {
    if (const auto* capsule = std::get_if<CapsuleShape>(&shape)) {
        return CapsuleShape{capsule->radius * scale, capsule->halfHeight * scale};
    }
    return SphereShape{std::get<SphereShape>(shape).radius * scale};
}

} // namespace

std::vector<RagdollPart> HumanParts(const HumanLimbs& limbs, float height, const Vec3& velocity) {
    std::vector<RagdollPart> parts;
    parts.reserve(limbs.size());
    for (std::size_t i = 0; i < limbs.size(); ++i) {
        const PartShape& part = kHuman[i];
        parts.push_back({.parent = part.parent,
                         .shape = Scaled(part.shape, height),
                         .joint = limbs[i].position,
                         .rotation = limbs[i].rotation,
                         .center = Scaled(part.center, height),
                         .mass = part.mass,
                         .swing = part.swing,
                         .twist = part.twist,
                         .velocity = velocity});
    }
    return parts;
}

std::vector<RagdollPart> HorseParts(const HorseLimbs& limbs, const Vec3& velocity) {
    std::vector<RagdollPart> parts;
    parts.reserve(limbs.size());
    const auto add = [&](std::size_t i, int parent, const PartShape& part) {
        parts.push_back({.parent = parent,
                         .shape = part.shape,
                         .joint = limbs[i].position,
                         .rotation = limbs[i].rotation,
                         .center = part.center,
                         .mass = part.mass,
                         .swing = part.swing,
                         .twist = part.twist,
                         .velocity = velocity});
    };
    add(0, -1, {-1, BoxShape{{0.27F, 0.29F, 0.74F}}, {0.0F, 0.02F, 0.0F}, 300.0F, 0.0F, 0.0F});
    add(1, 0, {0, BoxShape{{0.10F, 0.30F, 0.24F}}, {0.0F, 0.36F, -0.30F}, 45.0F, 0.55F, 0.25F});
    for (std::size_t leg = 0; leg < 4; ++leg) {
        const std::size_t upper = 2 + (leg * 2);
        add(upper, 0, kHorseUpperLeg);
        add(upper + 1, static_cast<int>(upper), kHorseLowerLeg);
    }
    return parts;
}

} // namespace frontier
