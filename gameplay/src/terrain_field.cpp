#include "frontier/gameplay/terrain_field.h"

#include "frontier/gameplay/railway.h"

#include <array>
#include <cmath>

namespace frontier {

namespace {

struct Mesa {
    Vec2 center;
    float radius;
    float height;
};
constexpr std::array kMesas{
    Mesa{{980.0F, -420.0F}, 120.0F, 95.0F},   Mesa{{760.0F, -680.0F}, 90.0F, 70.0F},
    Mesa{{1220.0F, -120.0F}, 150.0F, 110.0F}, Mesa{{650.0F, 440.0F}, 80.0F, 60.0F},
    Mesa{{1020.0F, 560.0F}, 130.0F, 90.0F},   Mesa{{-930.0F, -720.0F}, 170.0F, 80.0F}};

// Chosen on the map: the easiest way up the valley for a horse.
constexpr std::array kTrail{
    Vec2{-642.0F, 300.0F},   Vec2{-690.0F, 270.0F},   Vec2{-786.0F, 216.0F},
    Vec2{-882.0F, 126.0F},   Vec2{-978.0F, 60.0F},    Vec2{-1074.0F, -36.0F},
    Vec2{-1122.0F, -84.0F},  Vec2{-1218.0F, -150.0F}, Vec2{-1314.0F, -228.0F},
    Vec2{-1410.0F, -258.0F}, Vec2{-1554.0F, -258.0F}, Vec2{-1602.0F, -246.0F},
    Vec2{-1650.0F, -216.0F}, Vec2{-1674.0F, -168.0F}, Vec2{-1674.0F, -120.0F},
    Vec2{-1680.0F, -72.0F},  Vec2{-1716.0F, -24.0F},  Vec2{-1764.0F, 12.0F},
    Vec2{-1812.0F, 24.0F}};
constexpr std::array kRoad{Vec2{-780.0F, 420.0F}, Vec2{-640.0F, 300.0F}, Vec2{-460.0F, 200.0F},
                           Vec2{-260.0F, 70.0F},  Vec2{-120.0F, 6.0F},   Vec2{0.0F, 0.0F},
                           Vec2{110.0F, 6.0F},    Vec2{190.0F, 28.0F},   Vec2{290.0F, 32.0F},
                           Vec2{430.0F, -50.0F},  Vec2{600.0F, -170.0F}, Vec2{730.0F, -330.0F},
                           Vec2{765.0F, -430.0F}};

std::uint32_t Hash(int x, int z, std::uint32_t seed) {
    std::uint32_t h = (static_cast<std::uint32_t>(x) * 0x8DA6B343U) ^
                      (static_cast<std::uint32_t>(z) * 0xD8163841U) ^ (seed * 0xCB1AB31FU);
    h = (h ^ (h >> 13U)) * 0x5BD1E995U;
    return h ^ (h >> 15U);
}

float Gradient(int cellX, int cellZ, float dx, float dz, std::uint32_t seed) {
    constexpr float kDiagonal = 0.70710678F;
    constexpr std::array<Vec2, 8> kDirections{{{1, 0},
                                               {-1, 0},
                                               {0, 1},
                                               {0, -1},
                                               {kDiagonal, kDiagonal},
                                               {-kDiagonal, kDiagonal},
                                               {kDiagonal, -kDiagonal},
                                               {-kDiagonal, -kDiagonal}}};
    const Vec2 direction = kDirections[Hash(cellX, cellZ, seed) & 7U];
    return (direction.x * dx) + (direction.y * dz);
}

float SegmentDistance(Vec2 point, Vec2 a, Vec2 b) {
    const Vec2 ab = b - a;
    const float t = std::clamp(glm::dot(point - a, ab) / glm::dot(ab, ab), 0.0F, 1.0F);
    return glm::distance(point, a + (ab * t));
}

/// Hills without the finest detail.
float BroadHeight(float x, float z) {
    return 17.0F + (13.0F * FractalNoise(x / 430.0F, z / 430.0F, 3, 11));
}

float MountainHeight(float x, float z) {
    const float edge =
        std::max(std::abs(x), std::abs(z)) + (110.0F * Noise(x / 300.0F, z / 300.0F, 5));
    const float amount = Smoothstep(1250.0F, 1980.0F, edge);
    if (amount <= 0.0F) {
        return 0.0F;
    }
    // Sharp crests, each octave strongest along the crests of the one before, as erosion leaves
    // them. Bending the coordinates first stops the ranges from running straight.
    float px = (x + (90.0F * Noise(x / 420.0F, z / 420.0F, 81))) / 520.0F;
    float pz = (z + (90.0F * Noise(x / 420.0F, z / 420.0F, 82))) / 520.0F;
    float sum = 0.0F;
    float strength = 0.62F;
    float carry = 1.0F;
    for (std::uint32_t octave = 0; octave < 5; ++octave) {
        const float crest = 1.0F - std::min(std::abs(Noise(px, pz, 7 + octave)) * 1.25F, 1.0F);
        const float sharp = crest * crest * carry;
        sum += sharp * strength;
        carry = std::clamp(sharp * 1.6F, 0.0F, 1.0F);
        strength *= 0.48F;
        const float rotated = (1.6F * px) + (1.2F * pz);
        pz = (-1.2F * px) + (1.6F * pz);
        px = rotated;
    }
    return amount * (55.0F + (400.0F * sum));
}

float MesaHeight(float x, float z) {
    float height = 0.0F;
    for (const Mesa& mesa : kMesas) {
        const float distance = glm::distance(Vec2{x, z}, mesa.center);
        if (distance > mesa.radius * 2.5F) {
            continue;
        }
        const float rough = distance + (26.0F * Noise(x / 52.0F, z / 52.0F, 3)) +
                            (6.0F * Noise(x / 13.0F, z / 13.0F, 4));
        const float talus = 1.0F - Smoothstep(mesa.radius, mesa.radius * 2.0F, rough);
        const float cliff = 1.0F - Smoothstep(mesa.radius * 0.92F, mesa.radius * 1.08F, rough);
        height = std::max(height, mesa.height * ((0.36F * talus * talus) + (0.64F * cliff)));
    }
    return height;
}

} // namespace

float Noise(float x, float z, std::uint32_t seed) {
    const float floorX = std::floor(x);
    const float floorZ = std::floor(z);
    const auto ix = static_cast<int>(floorX);
    const auto iz = static_cast<int>(floorZ);
    const float fx = x - floorX;
    const float fz = z - floorZ;
    const auto fade = [](float t) { return t * t * t * ((t * ((t * 6.0F) - 15.0F)) + 10.0F); };
    const float u = fade(fx);
    const float low =
        std::lerp(Gradient(ix, iz, fx, fz, seed), Gradient(ix + 1, iz, fx - 1.0F, fz, seed), u);
    const float high = std::lerp(Gradient(ix, iz + 1, fx, fz - 1.0F, seed),
                                 Gradient(ix + 1, iz + 1, fx - 1.0F, fz - 1.0F, seed), u);
    return std::lerp(low, high, fade(fz)) * 1.5F;
}

float FractalNoise(float x, float z, int octaves, std::uint32_t seed) {
    float sum = 0.0F;
    float amplitude = 0.5F;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * Noise(x, z, seed + static_cast<std::uint32_t>(i));
        // Rotating between octaves hides the grid.
        const float rotated = (1.6F * x) + (1.2F * z);
        z = (-1.2F * x) + (1.6F * z);
        x = rotated;
        amplitude *= 0.5F;
    }
    return sum;
}

float TerrainField::RiverCenter(float z) {
    return 240.0F + (95.0F * std::sin(z / 310.0F)) + (38.0F * std::sin((z / 127.0F) + 1.0F));
}

float TerrainField::RiverDistance(float x, float z) {
    const float slope = (RiverCenter(z + 1.0F) - RiverCenter(z - 1.0F)) * 0.5F;
    return std::abs(x - RiverCenter(z)) / std::sqrt(1.0F + (slope * slope));
}

std::span<const Vec2> TerrainField::Road() {
    return kRoad;
}

std::span<const Vec2> TerrainField::Trail() {
    return kTrail;
}

float TerrainField::TrailDistance(float x, float z) {
    if (x > -600.0F || z > 340.0F || z < -300.0F) {
        return 1.0e9F; // Most places are nowhere near it.
    }
    float distance = std::min(glm::distance(Vec2{x, z}, {-1851.0F, 19.0F}) - 19.0F,
                              glm::distance(Vec2{x, z}, {-1842.0F, -10.0F}) - 10.0F);
    for (std::size_t i = 0; i + 1 < kTrail.size(); ++i) {
        distance = std::min(distance, SegmentDistance({x, z}, kTrail[i], kTrail[i + 1]));
    }
    return distance;
}

float TerrainField::RoadDistance(float x, float z) {
    float distance = 1.0e9F;
    for (std::size_t i = 0; i + 1 < kRoad.size(); ++i) {
        distance = std::min(distance, SegmentDistance({x, z}, kRoad[i], kRoad[i + 1]));
    }
    return distance;
}

float TerrainField::Height(float x, float z) const {
    const float broad = BroadHeight(x, z);
    const float townDistance = std::sqrt((x * x) + (z * z));
    const float town = 1.0F - Smoothstep(105.0F, 230.0F, townDistance);
    const float road = 1.0F - Smoothstep(5.0F, 18.0F, RoadDistance(x, z));
    const float detail = 3.6F * FractalNoise(x / 62.0F, z / 62.0F, 4, 23) * (1.0F - road);
    float height = std::max(broad + detail, 3.0F) + MountainHeight(x, z) + MesaHeight(x, z);
    height = std::lerp(height, kTownHeight, town);

    const float river = RiverDistance(x, z);
    if (river < 95.0F) {
        const float ford = 1.0F - Smoothstep(12.0F, 34.0F, std::abs(z - kFordZ));
        const float bed = std::lerp(-2.8F, -0.45F, ford);
        const float bank = Smoothstep(kRiverHalfWidth - 4.0F, 95.0F, river);
        height = std::lerp(bed, height, bank);
    }
    return Railway::Shape(x, z, height);
}

Vec3 TerrainField::Normal(float x, float z, float step) const {
    const float dx = Height(x + step, z) - Height(x - step, z);
    const float dz = Height(x, z + step) - Height(x, z - step);
    return glm::normalize(Vec3{-dx, 2.0F * step, -dz});
}

float TerrainField::Aridity(float x, float z) const {
    return Smoothstep(380.0F, 780.0F, x + (170.0F * Noise(x / 260.0F, z / 260.0F, 41)));
}

float TerrainField::Forest(float x, float z) const {
    const float patches = Smoothstep(-0.12F, 0.42F, FractalNoise(x / 230.0F, z / 230.0F, 3, 51));
    const float west = Smoothstep(-150.0F, 500.0F, -x);
    const float river = 1.0F - Smoothstep(30.0F, 90.0F, RiverDistance(x, z));
    const float cover = std::max(patches * (0.35F + (0.65F * west)), river * 0.4F);
    return cover * (1.0F - (0.95F * Aridity(x, z)));
}

Vec4 TerrainField::Surface(float x, float z, float height, const Vec3& normal) const {
    const float aridity = Aridity(x, z);
    const float patch = Smoothstep(-0.35F, 0.35F, FractalNoise(x / 90.0F, z / 90.0F, 3, 61));
    const Vec3 grass = glm::mix(Vec3{0.165F, 0.165F, 0.055F}, Vec3{0.330F, 0.245F, 0.100F}, patch);
    const Vec3 forestFloor{0.165F, 0.150F, 0.065F};
    const Vec3 desert = glm::mix(Vec3{0.440F, 0.235F, 0.125F}, Vec3{0.500F, 0.330F, 0.190F}, patch);
    Vec3 color = glm::mix(grass, forestFloor, Forest(x, z) * 0.75F);
    color = glm::mix(color, desert, aridity);

    const Vec3 rock = glm::mix(Vec3{0.270F, 0.245F, 0.215F}, Vec3{0.470F, 0.200F, 0.105F}, aridity);
    const float rockiness = 1.0F - Smoothstep(0.72F, 0.86F, normal.y);
    color = glm::mix(color, rock, rockiness);

    const float river = RiverDistance(x, z);
    const float sand = (1.0F - Smoothstep(0.6F, 2.8F, height)) *
                       (1.0F - Smoothstep(40.0F, 90.0F, river)) * (1.0F - (0.7F * rockiness));
    color = glm::mix(color, Vec3{0.430F, 0.345F, 0.225F}, sand);

    const float snowLine = 235.0F + (45.0F * Noise(x / 80.0F, z / 80.0F, 71));
    const float snow =
        Smoothstep(snowLine, snowLine + 35.0F, height) * Smoothstep(0.55F, 0.75F, normal.y);
    color = glm::mix(color, Vec3{0.80F, 0.83F, 0.88F}, snow);

    const float street =
        1.0F - Smoothstep(8.0F, 16.0F, std::abs(z) + (std::abs(x) > 85.0F ? 99.0F : 0.0F));
    const float road = std::max(1.0F - Smoothstep(2.6F, 5.0F, RoadDistance(x, z)), street);
    color = glm::mix(color, Vec3{0.345F, 0.245F, 0.155F}, road * 0.9F);
    const float trail = 1.0F - Smoothstep(0.7F, 2.2F, TrailDistance(x, z));
    color = glm::mix(color, Vec3{0.300F, 0.225F, 0.145F}, trail * 0.55F);
    const float ballast = 1.0F - Smoothstep(1.7F, 3.0F, Railway::Distance(x, z));
    color = glm::mix(color, Vec3{0.235F, 0.205F, 0.175F}, ballast * 0.85F);
    return {color, rockiness * (1.0F - snow)};
}

} // namespace frontier
