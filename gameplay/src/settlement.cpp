#include "frontier/gameplay/settlement.h"

#include "frontier/gameplay/train.h"

#include "frontier/gameplay/models.h"

#include <array>
#include <cmath>
#include <numbers>

namespace frontier {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kFront = 13.0F; ///< Distance from the middle of the street to the house fronts.
constexpr Vec3 kPlank{0.300F, 0.215F, 0.140F};
constexpr Vec3 kDarkWood{0.145F, 0.090F, 0.055F};
constexpr Vec3 kShingle{0.160F, 0.130F, 0.110F};
constexpr Vec3 kStone{0.310F, 0.285F, 0.250F};
constexpr Vec3 kCanvas{0.560F, 0.500F, 0.390F};
constexpr Vec3 kIron{0.085F, 0.080F, 0.078F};
constexpr Vec3 kHay{0.480F, 0.360F, 0.130F};

/// Sets the colour, and the kind of surface that goes with it. Most of the town is wood.
void Paint(MeshBuilder& mesh, const Vec3& color) {
    mesh.SetColor(color);
    // Shades of one material keep its hue, so compare colours at equal brightness.
    const auto like = [&](const Vec3& material) {
        return glm::distance(glm::normalize(color), glm::normalize(material)) < 0.004F;
    };
    mesh.SetSurface(like(kShingle)                ? SurfaceKind::Shingle
                    : like(kStone)                ? SurfaceKind::Stone
                    : like(kCanvas) || like(kHay) ? SurfaceKind::Cloth
                    : like(kIron)                 ? SurfaceKind::Plain
                                                  : SurfaceKind::Wood);
}

/// Adds matching geometry and colliders in the local space of one structure. Local -Z faces the
/// street.
class Builder {
public:
    Builder(MeshBuilder& mesh, MeshBuilder& windows, std::vector<PlacedShape>& colliders,
            const Pose& frame)
        : mesh_(mesh), windows_(windows), colliders_(colliders), frame_(frame) {
        const Mat4 transform =
            glm::translate(Mat4(1.0F), frame.position) * glm::mat4_cast(frame.rotation);
        mesh_.SetTransform(transform);
        windows_.SetTransform(transform);
    }
    ~Builder() {
        mesh_.ResetTransform();
        windows_.ResetTransform();
    }
    Builder(const Builder&) = delete;
    Builder& operator=(const Builder&) = delete;

    [[nodiscard]] Vec3 World(const Vec3& local) const { return (frame_ * Pose{local}).position; }
    void Block(const Vec3& center, const Vec3& size, const Vec3& color) {
        Paint(mesh_, color);
        mesh_.Box(center, size);
    }
    void Solid(const Vec3& center, const Vec3& size, const Vec3& color) {
        Block(center, size, color);
        Collide(center, size);
    }
    void Collide(const Vec3& center, const Vec3& size) {
        const Pose pose = frame_ * Pose{center};
        colliders_.push_back({BoxShape{size * 0.5F}, pose.position, pose.rotation});
    }
    void Post(const Vec3& base, float height, float radius, const Vec3& color, bool solid = true) {
        Paint(mesh_, color);
        mesh_.Cylinder(base, height, radius, radius * 0.9F, 6);
        if (solid) {
            const Pose pose = frame_ * Pose{base + Vec3{0.0F, height * 0.5F, 0.0F}};
            colliders_.push_back(
                {CylinderShape{radius, height * 0.5F}, pose.position, pose.rotation});
        }
    }
    void Window(const Vec3& center, float width, float height) {
        Block(center, {width + 0.24F, height + 0.24F, 0.10F}, kDarkWood);
        windows_.SetColor({0.62F, 0.50F, 0.30F});
        windows_.Box(center - Vec3{0.0F, 0.0F, 0.04F}, {width, height, 0.06F});
        Block(center - Vec3{0.0F, 0.0F, 0.075F}, {0.05F, height, 0.03F}, kDarkWood);
        Block(center - Vec3{0.0F, 0.0F, 0.075F}, {width, 0.05F, 0.03F}, kDarkWood);
    }
    void Door(const Vec3& foot, float width = 1.05F, float height = 2.1F) {
        const Vec3 center = foot + Vec3{0.0F, height * 0.5F, 0.0F};
        Block(center, {width + 0.26F, height + 0.13F, 0.10F}, kDarkWood);
        Block(center - Vec3{0.0F, 0.0F, 0.05F}, {width, height, 0.06F}, kDarkWood * 1.7F);
        Block(center + Vec3{width * 0.36F, 0.0F, -0.10F}, Vec3{0.07F}, {0.45F, 0.33F, 0.12F});
    }
    /// Gable roof with its ridge running from front to back.
    void Gable(const Vec3& eaves, float width, float depth, float rise, const Vec3& color) {
        const float half = (width * 0.5F) + 0.35F;
        const Vec3 fl = eaves + Vec3{-half, 0.0F, -0.35F};
        const Vec3 fr = eaves + Vec3{half, 0.0F, -0.35F};
        const Vec3 ft = eaves + Vec3{0.0F, rise, -0.35F};
        const Vec3 back{0.0F, 0.0F, depth + 0.70F};
        Paint(mesh_, color);
        mesh_.Quad(fl, fl + back, ft + back, ft);
        mesh_.Quad(ft, ft + back, fr + back, fr);
        mesh_.Quad(fl, fr, fr + back, fl + back);
        Paint(mesh_, kPlank * 0.9F);
        mesh_.Triangle(ft, fr, fl);
        mesh_.Triangle(ft + back, fl + back, fr + back);
        Collide(eaves + Vec3{0.0F, rise * 0.3F, depth * 0.5F}, {width * 0.7F, rise * 0.6F, depth});
    }

private:
    MeshBuilder& mesh_;
    MeshBuilder& windows_;
    std::vector<PlacedShape>& colliders_;
    Pose frame_;
};

struct House {
    float x;
    bool north;
    float width;
    float depth;
    float height;
    Vec3 paint;
    bool falseFront;
};

constexpr std::array kHouses{
    House{-58.0F, true, 11.0F, 10.0F, 3.6F, {0.330F, 0.255F, 0.175F}, false},
    House{-40.0F, true, 12.0F, 13.0F, 6.4F, {0.400F, 0.150F, 0.095F}, true},
    House{-22.0F, true, 10.0F, 11.0F, 3.8F, {0.215F, 0.260F, 0.225F}, true},
    House{-2.0F, true, 11.5F, 10.0F, 3.8F, {0.385F, 0.325F, 0.220F}, true}, // Marshal.
    House{18.0F, true, 10.0F, 12.0F, 6.0F, {0.175F, 0.215F, 0.275F}, true},
    House{37.0F, true, 11.0F, 10.0F, 3.6F, {0.360F, 0.270F, 0.165F}, true},
    House{-50.0F, false, 11.0F, 11.0F, 3.7F, {0.270F, 0.205F, 0.150F}, true},
    House{-31.0F, false, 12.0F, 12.0F, 6.2F, {0.420F, 0.345F, 0.195F}, true},
    House{-10.0F, false, 10.0F, 10.0F, 3.7F, {0.300F, 0.115F, 0.085F}, true},
    House{8.0F, false, 11.0F, 11.0F, 3.8F, {0.245F, 0.265F, 0.200F}, true},
    House{27.0F, false, 10.0F, 10.0F, 3.6F, {0.345F, 0.290F, 0.235F}, false},
};

void AddHouse(const House& house, MeshBuilder& mesh, MeshBuilder& windows, Settlement& town) {
    const float side = house.north ? -1.0F : 1.0F;
    const Pose frame{{house.x, TerrainField::kTownHeight, side * kFront},
                     YawRotation(house.north ? kPi : 0.0F)};
    Builder b(mesh, windows, town.colliders, frame);
    const float w = house.width;
    const float d = house.depth;
    const float h = house.height;
    const bool tall = h > 5.0F;

    b.Solid({0.0F, (h * 0.5F) + 0.1F, d * 0.5F}, {w, h + 0.4F, d}, house.paint);
    for (int i = 0; i < static_cast<int>((w - 0.6F) / 1.2F) + 1; ++i) {
        const float x = (-w * 0.5F) + 0.6F + (1.2F * static_cast<float>(i));
        b.Block({x, h * 0.5F, -0.02F}, {0.06F, h, 0.06F}, house.paint * 0.72F);
        b.Block({x, h * 0.5F, d + 0.02F}, {0.06F, h, 0.06F}, house.paint * 0.72F);
    }
    for (const float corner : {-0.5F, 0.5F}) {
        b.Block({w * corner, h * 0.5F, -0.03F}, {0.22F, h, 0.22F}, kDarkWood);
        b.Block({w * corner, h * 0.5F, d}, {0.22F, h, 0.22F}, kDarkWood);
        for (int i = 0; 2.0F + (3.2F * static_cast<float>(i)) < d - 1.0F; ++i) {
            const float z = 2.0F + (3.2F * static_cast<float>(i));
            Vec3 pane{(w * corner) + (corner > 0.0F ? 0.03F : -0.03F), 2.0F, z};
            b.Block(pane, {0.12F, 1.35F, 1.15F}, kDarkWood);
            pane.x += corner * 0.08F;
            windows.SetColor({0.62F, 0.50F, 0.30F});
            windows.Box(pane, {0.06F, 1.10F, 0.90F});
        }
    }
    if (house.falseFront) {
        const float top = h + 1.7F;
        b.Block({0.0F, (top + h) * 0.5F, -0.05F}, {w + 0.5F, top - h, 0.24F}, house.paint * 1.08F);
        b.Block({0.0F, top, -0.09F}, {w + 0.8F, 0.22F, 0.42F}, kDarkWood);
        b.Block({0.0F, h + 0.75F, -0.20F}, {w * 0.62F, 0.85F, 0.08F}, kDarkWood * 1.2F);
        b.Block({0.0F, h + 0.75F, -0.25F}, {w * 0.56F, 0.12F, 0.04F}, {0.52F, 0.42F, 0.22F});
        b.Block({0.0F, h + 0.95F, -0.25F}, {w * 0.40F, 0.08F, 0.04F}, {0.52F, 0.42F, 0.22F});
        b.Block({0.0F, h + 0.55F, -0.25F}, {w * 0.40F, 0.08F, 0.04F}, {0.52F, 0.42F, 0.22F});
    }
    b.Gable({0.0F, h + 0.25F, house.falseFront ? 0.40F : 0.0F}, w, house.falseFront ? d - 0.4F : d,
            w * (house.falseFront ? 0.12F : 0.26F), kShingle);

    // Porch, one step up from the street.
    constexpr float kPorch = 2.7F;
    b.Solid({0.0F, 0.09F, -kPorch * 0.5F}, {w, 0.30F, kPorch}, kPlank * 0.85F);
    for (int i = 0; i < static_cast<int>((w - 0.35F) / 0.7F) + 1; ++i) {
        const float x = (-w * 0.5F) + 0.35F + (0.7F * static_cast<float>(i));
        b.Block({x, 0.245F, -kPorch * 0.5F}, {0.03F, 0.012F, kPorch}, kDarkWood);
    }
    for (int i = 0; i < 4; ++i) {
        const float x = (static_cast<float>(i) / 3.0F * (w - 0.4F)) - ((w - 0.4F) * 0.5F);
        b.Post({x, 0.2F, -kPorch + 0.18F}, 2.75F, 0.085F, kDarkWood * 1.3F);
    }
    b.Block({0.0F, 3.02F, -kPorch * 0.5F}, {w + 0.3F, 0.12F, kPorch + 0.3F}, kShingle * 1.15F);
    b.Door({0.0F, 0.24F, -0.03F});
    const float pane = w * 0.29F;
    b.Window({-pane, 1.75F, -0.04F}, 1.5F, 1.25F);
    b.Window({pane, 1.75F, -0.04F}, 1.5F, 1.25F);
    if (tall) {
        for (const float x : {-pane, 0.0F, pane}) {
            b.Window({x, 4.7F, -0.04F}, 1.0F, 1.35F);
        }
        for (int i = 0; i <= 14; ++i) {
            const float x = w * ((static_cast<float>(i) / 14.0F) - 0.5F);
            b.Block({x, 3.5F, -kPorch}, {0.05F, 0.85F, 0.05F}, kPlank);
        }
        b.Block({0.0F, 3.95F, -kPorch}, {w, 0.08F, 0.10F}, kPlank);
    }
    b.Block({w * 0.3F, h + 1.7F, d * 0.75F}, {0.65F, 2.4F, 0.65F}, {0.260F, 0.120F, 0.085F});
    town.doors.push_back(b.World({0.0F, 0.24F, -0.6F}));
    town.lamps.push_back(b.World({w * 0.17F, 2.45F, -0.35F}));
}

void AddStreet(MeshBuilder& mesh, MeshBuilder& windows, Settlement& town) {
    const float ground = TerrainField::kTownHeight;
    Builder b(mesh, windows, town.colliders, Pose{{0.0F, ground, 0.0F}});
    // Something firm under the whole town, so loose crates never fall out of the world.
    b.Collide({0.0F, -1.03F, 0.0F}, {190.0F, 2.0F, 190.0F});

    // Hitching rails.
    for (const Vec2& at : {Vec2{-31.0F, 9.0F}, Vec2{-40.0F, -9.0F}, Vec2{-2.0F, -9.0F},
                           Vec2{8.0F, 9.0F}, Vec2{18.0F, -9.0F}}) {
        b.Post({at.x - 1.6F, 0.0F, at.y}, 1.05F, 0.07F, kDarkWood);
        b.Post({at.x + 1.6F, 0.0F, at.y}, 1.05F, 0.07F, kDarkWood);
        b.Solid({at.x, 1.0F, at.y}, {3.5F, 0.10F, 0.10F}, kPlank);
    }
    // Street lamps.
    for (const Vec2& at :
         {Vec2{-49.0F, -8.6F}, Vec2{-20.0F, 8.6F}, Vec2{8.0F, -8.6F}, Vec2{38.0F, 8.6F}}) {
        b.Post({at.x, 0.0F, at.y}, 3.1F, 0.08F, kIron);
        b.Block({at.x, 3.42F, at.y}, {0.34F, 0.05F, 0.34F}, kIron);
        town.lamps.push_back({at.x, ground + 3.25F, at.y});
    }
    // Well.
    b.Post({52.0F, 0.0F, -11.0F}, 0.85F, 1.05F, kStone);
    b.Post({51.1F, 0.0F, -11.0F}, 2.4F, 0.07F, kDarkWood);
    b.Post({52.9F, 0.0F, -11.0F}, 2.4F, 0.07F, kDarkWood);
    b.Gable({52.0F, 2.35F, -11.7F}, 2.0F, 1.4F, 0.7F, kShingle);
    // Fire ring at the west end, with logs to sit on.
    town.townFire = {-72.0F, ground, 0.0F};
    for (int i = 0; i < 9; ++i) {
        const float a = static_cast<float>(i) / 9.0F * 2.0F * kPi;
        Paint(mesh, kStone);
        mesh.Blob({-72.0F + (std::cos(a) * 0.75F), 0.08F, std::sin(a) * 0.75F}, Vec3{0.2F}, 0.15F,
                  static_cast<std::uint64_t>(i), 0);
    }
    b.Solid({-72.0F, 0.22F, -2.3F}, {2.2F, 0.42F, 0.42F}, kDarkWood * 1.4F);
    b.Solid({-72.0F, 0.22F, 2.3F}, {2.2F, 0.42F, 0.42F}, kDarkWood * 1.4F);

    for (const Vec2& at :
         {Vec2{-45.5F, 10.9F}, Vec2{-26.0F, 9.4F}, Vec2{2.6F, 11.6F}, Vec2{43.8F, -12.0F}}) {
        town.crates.push_back({at.x, ground + 0.75F, at.y});
    }
    for (const Vec2& at : {Vec2{-33.6F, -12.2F}, Vec2{-16.4F, 12.0F}, Vec2{24.3F, -12.0F},
                           Vec2{33.2F, 11.8F}, Vec2{-15.6F, 13.0F}}) {
        town.barrels.push_back({at.x, ground + 0.80F, at.y});
    }
}

void AddChurch(MeshBuilder& mesh, MeshBuilder& windows, Settlement& town) {
    Builder b(mesh, windows, town.colliders,
              Pose{{72.0F, TerrainField::kTownHeight, 24.0F}, YawRotation(0.35F)});
    const Vec3 white{0.560F, 0.540F, 0.490F};
    b.Solid({0.0F, 2.6F, 8.0F}, {8.5F, 5.6F, 16.0F}, white);
    b.Gable({0.0F, 5.3F, 0.0F}, 8.5F, 16.0F, 3.4F, kShingle);
    b.Solid({0.0F, 4.6F, -0.9F}, {3.0F, 9.4F, 3.0F}, white);
    b.Block({0.0F, 9.35F, -0.9F}, {3.4F, 0.25F, 3.4F}, kDarkWood);
    for (const float x : {-1.2F, 1.2F}) {
        for (const float z : {-2.1F, 0.3F}) {
            b.Block({x, 10.4F, z}, {0.3F, 2.0F, 0.3F}, white);
        }
    }
    Paint(mesh, {0.420F, 0.300F, 0.110F});
    mesh.Cylinder({0.0F, 10.0F, -0.9F}, 0.75F, 0.52F, 0.25F, 9);
    Paint(mesh, kShingle);
    mesh.Cylinder({0.0F, 11.4F, -0.9F}, 3.6F, 2.3F, 0.0F, 4);
    b.Solid({0.0F, 0.05F, -3.2F}, {3.2F, 0.40F, 1.8F}, kPlank);
    b.Door({0.0F, 0.24F, -2.42F}, 1.5F, 2.6F);
    b.Window({0.0F, 6.2F, -2.42F}, 0.9F, 1.4F);
    town.doors.push_back(b.World({0.0F, 0.24F, -3.2F}));
}

void AddBarn(MeshBuilder& mesh, MeshBuilder& windows, Settlement& town) {
    Builder b(mesh, windows, town.colliders,
              Pose{{57.0F, TerrainField::kTownHeight, -30.0F}, YawRotation(kPi)});
    const Vec3 red{0.310F, 0.075F, 0.050F};
    b.Solid({0.0F, 2.8F, 7.0F}, {12.0F, 6.0F, 14.0F}, red);
    b.Gable({0.0F, 5.7F, 0.0F}, 12.0F, 14.0F, 3.6F, kShingle);
    b.Door({0.0F, 0.0F, -0.03F}, 3.6F, 3.8F);
    b.Block({0.0F, 1.95F, -0.14F}, {3.6F, 0.16F, 0.05F}, kCanvas);
    b.Window({0.0F, 7.0F, -0.32F}, 1.2F, 1.2F);
    for (const Vec3& at :
         {Vec3{4.6F, 0.42F, -1.6F}, Vec3{4.4F, 1.22F, -1.5F}, Vec3{3.2F, 0.42F, -1.9F}}) {
        b.Solid(at, {1.25F, 0.80F, 0.80F}, kHay);
    }
    // Corral beside the barn, with a gap for a gate.
    const auto rail = [&b](const Vec2& from, const Vec2& to) {
        const Vec2 along = to - from;
        const bool alongX = std::abs(along.x) > std::abs(along.y);
        const Vec2 middle = (from + to) * 0.5F;
        const float length = glm::length(along);
        for (const float y : {0.55F, 1.10F}) {
            b.Solid({middle.x, y, middle.y},
                    alongX ? Vec3{length, 0.12F, 0.07F} : Vec3{0.07F, 0.12F, length}, kPlank);
        }
        const int posts = static_cast<int>(length / 2.6F);
        for (int i = 0; i <= posts; ++i) {
            const Vec2 at = from + (along * (static_cast<float>(i) / static_cast<float>(posts)));
            b.Post({at.x, 0.0F, at.y}, 1.35F, 0.08F, kDarkWood);
        }
    };
    rail({-8.0F, 0.0F}, {-13.0F, 0.0F});
    rail({-17.0F, 0.0F}, {-24.0F, 0.0F});
    rail({-24.0F, 0.0F}, {-24.0F, 14.0F});
    rail({-24.0F, 14.0F}, {-8.0F, 14.0F});
    rail({-8.0F, 0.0F}, {-8.0F, 14.0F});
    b.Solid({-10.0F, 0.32F, 12.4F}, {2.6F, 0.64F, 0.9F}, kDarkWood * 1.5F);
}

void AddTowers(MeshBuilder& mesh, MeshBuilder& windows, Settlement& town) {
    const float ground = TerrainField::kTownHeight;
    {
        Builder b(mesh, windows, town.colliders, Pose{{44.0F, ground, 24.0F}});
        for (const float x : {-1.6F, 1.6F}) {
            for (const float z : {-1.6F, 1.6F}) {
                b.Post({x, 0.0F, z}, 6.2F, 0.16F, kDarkWood);
            }
        }
        b.Solid({0.0F, 6.3F, 0.0F}, {4.6F, 0.25F, 4.6F}, kPlank);
        Paint(mesh, kPlank * 0.8F);
        mesh.Cylinder({0.0F, 6.4F, 0.0F}, 3.2F, 2.05F, 1.95F, 12);
        Paint(mesh, kIron);
        mesh.Cylinder({0.0F, 7.1F, 0.0F}, 0.12F, 2.09F, 2.08F, 12);
        mesh.Cylinder({0.0F, 8.7F, 0.0F}, 0.12F, 2.04F, 2.03F, 12);
        Paint(mesh, kShingle);
        mesh.Cylinder({0.0F, 9.6F, 0.0F}, 1.3F, 2.3F, 0.0F, 12);
    }
    {
        Builder b(mesh, windows, town.colliders, Pose{{-66.0F, ground, 33.0F}});
        for (const float x : {-1.0F, 1.0F}) {
            for (const float z : {-1.0F, 1.0F}) {
                Paint(mesh, kDarkWood * 1.3F);
                mesh.Limb({x * 1.3F, 0.0F, z * 1.3F}, {x * 0.25F, 9.6F, z * 0.25F}, 0.11F, 0.07F,
                          5);
            }
        }
        b.Collide({0.0F, 1.5F, 0.0F}, {2.6F, 3.0F, 2.6F});
        for (const float y : {2.6F, 5.2F, 7.6F}) {
            const float half = 1.3F - (y * 0.109F);
            for (const float s : {-half, half}) {
                b.Block({0.0F, y, s}, {half * 2.0F, 0.08F, 0.06F}, kPlank);
                b.Block({s, y, 0.0F}, {0.06F, 0.08F, half * 2.0F}, kPlank);
            }
        }
        b.Block({0.0F, 9.7F, 0.5F}, {0.16F, 0.16F, 2.4F}, kIron);
        b.Block({0.0F, 9.9F, 2.2F}, {0.04F, 1.1F, 1.5F}, {0.420F, 0.380F, 0.320F});
        town.windmillHub = {-66.0F, ground + 9.7F, 32.2F};
    }
    // Tents by the fire.
    for (const Vec3& at : {Vec3{-80.0F, -9.0F, 2.6F}, Vec3{-79.0F, 10.0F, 0.6F}}) { // x, z, yaw
        Builder b(mesh, windows, town.colliders, Pose{{at.x, ground, at.y}, YawRotation(at.z)});
        b.Gable({0.0F, 0.05F, 0.0F}, 2.6F, 3.4F, 2.1F, kCanvas);
        b.Block({0.0F, 0.75F, -0.37F}, {0.55F, 1.4F, 0.03F}, kDarkWood);
        b.Collide({0.0F, 0.7F, 1.7F}, {2.6F, 1.4F, 3.4F});
    }
}

void AddWagon(const TerrainField& field, MeshBuilder& windows, Settlement& town) {
    const Vec2 roadEnd = TerrainField::Road().back();
    const Vec3 ground = field.Ground(roadEnd.x + 9.0F, roadEnd.y - 12.0F);
    town.wagonPosition = ground;
    MeshBuilder mesh;
    {
        // Tipped to one side, with a wheel off.
        const Pose frame{ground + Vec3{0.0F, 0.35F, 0.0F},
                         YawRotation(0.9F) * glm::angleAxis(0.30F, Vec3{0.0F, 0.0F, 1.0F})};
        Builder b(mesh, windows, town.colliders, frame);
        b.Solid({0.0F, 0.75F, 0.0F}, {1.7F, 0.16F, 3.8F}, kPlank);
        b.Solid({-0.82F, 1.15F, 0.0F}, {0.10F, 0.75F, 3.8F}, {0.330F, 0.110F, 0.070F});
        b.Solid({0.82F, 1.15F, 0.0F}, {0.10F, 0.75F, 3.8F}, {0.330F, 0.110F, 0.070F});
        b.Solid({0.0F, 1.15F, 1.88F}, {1.7F, 0.75F, 0.10F}, {0.330F, 0.110F, 0.070F});
        b.Block({0.0F, 1.45F, -1.5F}, {1.6F, 0.12F, 0.5F}, kDarkWood);
        b.Block({0.0F, 0.55F, -2.9F}, {0.14F, 0.14F, 2.4F}, kDarkWood);
        for (const float z : {-1.2F, 0.3F, 1.7F}) {
            Paint(mesh, kDarkWood * 1.4F);
            mesh.Limb({-0.85F, 1.5F, z}, {-0.62F, 2.45F, z}, 0.035F, 0.035F, 5);
            mesh.Limb({-0.62F, 2.45F, z}, {0.62F, 2.45F, z}, 0.035F, 0.035F, 5);
            mesh.Limb({0.62F, 2.45F, z}, {0.85F, 1.5F, z}, 0.035F, 0.035F, 5);
        }
        Paint(mesh, kCanvas);
        mesh.Quad({-0.66F, 2.48F, 0.3F}, {-0.66F, 2.48F, 1.75F}, {0.66F, 2.48F, 1.75F},
                  {0.66F, 2.48F, 0.3F});
        mesh.Quad({-0.88F, 1.5F, 0.3F}, {-0.88F, 1.5F, 1.75F}, {-0.66F, 2.48F, 1.75F},
                  {-0.66F, 2.48F, 0.3F});
    }
    const auto wheel = [&mesh](const Vec3& at, const Quat& rotation) {
        mesh.SetTransform(glm::translate(Mat4(1.0F), at) * glm::mat4_cast(rotation));
        Paint(mesh, kDarkWood * 1.5F);
        constexpr int kSpokes = 10;
        for (int i = 0; i < kSpokes; ++i) {
            const float a = static_cast<float>(i) / kSpokes * 2.0F * kPi;
            const float n = static_cast<float>(i + 1) / kSpokes * 2.0F * kPi;
            const Vec3 rim{0.0F, std::cos(a) * 0.62F, std::sin(a) * 0.62F};
            const Vec3 next{0.0F, std::cos(n) * 0.62F, std::sin(n) * 0.62F};
            mesh.Limb(rim, next, 0.055F, 0.055F, 5);
            mesh.Limb(Vec3{0.0F}, rim, 0.030F, 0.025F, 4);
        }
        mesh.ResetTransform();
    };
    const auto near = [&](float x, float z, float lift) {
        return field.Ground(ground.x + x, ground.z + z) + Vec3{0.0F, lift, 0.0F};
    };
    const Quat facing = YawRotation(0.9F);
    wheel(ground + (facing * Vec3{-1.15F, 0.72F, -1.2F}), facing);
    wheel(ground + (facing * Vec3{-1.15F, 0.72F, 1.3F}), facing);
    wheel(ground + (facing * Vec3{1.25F, 0.42F, 1.2F}),
          facing * glm::angleAxis(0.35F, Vec3{0.0F, 0.0F, 1.0F}));
    wheel(near(4.6F, 1.2F, 0.10F), glm::angleAxis(kPi * 0.5F, Vec3{0.0F, 0.0F, 1.0F}));
    town.wagon = mesh.Take();
    town.wagonFire = near(-4.8F, 4.0F, 0.0F);
    town.mail = {near(2.9F, 3.2F, 0.05F), near(-2.0F, 6.4F, 0.04F), near(7.6F, -3.4F, 0.04F),
                 near(-6.6F, -3.0F, 0.04F)};
    town.crates.push_back(near(3.8F, -2.6F, 0.6F));
}

void AddFireRing(MeshBuilder& mesh, const Vec3& at) {
    for (int i = 0; i < 9; ++i) {
        const float a = static_cast<float>(i) / 9.0F * 2.0F * kPi;
        Paint(mesh, kStone);
        mesh.Blob(at + Vec3{std::cos(a) * 0.75F, 0.08F, std::sin(a) * 0.75F}, Vec3{0.2F}, 0.15F,
                  static_cast<std::uint64_t>(i), 0);
    }
    for (int i = 0; i < 4; ++i) { // Logs, leaning together.
        const float a = (static_cast<float>(i) * kPi * 0.5F) + 0.4F;
        Paint(mesh, kDarkWood * 1.4F);
        mesh.Limb(at + Vec3{std::cos(a) * 0.52F, 0.05F, std::sin(a) * 0.52F},
                  at + Vec3{std::cos(a) * -0.06F, 0.36F, std::sin(a) * -0.06F}, 0.075F, 0.06F, 6);
    }
}

/// The old mine, and the camp fires on the way up to it.
void AddMine(const TerrainField& field, MeshBuilder& windows, Settlement& town) {
    town.camp = BuildHighCamp(field);
    const HighCamp& camp = town.camp;
    MeshBuilder mesh;
    for (const Vec3& at : camp.fires) {
        AddFireRing(mesh, at);
    }
    AddFireRing(mesh, camp.fire);
    {
        // A hut that has seen better winters.
        Builder b(mesh, windows, town.colliders, Pose{camp.hut, YawRotation(kPi)});
        constexpr float kWidth = 5.6F;
        constexpr float kDepth = 4.6F;
        b.Solid({0.0F, 0.9F, kDepth * 0.5F}, {kWidth, 3.6F, kDepth}, kPlank * 0.8F);
        for (const float side : {-1.0F, 1.0F}) {
            b.Block({side * kWidth * 0.5F, 0.9F, 0.0F}, {0.22F, 3.7F, 0.22F}, kDarkWood);
        }
        b.Gable({0.0F, 2.7F, 0.0F}, kWidth, kDepth, 1.7F, kShingle);
        b.Door({0.9F, 0.05F, -0.03F}, 1.0F, 2.0F);
        b.Window({-1.4F, 1.5F, -0.04F}, 0.9F, 0.8F);
    }
    {
        // The way into the hill, boarded up.
        const Vec3 mouth = field.Ground(-1866.0F, -11.0F);
        Builder b(mesh, windows, town.colliders, Pose{mouth, YawRotation(kPi + 0.35F)});
        for (const float side : {-1.15F, 1.15F}) {
            b.Solid({side, 1.2F, 0.0F}, {0.28F, 3.0F, 0.28F}, kDarkWood);
            b.Solid({side, 1.0F, 1.5F}, {0.28F, 2.6F, 0.28F}, kDarkWood);
        }
        b.Solid({0.0F, 2.75F, 0.0F}, {3.1F, 0.30F, 0.34F}, kDarkWood);
        b.Solid({0.0F, 1.1F, 1.7F}, {2.2F, 3.0F, 0.3F}, Vec3{0.020F, 0.017F, 0.015F});
        b.Block({0.0F, 1.2F, 0.18F}, {2.5F, 0.24F, 0.06F}, kPlank);
        b.Block({0.0F, 1.8F, 0.16F}, {2.5F, 0.22F, 0.06F}, kPlank * 1.2F);
        for (const float side : {-1.0F, 1.0F}) {
            Paint(mesh, kStone * 0.8F);
            mesh.Blob({side * 2.3F, 0.7F, 1.4F}, {1.5F, 1.9F, 1.4F}, 0.25F, side > 0.0F ? 3U : 8U,
                      1);
        }
        Paint(mesh, kStone * 0.8F);
        mesh.Blob({0.0F, 2.7F, 2.4F}, {2.8F, 1.6F, 1.7F}, 0.25F, 12, 1);
    }
    for (const Vec3& at : {Vec3{-1869.0F, 24.0F, 1.2F}, Vec3{-1866.0F, 34.0F, 0.5F}}) { // x, z, yaw
        Builder b(mesh, windows, town.colliders,
                  Pose{field.Ground(at.x, at.y), YawRotation(at.z + kPi)});
        b.Gable({0.0F, 0.0F, 0.0F}, 2.6F, 3.4F, 2.1F, kCanvas);
        b.Block({0.0F, 0.75F, -0.37F}, {0.55F, 1.4F, 0.03F}, kDarkWood);
        b.Collide({0.0F, 0.7F, 1.7F}, {2.6F, 1.4F, 3.4F});
    }
    town.mine = mesh.Take();
}

} // namespace

Settlement BuildSettlement(const TerrainField& field) {
    Settlement town;
    MeshBuilder mesh;
    MeshBuilder windows;
    windows.SetSurface(SurfaceKind::Glass);
    for (const House& house : kHouses) {
        AddHouse(house, mesh, windows, town);
    }
    AddStreet(mesh, windows, town);
    AddChurch(mesh, windows, town);
    AddBarn(mesh, windows, town);
    AddTowers(mesh, windows, town);
    AddWagon(field, windows, town);
    AddMine(field, windows, town);
    const std::vector<PlacedShape> halt = HaltColliders();
    town.colliders.insert(town.colliders.end(), halt.begin(), halt.end());
    town.buildings = mesh.Take();
    town.windows = windows.Take();

    const float ground = TerrainField::kTownHeight;
    town.marshal = {-4.4F, ground + 0.24F, -11.1F};
    town.marshalYaw = kPi + 0.25F;
    town.playerStart = {-20.0F, ground + 0.05F, 3.0F};
    town.playerYaw = -1.1F;
    town.horseStart = {-12.0F, ground + 0.05F, 5.0F};
    town.horseYaw = -kPi * 0.5F;
    return town;
}

} // namespace frontier
