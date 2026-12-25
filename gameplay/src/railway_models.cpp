// Meshes of the railway: the engine, its cars, the track and the water tank.

#include "railway_models.h"

#include <numbers>

namespace frontier {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr Vec3 kIron{0.050F, 0.050F, 0.054F};
constexpr Vec3 kDarkIron{0.026F, 0.026F, 0.029F};
constexpr Vec3 kBrass{0.560F, 0.370F, 0.120F};
constexpr Vec3 kRed{0.300F, 0.050F, 0.035F};
constexpr Vec3 kGreen{0.070F, 0.120F, 0.085F};
constexpr Vec3 kPlank{0.270F, 0.180F, 0.110F};
constexpr Vec3 kGrey{0.330F, 0.300F, 0.260F};
constexpr Vec3 kCoal{0.020F, 0.020F, 0.022F};

void Material(MeshBuilder& builder, const Vec3& color, SurfaceKind kind = SurfaceKind::Plain) {
    builder.SetColor(color);
    builder.SetSurface(kind);
}

/// A drum that lies along z, from its back end forwards.
void Drum(MeshBuilder& builder, const Vec3& back, float length, float backRadius, float frontRadius,
          int sides = 18) {
    builder.SetTransform(glm::translate(Mat4(1.0F), back) *
                         glm::rotate(Mat4(1.0F), -kPi * 0.5F, Vec3{1.0F, 0.0F, 0.0F}));
    builder.Cylinder({0.0F, 0.0F, 0.0F}, length, backRadius, frontRadius, sides);
    builder.ResetTransform();
}

/// The iron frame, the buffers and the couplings that every car has.
void Underframe(MeshBuilder& builder, float half, float width) {
    Material(builder, kDarkIron);
    for (const float side : {-1.0F, 1.0F}) {
        builder.Box({side * width * 0.32F, 0.74F, 0.0F}, {0.14F, 0.24F, (half * 2.0F) - 0.1F});
        for (const float end : {-1.0F, 1.0F}) {
            const float bogie = end * (half - 1.5F);
            builder.Box({side * 0.98F, 0.46F, bogie}, {0.10F, 0.20F, 1.7F});
        }
    }
    for (const float end : {-1.0F, 1.0F}) {
        builder.Box({0.0F, 0.72F, end * (half + 0.18F)}, {0.20F, 0.16F, 0.46F});
    }
}

MeshData Engine() {
    MeshBuilder builder;
    Material(builder, kDarkIron);
    for (const float side : {-1.0F, 1.0F}) {
        builder.Box({side * 0.52F, 0.92F, -0.2F}, {0.16F, 0.30F, 8.2F});
        builder.Box({side * 1.12F, 1.42F, -1.0F}, {0.62F, 0.06F, 4.6F});  // Running boards.
        builder.Box({side * 1.02F, 0.78F, -2.9F}, {0.46F, 0.46F, 0.95F}); // Cylinders.
    }
    Material(builder, kIron);
    Drum(builder, {0.0F, 2.05F, 1.5F}, 5.0F, 0.80F, 0.76F);
    Drum(builder, {0.0F, 2.05F, -3.5F}, 0.75F, 0.80F, 0.80F);
    Material(builder, kDarkIron);
    Drum(builder, {0.0F, 2.05F, -4.25F}, 0.07F, 0.70F, 0.62F);
    Material(builder, kBrass);
    for (const float z : {1.2F, -0.2F, -1.6F, -3.0F}) {
        Drum(builder, {0.0F, 2.05F, z}, 0.06F, 0.825F, 0.825F);
    }
    Drum(builder, {0.0F, 2.05F, -4.32F}, 0.05F, 0.10F, 0.08F, 10);
    builder.Cylinder({0.0F, 2.72F, -0.5F}, 0.62F, 0.34F, 0.30F, 14);
    builder.Blob({0.0F, 3.34F, -0.5F}, {0.30F, 0.16F, 0.30F}, 0.0F, 1, 2);
    builder.Cylinder({0.0F, 2.75F, -2.3F}, 0.30F, 0.16F, 0.20F, 12); // The bell.
    Material(builder, kIron);
    builder.Cylinder({0.0F, 2.72F, -1.4F}, 0.44F, 0.28F, 0.24F, 12);
    // A chimney that keeps the sparks in, more or less.
    builder.Cylinder({0.0F, 2.75F, -3.4F}, 0.72F, 0.20F, 0.24F, 14);
    builder.Cylinder({0.0F, 3.47F, -3.4F}, 0.48F, 0.24F, 0.52F, 16);
    builder.Cylinder({0.0F, 3.95F, -3.4F}, 0.24F, 0.52F, 0.36F, 16);
    // The lamp and the pilot.
    builder.Box({0.0F, 3.12F, -4.0F}, {0.46F, 0.52F, 0.42F});
    Material(builder, {0.780F, 0.720F, 0.520F});
    Drum(builder, {0.0F, 3.12F, -4.21F}, 0.03F, 0.17F, 0.17F, 14);
    Material(builder, kRed, SurfaceKind::Wood);
    builder.Box({0.0F, 1.02F, -4.25F}, {2.5F, 0.30F, 0.22F});
    for (int i = -4; i <= 4; ++i) {
        const auto x = static_cast<float>(i);
        const float reach = 0.85F - (0.13F * std::abs(x));
        builder.Limb({x * 0.25F, 0.88F, -4.32F}, {x * 0.27F, 0.16F, -4.32F - reach}, 0.045F, 0.04F,
                     5);
    }
    // The cab.
    Material(builder, kPlank, SurfaceKind::Wood);
    builder.Box({0.0F, 1.18F, 3.1F}, {2.9F, 0.14F, 3.5F});
    Material(builder, kRed, SurfaceKind::Wood);
    for (const float side : {-1.0F, 1.0F}) {
        builder.Box({side * 1.40F, 1.75F, 2.55F}, {0.10F, 1.0F, 2.1F});
        builder.Box({side * 1.40F, 3.45F, 2.4F}, {0.10F, 0.30F, 2.4F});
        for (const float z : {1.45F, 3.5F}) {
            builder.Box({side * 1.40F, 2.75F, z}, {0.10F, 1.3F, 0.14F});
        }
        builder.Box({side * 1.13F, 2.3F, 1.4F}, {0.55F, 2.6F, 0.10F});
    }
    Material(builder, kDarkIron);
    builder.Box({0.0F, 3.66F, 2.4F}, {3.2F, 0.10F, 2.7F});
    Drum(builder, {0.0F, 2.05F, 1.62F}, 0.10F, 0.78F, 0.78F);
    Material(builder, kBrass);
    for (const float x : {-0.35F, 0.0F, 0.35F}) {
        Drum(builder, {x, 2.55F, 1.70F}, 0.06F, 0.10F, 0.10F, 10);
    }
    // The brake: a long lever with a red grip.
    Material(builder, kIron);
    builder.Limb({0.78F, 1.25F, 2.5F}, {0.78F, 2.25F, 2.95F}, 0.035F, 0.03F, 6);
    Material(builder, {0.700F, 0.060F, 0.040F});
    builder.Limb({0.78F, 2.22F, 2.94F}, {0.78F, 2.44F, 3.04F}, 0.05F, 0.05F, 7);
    return builder.Take();
}

MeshData Tender() {
    MeshBuilder builder;
    Underframe(builder, 2.7F, 2.6F);
    Material(builder, kRed, SurfaceKind::Wood);
    builder.Box({0.0F, 1.40F, 0.0F}, {2.70F, 1.10F, 5.3F});
    Material(builder, kBrass);
    builder.Box({0.0F, 1.93F, 0.0F}, {2.76F, 0.06F, 5.36F});
    Material(builder, kIron);
    builder.Box({0.0F, 2.02F, 3.0F}, {1.6F, 0.06F, 0.76F});
    Material(builder, kCoal, SurfaceKind::Stone);
    builder.Box({0.0F, 1.98F, 0.0F}, {2.5F, 0.08F, 5.0F});
    for (int i = 0; i < 26; ++i) {
        const int row = i / 5;
        const float x = 1.0F - (0.4F * static_cast<float>(i % 6));
        const float z = 2.2F - (0.88F * static_cast<float>(row));
        const float size = 0.16F + (0.03F * static_cast<float>((i * 7) % 5));
        builder.Blob({x, 2.0F, z}, {size, size * 0.5F, size * 1.1F}, 0.3F,
                     static_cast<std::uint64_t>(i) + 40U);
    }
    return builder.Take();
}

/// A closed car. Boards run upright, as they do on real ones.
MeshData Covered(float length, const Vec3& paint, bool express) {
    MeshBuilder builder;
    const float half = length * 0.5F;
    Underframe(builder, half, 2.9F);
    const auto boards = static_cast<int>(length / 0.24F);
    const float width = length / static_cast<float>(boards);
    for (int i = 0; i < boards; ++i) {
        const float z = -half + ((static_cast<float>(i) + 0.5F) * width);
        const float shade = 0.88F + (0.08F * static_cast<float>((i * 5) % 4));
        Material(builder, paint * shade, SurfaceKind::Wood);
        for (const float side : {-1.0F, 1.0F}) {
            builder.Box({side * 1.42F, 2.15F, z}, {0.06F, 2.55F, width - 0.012F});
        }
    }
    Material(builder, paint * 0.9F, SurfaceKind::Wood);
    for (const float end : {-1.0F, 1.0F}) {
        builder.Box({0.0F, 2.15F, end * (half - 0.04F)}, {2.8F, 2.55F, 0.07F});
        for (const float side : {-1.0F, 1.0F}) {
            builder.Box({side * 1.45F, 2.15F, end * (half - 0.08F)}, {0.10F, 2.6F, 0.16F});
        }
    }
    builder.Box({0.0F, 0.92F, 0.0F}, {2.95F, 0.14F, length});
    // The roof is flat enough to walk on, with a board along the middle for just that.
    Material(builder, kGrey * 0.55F, SurfaceKind::Wood);
    builder.Box({0.0F, 3.50F, 0.0F}, {3.10F, 0.12F, length + 0.2F});
    Material(builder, kPlank, SurfaceKind::Wood);
    for (const float side : {-0.24F, 0.24F}) {
        builder.Box({side, 3.58F, 0.0F}, {0.42F, 0.05F, length + 0.3F});
    }
    for (const float side : {-1.0F, 1.0F}) {
        if (express) {
            Material(builder, kBrass);
            builder.Box({side * 1.47F, 3.20F, 0.0F}, {0.04F, 0.08F, length - 0.4F});
            builder.Box({side * 1.47F, 1.30F, 0.0F}, {0.04F, 0.06F, length - 0.4F});
            for (const float z : {-4.2F, -2.5F, 2.5F, 4.2F}) {
                Material(builder, kPlank * 0.6F, SurfaceKind::Wood);
                builder.Box({side * 1.46F, 2.45F, z}, {0.05F, 1.0F, 0.80F});
                Material(builder, {0.050F, 0.060F, 0.070F}, SurfaceKind::Glass);
                builder.Box({side * 1.48F, 2.45F, z}, {0.05F, 0.84F, 0.64F});
            }
        }
        Material(builder, paint * 0.62F, SurfaceKind::Wood);
        builder.Box({side * 1.48F, 2.05F, 0.0F}, {0.07F, 2.2F, 1.9F});
        Material(builder, kDarkIron);
        builder.Box({side * 1.50F, 3.20F, 0.6F}, {0.07F, 0.09F, 3.6F});
        // A ladder at the back.
        for (int rung = 0; rung < 6; ++rung) {
            builder.Box({side * 1.53F, 1.15F + (0.42F * static_cast<float>(rung)), half - 0.55F},
                        {0.05F, 0.04F, 0.46F});
        }
    }
    return builder.Take();
}

MeshData FlatCar() {
    MeshBuilder builder;
    constexpr float kHalf = 5.2F;
    Underframe(builder, kHalf, 3.0F);
    for (int i = 0; i < 26; ++i) {
        const float z = -kHalf + ((static_cast<float>(i) + 0.5F) * kHalf / 13.0F);
        Material(builder, kPlank * (0.82F + (0.09F * static_cast<float>((i * 3) % 4))),
                 SurfaceKind::Wood);
        builder.Box({0.0F, 1.17F, z}, {3.0F, 0.15F, (kHalf / 13.0F) - 0.015F});
    }
    // The freight: crates with iron bands, in two steps.
    const auto crate = [&](const Vec3& at, const Vec3& size, float shade) {
        Material(builder, kPlank * shade, SurfaceKind::Wood);
        builder.Box(at, size);
        Material(builder, kDarkIron);
        for (const float side : {-0.32F, 0.32F}) {
            builder.Box(at + Vec3{side * size.x, 0.0F, 0.0F},
                        {0.06F, size.y + 0.012F, size.z + 0.012F});
        }
    };
    // As wide as the car, so that nobody has to squeeze past.
    for (const float x : {-0.98F, 0.0F, 0.98F}) {
        crate({x, 1.65F, -kHalf + 0.72F}, {0.95F, 0.79F, 1.26F}, 1.15F);
        crate({x, 2.45F, -kHalf + 0.72F}, {0.95F, 0.79F, 1.26F}, 1.05F - (0.2F * x));
        crate({x, 1.65F, -kHalf + 2.02F}, {0.95F, 0.79F, 1.26F}, 1.05F + (0.25F * x));
    }
    // Boards over the gap to the roof in front, and an iron plate over the one behind.
    for (const float x : {-0.54F, 0.0F, 0.54F}) {
        Material(builder, kPlank * (1.0F + (0.3F * x)), SurfaceKind::Wood);
        builder.Box({x, 2.83F, -kHalf - 0.05F}, {0.50F, 0.06F, 1.32F});
    }
    Material(builder, kIron);
    builder.Box({0.0F, 1.21F, kHalf + 0.33F}, {1.6F, 0.07F, 0.76F});
    return builder.Take();
}

MeshData Wheels() {
    MeshBuilder builder;
    Material(builder, kDarkIron);
    const auto disc = [&](float x, float width, float radius, int sides) {
        builder.SetTransform(glm::translate(Mat4(1.0F), Vec3{x, 0.0F, 0.0F}) *
                             glm::rotate(Mat4(1.0F), -kPi * 0.5F, Vec3{0.0F, 0.0F, 1.0F}));
        builder.Cylinder({0.0F, -width * 0.5F, 0.0F}, width, radius, radius, sides);
        builder.ResetTransform();
    };
    disc(0.0F, 1.5F, 0.10F, 8);
    for (const float side : {-1.0F, 1.0F}) {
        disc(side * 0.76F, 0.11F, 1.0F, 22);
        disc(side * 0.70F, 0.03F, 1.07F, 22);
        Material(builder, kRed);
        for (int spoke = 0; spoke < 6; ++spoke) {
            const float turn = static_cast<float>(spoke) * kPi / 6.0F;
            builder.SetTransform(glm::translate(Mat4(1.0F), Vec3{side * 0.822F, 0.0F, 0.0F}) *
                                 glm::rotate(Mat4(1.0F), turn, Vec3{1.0F, 0.0F, 0.0F}));
            builder.Box({0.0F, 0.0F, 0.0F}, {0.02F, 1.66F, 0.10F});
            builder.ResetTransform();
        }
        Material(builder, kIron);
        disc(side * 0.83F, 0.06F, 0.20F, 12);
        Material(builder, kDarkIron);
    }
    return builder.Take();
}

MeshData Track() {
    MeshBuilder builder;
    for (int i = 0; i < 9; ++i) {
        const float z = -3.0F + ((static_cast<float>(i) + 0.5F) * 6.0F / 9.0F);
        Material(builder, kPlank * (0.42F + (0.06F * static_cast<float>((i * 5) % 4))),
                 SurfaceKind::Wood);
        builder.Box({0.02F * static_cast<float>((i % 3) - 1), -0.20F, z}, {2.45F, 0.16F, 0.24F});
    }
    Material(builder, {0.200F, 0.165F, 0.145F});
    for (const float side : {-0.76F, 0.76F}) {
        builder.Box({side, -0.06F, 0.0F}, {0.075F, 0.12F, 6.03F});
        builder.Box({side, -0.11F, 0.0F}, {0.16F, 0.03F, 6.03F});
    }
    return builder.Take();
}

MeshData WaterTank() {
    MeshBuilder builder;
    Material(builder, kPlank * 0.7F, SurfaceKind::Wood);
    for (const float x : {-1.0F, 1.0F}) {
        for (const float z : {-1.0F, 1.0F}) {
            builder.Limb({x * 1.15F, -0.4F, z * 1.15F}, {x * 0.95F, 4.0F, z * 0.95F}, 0.13F, 0.12F,
                         6);
        }
        builder.Limb({x * 1.10F, 0.6F, -1.1F}, {x * 0.98F, 3.6F, 1.0F}, 0.06F, 0.06F, 5);
        builder.Limb({-1.1F, 0.6F, x * 1.10F}, {1.0F, 3.6F, x * 0.98F}, 0.06F, 0.06F, 5);
    }
    builder.Box({0.0F, 4.0F, 0.0F}, {3.0F, 0.16F, 3.0F});
    Material(builder, kPlank * 0.95F, SurfaceKind::Wood);
    builder.Cylinder({0.0F, 4.08F, 0.0F}, 2.3F, 1.52F, 1.42F, 20);
    Material(builder, kDarkIron);
    for (const float y : {4.3F, 5.0F, 5.7F, 6.2F}) {
        const float radius = 1.55F - ((y - 4.08F) * 0.0435F);
        builder.Cylinder({0.0F, y, 0.0F}, 0.07F, radius, radius, 20);
    }
    Material(builder, kGrey * 0.6F, SurfaceKind::Shingle);
    builder.Cylinder({0.0F, 6.38F, 0.0F}, 0.9F, 1.72F, 0.0F, 20);
    // The spout, over the track.
    Material(builder, kIron);
    builder.Limb({-1.4F, 4.5F, 0.0F}, {-3.0F, 4.45F, 0.0F}, 0.13F, 0.11F, 9);
    builder.Limb({-3.0F, 4.45F, 0.0F}, {-3.15F, 4.05F, 0.0F}, 0.11F, 0.13F, 9);
    return builder.Take();
}

} // namespace

MeshData BuildRailwayPart(ModelPart part) {
    switch (part) {
    case ModelPart::Engine: return Engine();
    case ModelPart::Tender: return Tender();
    case ModelPart::ExpressCar: return Covered(12.0F, kGreen, true);
    case ModelPart::Boxcar: return Covered(11.0F, {0.250F, 0.095F, 0.060F}, false);
    case ModelPart::FlatCar: return FlatCar();
    case ModelPart::TrainWheels: return Wheels();
    case ModelPart::Track: return Track();
    default: return WaterTank();
    }
}

} // namespace frontier
