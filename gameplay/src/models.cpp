#include "frontier/gameplay/models.h"

#include "railway_models.h"

namespace frontier {

namespace {

constexpr Vec3 kNeutral{0.5F};
constexpr Vec3 kLeather{0.235F, 0.115F, 0.055F};
constexpr Vec3 kDarkLeather{0.110F, 0.060F, 0.035F};
constexpr Vec3 kWood{0.300F, 0.190F, 0.105F};
constexpr Vec3 kIron{0.090F, 0.085F, 0.080F};

/// Limb hanging from the origin to -length.
MeshData HangingLimb(float length, float top, float bottom, int sides = 7) {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    builder.Limb({0.0F, 0.0F, 0.0F}, {0.0F, -length, 0.0F}, top, bottom, sides);
    return builder.Take();
}

void Squash(MeshBuilder& builder, const Vec3& scale) {
    builder.SetTransform(glm::scale(Mat4(1.0F), scale));
}

MeshData HumanTorso(float grow) {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    Squash(builder, {1.0F, 1.0F, 0.62F});
    builder.Limb({0.0F, 0.04F, 0.0F}, {0.0F, 0.30F, 0.0F}, 0.165F + grow, 0.19F + grow, 9);
    if (grow <= 0.0F) {
        builder.Limb({0.0F, 0.30F, 0.0F}, {0.0F, 0.44F, 0.0F}, 0.19F, 0.17F, 9);
        builder.ResetTransform();
        builder.Limb({-0.15F, 0.46F, 0.0F}, {0.15F, 0.46F, 0.0F}, 0.075F, 0.075F, 7);
        builder.Limb({0.0F, 0.48F, 0.0F}, {0.0F, 0.60F, -0.01F}, 0.055F, 0.050F, 6);
    } else {
        builder.Limb({0.0F, 0.30F, 0.0F}, {0.0F, 0.43F, 0.0F}, 0.19F + grow, 0.165F + grow, 9);
    }
    return builder.Take();
}

MeshData HumanHead() {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    builder.Blob({0.0F, 0.12F, -0.01F}, {0.092F, 0.125F, 0.108F}, 0.02F, 3, 1);
    builder.Box({0.0F, 0.105F, -0.118F}, {0.024F, 0.045F, 0.035F});
    builder.SetColor(Vec3{0.06F});
    builder.Box({0.036F, 0.135F, -0.103F}, {0.020F, 0.014F, 0.018F});
    builder.Box({-0.036F, 0.135F, -0.103F}, {0.020F, 0.014F, 0.018F});
    return builder.Take();
}

MeshData HumanHair() {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    builder.Blob({0.0F, 0.155F, 0.022F}, {0.102F, 0.105F, 0.106F}, 0.05F, 8, 1);
    return builder.Take();
}

MeshData HumanHat() {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    Squash(builder, {1.0F, 1.0F, 1.12F});
    builder.Cylinder({0.0F, 0.195F, 0.0F}, 0.014F, 0.215F, 0.225F, 14);
    builder.Cylinder({0.0F, 0.205F, 0.0F}, 0.125F, 0.115F, 0.090F, 10);
    builder.SetColor(kNeutral * 0.35F);
    builder.Cylinder({0.0F, 0.207F, 0.0F}, 0.028F, 0.119F, 0.116F, 10);
    return builder.Take();
}

MeshData HumanBoot() {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    builder.Limb({0.0F, 0.17F, 0.0F}, {0.0F, 0.03F, 0.0F}, 0.068F, 0.058F, 7);
    builder.Box({0.0F, -0.025F, -0.055F}, {0.092F, 0.075F, 0.250F});
    return builder.Take();
}

MeshData HorseBody() {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    Squash(builder, {0.86F, 1.0F, 1.0F});
    builder.Limb({0.0F, 0.02F, -0.52F}, {0.0F, 0.0F, 0.02F}, 0.355F, 0.385F, 10);
    builder.Limb({0.0F, 0.0F, 0.02F}, {0.0F, 0.05F, 0.55F}, 0.385F, 0.370F, 10);
    return builder.Take();
}

MeshData HorseNeck() {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    Squash(builder, {0.72F, 1.0F, 1.0F});
    builder.Limb({0.0F, 0.0F, 0.05F}, {0.0F, 0.66F, -0.44F}, 0.275F, 0.165F, 8);
    builder.Limb({0.0F, 0.72F, -0.44F}, {0.0F, 0.46F, -0.86F}, 0.160F, 0.090F, 8);
    builder.ResetTransform();
    builder.Cylinder({0.065F, 0.84F, -0.42F}, 0.15F, 0.038F, 0.0F, 5);
    builder.Cylinder({-0.065F, 0.84F, -0.42F}, 0.15F, 0.038F, 0.0F, 5);
    builder.SetColor(Vec3{0.03F});
    builder.Box({0.112F, 0.71F, -0.55F}, {0.016F, 0.036F, 0.040F});
    builder.Box({-0.112F, 0.71F, -0.55F}, {0.016F, 0.036F, 0.040F});
    builder.SetColor(Vec3{0.16F});
    builder.Box({0.0F, 0.43F, -0.93F}, {0.115F, 0.090F, 0.060F});
    return builder.Take();
}

MeshData HorseMane() {
    MeshBuilder builder;
    builder.SetColor(kNeutral, 0.03F, 0.0F);
    for (int i = 0; i < 7; ++i) {
        const float t = static_cast<float>(i) / 6.0F;
        const Vec3 at = glm::mix(Vec3{0.0F, 0.20F, 0.21F}, Vec3{0.0F, 0.90F, -0.33F}, t);
        builder.Limb(at, at + Vec3{0.05F, -0.13F, 0.07F}, 0.062F, 0.020F, 5);
    }
    builder.Limb({0.0F, 0.90F, -0.42F}, {0.0F, 0.74F, -0.60F}, 0.050F, 0.018F, 5);
    return builder.Take();
}

MeshData HorseLowerLeg() {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    builder.Limb({0.0F, 0.0F, 0.0F}, {0.0F, -0.42F, 0.0F}, 0.068F, 0.046F, 7);
    builder.SetColor(Vec3{0.09F});
    builder.Cylinder({0.0F, -0.53F, -0.012F}, 0.11F, 0.075F, 0.054F, 8);
    return builder.Take();
}

MeshData HorseTail() {
    MeshBuilder builder;
    builder.SetColor(kNeutral, 0.0F, 0.05F);
    builder.Limb({0.0F, 0.0F, 0.0F}, {0.0F, -0.22F, 0.16F}, 0.055F, 0.075F, 6);
    builder.Limb({0.0F, -0.22F, 0.16F}, {0.0F, -0.78F, 0.18F}, 0.078F, 0.020F, 6);
    return builder.Take();
}

MeshData Saddle() {
    MeshBuilder builder;
    builder.SetColor({0.330F, 0.070F, 0.050F});
    builder.Box({0.0F, 0.375F, 0.02F}, {0.50F, 0.03F, 0.66F});
    builder.SetColor(kLeather);
    builder.Blob({0.0F, 0.415F, 0.02F}, {0.225F, 0.060F, 0.27F}, 0.0F, 1, 1);
    builder.Limb({-0.13F, 0.47F, 0.25F}, {0.13F, 0.47F, 0.25F}, 0.045F, 0.045F, 6);
    builder.Limb({0.0F, 0.42F, -0.21F}, {0.0F, 0.54F, -0.25F}, 0.030F, 0.036F, 6);
    for (const float side : {-1.0F, 1.0F}) {
        builder.Box({0.345F * side, 0.16F, 0.0F}, {0.022F, 0.46F, 0.26F});
        builder.Box({0.375F * side, -0.13F, -0.02F}, {0.10F, 0.035F, 0.13F});
        builder.Limb({0.28F * side, 0.26F, 0.42F}, {0.30F * side, 0.08F, 0.44F}, 0.095F, 0.11F, 6);
    }
    return builder.Take();
}

MeshData DeerBody() {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    Squash(builder, {0.80F, 1.0F, 1.0F});
    builder.Limb({0.0F, 0.0F, -0.32F}, {0.0F, 0.02F, 0.34F}, 0.205F, 0.215F, 8);
    builder.ResetTransform();
    builder.SetColor({0.85F, 0.80F, 0.72F});
    builder.Limb({0.0F, 0.08F, 0.55F}, {0.0F, -0.02F, 0.60F}, 0.052F, 0.040F, 5);
    return builder.Take();
}

MeshData DeerNeck() {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    builder.Limb({0.0F, 0.0F, 0.04F}, {0.0F, 0.44F, -0.22F}, 0.120F, 0.075F, 7);
    builder.Limb({0.0F, 0.50F, -0.22F}, {0.0F, 0.42F, -0.47F}, 0.085F, 0.042F, 7);
    for (const float side : {-1.0F, 1.0F}) {
        builder.Limb({0.05F * side, 0.55F, -0.18F}, {0.17F * side, 0.63F, -0.15F}, 0.028F, 0.012F,
                     5);
    }
    builder.SetColor(Vec3{0.03F});
    builder.Box({0.0F, 0.415F, -0.505F}, {0.040F, 0.035F, 0.030F});
    builder.Box({0.076F, 0.525F, -0.28F}, {0.014F, 0.026F, 0.026F});
    builder.Box({-0.076F, 0.525F, -0.28F}, {0.014F, 0.026F, 0.026F});
    return builder.Take();
}

MeshData Antlers() {
    MeshBuilder builder;
    builder.SetColor({0.420F, 0.330F, 0.220F});
    for (const float side : {-1.0F, 1.0F}) {
        const Vec3 root{0.045F * side, 0.57F, -0.20F};
        const Vec3 bend{0.22F * side, 0.86F, -0.08F};
        const Vec3 tip{0.20F * side, 1.12F, -0.26F};
        builder.Limb(root, bend, 0.018F, 0.015F, 5);
        builder.Limb(bend, tip, 0.015F, 0.007F, 5);
        builder.Limb(glm::mix(root, bend, 0.4F), Vec3{0.12F * side, 0.86F, -0.36F}, 0.013F, 0.006F,
                     5);
        builder.Limb(bend, Vec3{0.36F * side, 1.04F, -0.12F}, 0.013F, 0.006F, 5);
    }
    return builder.Take();
}

MeshData Rabbit() {
    MeshBuilder builder;
    builder.SetColor({0.270F, 0.205F, 0.140F});
    builder.Blob({0.0F, 0.12F, 0.03F}, {0.075F, 0.095F, 0.135F}, 0.03F, 2, 1);
    builder.Blob({0.0F, 0.21F, -0.11F}, {0.050F, 0.052F, 0.065F}, 0.02F, 4, 1);
    builder.Limb({0.022F, 0.25F, -0.09F}, {0.034F, 0.38F, -0.05F}, 0.016F, 0.011F, 5);
    builder.Limb({-0.022F, 0.25F, -0.09F}, {-0.034F, 0.38F, -0.05F}, 0.016F, 0.011F, 5);
    builder.SetColor({0.80F, 0.76F, 0.70F});
    builder.Blob({0.0F, 0.13F, 0.17F}, Vec3{0.036F}, 0.05F, 6, 0);
    return builder.Take();
}

MeshData Barrel() {
    MeshBuilder builder;
    builder.SetColor(kWood);
    builder.Cylinder({0.0F, -0.45F, 0.0F}, 0.45F, 0.26F, 0.33F, 11);
    builder.Cylinder({0.0F, 0.0F, 0.0F}, 0.45F, 0.33F, 0.26F, 11);
    builder.SetColor(kIron);
    builder.Cylinder({0.0F, -0.29F, 0.0F}, 0.05F, 0.300F, 0.307F, 11);
    builder.Cylinder({0.0F, 0.24F, 0.0F}, 0.05F, 0.307F, 0.300F, 11);
    return builder.Take();
}

MeshData Crate() {
    MeshBuilder builder;
    builder.SetColor(kWood * 1.15F);
    builder.Box({0.0F, 0.0F, 0.0F}, Vec3{0.74F});
    builder.SetColor(kWood * 0.75F);
    for (const float a : {-0.36F, 0.36F}) {
        for (const float b : {-0.36F, 0.36F}) {
            builder.Box({a, b, 0.0F}, {0.09F, 0.09F, 0.80F});
            builder.Box({a, 0.0F, b}, {0.09F, 0.80F, 0.09F});
            builder.Box({0.0F, a, b}, {0.80F, 0.09F, 0.09F});
        }
    }
    return builder.Take();
}

MeshData WindmillBlades() {
    MeshBuilder builder;
    builder.SetColor({0.380F, 0.360F, 0.330F});
    for (int i = 0; i < 12; ++i) {
        const float angle = glm::radians(30.0F * static_cast<float>(i));
        Mat4 transform = glm::rotate(Mat4(1.0F), angle, Vec3{0.0F, 0.0F, 1.0F});
        builder.SetTransform(glm::rotate(transform, 0.45F, Vec3{0.0F, 1.0F, 0.0F}));
        builder.Box({0.0F, 1.05F, 0.0F}, {0.34F, 1.30F, 0.02F});
    }
    builder.ResetTransform();
    builder.SetColor(kIron);
    builder.Blob({0.0F, 0.0F, 0.0F}, Vec3{0.16F}, 0.0F, 1, 1);
    return builder.Take();
}

/// A hollow in the snow. It is lit as its own steep sides would be, which also keeps new snow off.
MeshData Print() {
    MeshBuilder builder;
    builder.SetColor(kNeutral);
    builder.Cylinder({0.0F, 0.0F, 0.0F}, 0.012F, 0.105F, 0.095F, 8);
    MeshData mesh = builder.Take();
    for (Vertex& vertex : mesh.vertices) {
        vertex.normal = PackNormal({0.0F, 0.1F, 0.995F});
    }
    return mesh;
}

MeshData Simple(ModelPart part) {
    MeshBuilder builder;
    switch (part) {
    case ModelPart::BirdBody:
        builder.SetColor(Vec3{0.050F, 0.042F, 0.038F});
        builder.Limb({0.0F, 0.0F, -0.22F}, {0.0F, 0.0F, 0.18F}, 0.060F, 0.075F, 6);
        builder.Box({0.0F, 0.0F, 0.36F}, {0.16F, 0.015F, 0.22F});
        builder.SetColor({0.45F, 0.10F, 0.06F});
        builder.Blob({0.0F, 0.02F, -0.32F}, Vec3{0.045F, 0.045F, 0.07F}, 0.0F, 1, 0);
        break;
    case ModelPart::BirdWing: // Points along +X from the shoulder.
        builder.SetColor(Vec3{0.060F, 0.050F, 0.045F});
        builder.Box({0.32F, 0.0F, 0.0F}, {0.64F, 0.018F, 0.30F});
        builder.Box({0.80F, 0.0F, 0.04F}, {0.40F, 0.014F, 0.20F});
        break;
    case ModelPart::Lantern:
        builder.SetColor({0.95F, 0.62F, 0.25F});
        builder.Cylinder({0.0F, -0.10F, 0.0F}, 0.20F, 0.070F, 0.060F, 7);
        break;
    case ModelPart::Flame:
        builder.SetColor({1.0F, 0.42F, 0.08F}, 0.08F, 0.0F);
        builder.Cylinder({0.0F, 0.0F, 0.0F}, 0.75F, 0.20F, 0.0F, 6);
        builder.SetColor({1.0F, 0.72F, 0.25F}, 0.05F, 0.0F);
        builder.Cylinder({0.10F, 0.0F, 0.05F}, 0.48F, 0.13F, 0.0F, 5);
        builder.Cylinder({-0.09F, 0.0F, -0.06F}, 0.42F, 0.12F, 0.0F, 5);
        break;
    case ModelPart::Satchel:
        builder.SetColor(kLeather);
        builder.Box({0.0F, 0.16F, 0.0F}, {0.46F, 0.32F, 0.16F});
        builder.SetColor(kDarkLeather);
        builder.Box({0.0F, 0.25F, -0.015F}, {0.48F, 0.16F, 0.17F});
        builder.Limb({-0.20F, 0.32F, 0.0F}, {0.20F, 0.32F, 0.0F}, 0.022F, 0.022F, 5);
        break;
    case ModelPart::Letter:
        builder.SetColor({0.80F, 0.72F, 0.55F});
        builder.Box({0.0F, 0.02F, 0.0F}, {0.26F, 0.02F, 0.17F});
        builder.SetColor({0.45F, 0.04F, 0.03F});
        builder.Box({0.0F, 0.033F, 0.0F}, {0.045F, 0.012F, 0.045F});
        break;
    case ModelPart::RainDrop:
        builder.SetColor({0.46F, 0.50F, 0.55F});
        builder.Box({0.0F, 0.0F, 0.0F}, {0.006F, 0.55F, 0.006F});
        break;
    case ModelPart::Bolt:
        builder.SetColor({6.0F, 6.6F, 8.0F});
        builder.Box({0.0F, 0.0F, 0.0F}, {1.0F, 1.0F, 1.0F});
        break;
    case ModelPart::SnowFlake:
        builder.SetColor({0.90F, 0.94F, 1.0F});
        builder.Limb({0.0F, -0.022F, 0.0F}, {0.0F, 0.022F, 0.0F}, 0.010F, 0.010F, 5);
        break;
    case ModelPart::SnowLump:
        builder.SetColor({0.78F, 0.81F, 0.86F});
        builder.Blob({0.0F, 0.0F, 0.0F}, Vec3{0.5F}, 0.22F, 5, 1);
        break;
    case ModelPart::Revolver:
        builder.SetColor({0.090F, 0.088F, 0.092F});
        builder.Limb({0.0F, 0.055F, -0.05F}, {0.0F, 0.055F, -0.27F}, 0.013F, 0.011F, 8);
        builder.Limb({0.0F, 0.048F, 0.02F}, {0.0F, 0.048F, -0.055F}, 0.025F, 0.025F, 8);
        builder.Box({0.0F, 0.030F, -0.015F}, {0.022F, 0.050F, 0.100F});
        builder.Box({0.0F, 0.074F, -0.262F}, {0.005F, 0.014F, 0.010F});
        builder.Box({0.0F, 0.085F, 0.040F}, {0.010F, 0.030F, 0.014F});
        builder.SetColor({0.230F, 0.120F, 0.060F});
        builder.Limb({0.0F, 0.030F, 0.035F}, {0.0F, -0.065F, 0.065F}, 0.016F, 0.021F, 6);
        break;
    case ModelPart::Beam:
        builder.SetColor(kNeutral);
        builder.Box({0.0F, 0.0F, 0.0F}, Vec3{1.0F});
        break;
    case ModelPart::Dynamite:
        builder.SetColor({0.420F, 0.055F, 0.035F});
        for (const float x : {-0.022F, 0.022F}) {
            for (const float z : {-0.022F, 0.022F}) {
                builder.Cylinder({x, -0.11F, z}, 0.22F, 0.020F, 0.020F, 7);
            }
        }
        builder.SetColor({0.300F, 0.250F, 0.170F});
        builder.Cylinder({0.0F, -0.015F, 0.0F}, 0.03F, 0.052F, 0.052F, 9);
        builder.Limb({0.0F, 0.11F, 0.0F}, {0.03F, 0.19F, 0.0F}, 0.005F, 0.004F, 4);
        break;
    case ModelPart::Spark:
        builder.SetColor(kNeutral);
        builder.Box({0.0F, 0.0F, 0.0F}, {0.018F, 0.018F, 0.50F});
        break;
    default: break;
    }
    return builder.Take();
}

} // namespace

namespace {

SurfaceKind SurfaceOf(ModelPart part) {
    switch (part) {
    case ModelPart::HumanTorso:
    case ModelPart::HumanVest:
    case ModelPart::HumanSkirt:
    case ModelPart::HumanHat:
    case ModelPart::HumanUpperArm:
    case ModelPart::HumanForearm:
    case ModelPart::HumanThigh:
    case ModelPart::HumanShin: return SurfaceKind::Cloth;
    case ModelPart::HumanHair:
    case ModelPart::HorseBody:
    case ModelPart::HorseNeck:
    case ModelPart::HorseMane:
    case ModelPart::HorseUpperLeg:
    case ModelPart::HorseLowerLeg:
    case ModelPart::HorseTail:
    case ModelPart::DeerBody:
    case ModelPart::DeerNeck:
    case ModelPart::Rabbit: return SurfaceKind::Hide;
    case ModelPart::Barrel:
    case ModelPart::Crate:
    case ModelPart::Beam: return SurfaceKind::Wood;
    default: return SurfaceKind::Plain;
    }
}

MeshData Shape(ModelPart part) {
    switch (part) {
    case ModelPart::HumanTorso: return HumanTorso(0.0F);
    case ModelPart::HumanVest: return HumanTorso(0.018F);
    case ModelPart::HumanSkirt: {
        MeshBuilder builder;
        builder.SetColor(kNeutral);
        builder.Cylinder({0.0F, -0.80F, 0.0F}, 0.90F, 0.36F, 0.15F, 11);
        return builder.Take();
    }
    case ModelPart::HumanHead: return HumanHead();
    case ModelPart::HumanHair: return HumanHair();
    case ModelPart::HumanHat: return HumanHat();
    case ModelPart::HumanUpperArm: return HangingLimb(0.28F, 0.062F, 0.050F);
    case ModelPart::HumanForearm: return HangingLimb(0.23F, 0.050F, 0.038F);
    case ModelPart::HumanHand: return HangingLimb(0.07F, 0.040F, 0.035F, 6);
    case ModelPart::HumanThigh: return HangingLimb(0.43F, 0.098F, 0.068F, 8);
    case ModelPart::HumanShin: return HangingLimb(0.32F, 0.066F, 0.056F);
    case ModelPart::HumanBoot: return HumanBoot();
    case ModelPart::HorseBody: return HorseBody();
    case ModelPart::HorseNeck: return HorseNeck();
    case ModelPart::HorseMane: return HorseMane();
    case ModelPart::HorseUpperLeg: return HangingLimb(0.52F, 0.150F, 0.075F, 8);
    case ModelPart::HorseLowerLeg: return HorseLowerLeg();
    case ModelPart::HorseTail: return HorseTail();
    case ModelPart::Saddle: return Saddle();
    case ModelPart::DeerBody: return DeerBody();
    case ModelPart::DeerNeck: return DeerNeck();
    case ModelPart::Antlers: return Antlers();
    case ModelPart::Rabbit: return Rabbit();
    case ModelPart::Barrel: return Barrel();
    case ModelPart::Crate: return Crate();
    case ModelPart::WindmillBlades: return WindmillBlades();
    case ModelPart::HoofPrint: return Print();
    default: return Simple(part);
    }
}

} // namespace

MeshData BuildModelPart(ModelPart part) {
    const bool railway = part >= ModelPart::Engine && part <= ModelPart::WaterTank;
    MeshData mesh = railway ? BuildRailwayPart(part) : Shape(part);
    if (!railway) { // Those are made of several materials.
        SetSurface(mesh, SurfaceOf(part));
    }
    SmoothNormals(mesh);
    return mesh;
}

void DrawList::Clear() {
    for (std::vector<Instance>& list : instances_) {
        list.clear();
    }
}

void DrawList::Add(ModelPart part, const Pose& pose, const Vec3& tint, const Vec3& scale,
                   bool glowing) {
    Instance instance;
    instance.position = pose.position;
    instance.scale = scale;
    instance.SetRotation(pose.rotation);
    instance.tint = PackColor(tint, glowing ? 0.75F : 1.0F);
    instances_[static_cast<std::size_t>(part)].push_back(instance);
}

} // namespace frontier
