#include "frontier/gameplay/railway.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace frontier {

namespace {

// The height follows the land, so that the line needs no deep cuts and no high banks.
constexpr std::array kPoints{
    Vec3{861.0F, 14.6F, -240.0F}, Vec3{862.0F, 14.2F, -200.0F},  Vec3{905.0F, 15.6F, -80.0F},
    Vec3{985.0F, 18.6F, 40.0F},   Vec3{1090.0F, 20.5F, 170.0F},  Vec3{1200.0F, 15.0F, 310.0F},
    Vec3{1272.0F, 17.9F, 460.0F}, Vec3{1296.0F, 19.4F, 620.0F},  Vec3{1282.0F, 20.0F, 790.0F},
    Vec3{1262.0F, 15.4F, 960.0F}, Vec3{1262.0F, 14.6F, 1060.0F}, Vec3{1262.0F, 12.8F, 1120.0F},
    Vec3{1275.0F, 14.9F, 1260.0F}};
constexpr float kSpacing = 2.0F;
constexpr std::size_t kSamples =
    static_cast<std::size_t>((Railway::kLastZ - Railway::kFirstZ) / kSpacing) + 1;
constexpr float kBed = 0.35F; ///< The rails lie this much above the ground beside them.
constexpr float kGorgeFloor = 2.6F;

struct Line {
    std::array<Vec3, kSamples> points{};
    std::array<float, kSamples> metres{};
};

Vec3 Curve(float z) {
    std::size_t i = 0;
    while (i + 2 < kPoints.size() && kPoints.at(i + 1).z <= z) {
        ++i;
    }
    const auto slope = [](std::size_t at) {
        const Vec3& a = kPoints.at(at == 0 ? 0 : at - 1);
        const Vec3& b = kPoints.at(std::min(at + 1, kPoints.size() - 1));
        return (b - a) / (b.z - a.z);
    };
    const Vec3& a = kPoints.at(i);
    const Vec3& b = kPoints.at(i + 1);
    const float span = b.z - a.z;
    const float t = std::clamp((z - a.z) / span, 0.0F, 1.0F);
    const float t2 = t * t;
    const float t3 = t2 * t;
    Vec3 at = (a * ((2.0F * t3) - (3.0F * t2) + 1.0F)) +
              (slope(i) * (span * (t3 - (2.0F * t2) + t))) + (b * ((3.0F * t2) - (2.0F * t3))) +
              (slope(i + 1) * (span * (t3 - t2)));
    at.z = z;
    return at;
}

const Line& Table() {
    static const Line kLine = [] {
        Line line;
        for (std::size_t i = 0; i < kSamples; ++i) {
            line.points.at(i) = Curve(Railway::kFirstZ + (static_cast<float>(i) * kSpacing));
            line.metres.at(i) = i == 0
                                    ? 0.0F
                                    : line.metres.at(i - 1) +
                                          glm::distance(line.points.at(i - 1), line.points.at(i));
        }
        return line;
    }();
    return kLine;
}

struct Place {
    std::size_t index{0};
    float share{0.0F};
};

Place PlaceAt(float z) {
    const float at = std::clamp((z - Railway::kFirstZ) / kSpacing, 0.0F,
                                static_cast<float>(kSamples - 1) - 0.001F);
    const auto index = static_cast<std::size_t>(at);
    return {index, at - static_cast<float>(index)};
}

} // namespace

Railway::Spot Railway::At(float metres) {
    const Line& line = Table();
    const auto next = std::ranges::upper_bound(line.metres, metres);
    const auto i = std::clamp<std::ptrdiff_t>(next - line.metres.begin(), 1,
                                              static_cast<std::ptrdiff_t>(kSamples) - 1);
    const auto b = static_cast<std::size_t>(i);
    const Vec3 step = line.points.at(b) - line.points.at(b - 1);
    const float length = line.metres.at(b) - line.metres.at(b - 1);
    // Beyond the ends it goes straight on.
    return {line.points.at(b - 1) + (step * ((metres - line.metres.at(b - 1)) / length)),
            step / length};
}

float Railway::Length() {
    return Table().metres.back();
}

float Railway::Along(float x, float z) {
    const Line& line = Table();
    // The nearest point is not the one with the same z where the line runs at an angle.
    const Place same = PlaceAt(z);
    const Vec3 step = line.points.at(same.index + 1) - line.points.at(same.index);
    const float aside =
        x - glm::mix(line.points.at(same.index).x, line.points.at(same.index + 1).x, same.share);
    const float slope = step.x / step.z;
    const Place nearest = PlaceAt(z + (aside * slope / (1.0F + (slope * slope))));
    return std::lerp(line.metres.at(nearest.index), line.metres.at(nearest.index + 1),
                     nearest.share);
}

float Railway::BridgeStart() {
    return Along(kPoints.at(9).x, kGorgeZ - kBridgeHalf);
}

float Railway::BridgeEnd() {
    return Along(kPoints.at(9).x, kGorgeZ + kBridgeHalf);
}

float Railway::Distance(float x, float z) {
    if (x < 700.0F || x > 1500.0F) {
        return 1.0e9F; // Most places are nowhere near it.
    }
    const Vec3 nearest = At(Along(x, z)).position;
    return glm::distance(Vec2{x, z}, Vec2{nearest.x, nearest.z});
}

float Railway::Shape(float x, float z, float height) {
    const float distance = Distance(x, z);
    if (distance > 400.0F) {
        return height;
    }
    const Vec3 rails = At(Along(x, z)).position;
    height = std::lerp(rails.y - kBed, height, Smoothstep(5.0F, 24.0F, distance));
    // The gorge winds a little, and runs out into the plain at both ends.
    const float aside = x - kPoints.at(9).x;
    const float across = std::abs(z - kGorgeZ - (9.0F * std::sin(aside / 47.0F)));
    const float cut = (1.0F - Smoothstep(13.0F, 25.0F, across)) *
                      (1.0F - Smoothstep(90.0F, 210.0F, std::abs(aside)));
    return std::lerp(height, std::min(height, kGorgeFloor), cut);
}

} // namespace frontier
