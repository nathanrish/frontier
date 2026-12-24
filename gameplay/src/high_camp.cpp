#include "frontier/gameplay/high_camp.h"

namespace frontier {

namespace {

// Chosen on the map: the easiest way up the valley for a horse.
constexpr std::array kFirst{Vec2{-642.0F, 300.0F}, Vec2{-690.0F, 270.0F}, Vec2{-786.0F, 216.0F},
                            Vec2{-882.0F, 126.0F}, Vec2{-978.0F, 60.0F},  Vec2{-1074.0F, -36.0F},
                            Vec2{-1122.0F, -84.0F}};
constexpr std::array kSecond{Vec2{-1122.0F, -84.0F}, Vec2{-1218.0F, -150.0F},
                             Vec2{-1314.0F, -228.0F}, Vec2{-1410.0F, -258.0F},
                             Vec2{-1554.0F, -258.0F}};
constexpr std::array kThird{Vec2{-1554.0F, -258.0F}, Vec2{-1602.0F, -246.0F},
                            Vec2{-1650.0F, -216.0F}, Vec2{-1674.0F, -168.0F},
                            Vec2{-1674.0F, -120.0F}, Vec2{-1680.0F, -72.0F}};
constexpr std::array kLast{Vec2{-1680.0F, -72.0F}, Vec2{-1716.0F, -24.0F}, Vec2{-1764.0F, 12.0F},
                           Vec2{-1812.0F, 24.0F}};

} // namespace

std::span<const Vec2> TrailLeg(std::size_t leg) {
    switch (leg) {
    case 0: return kFirst;
    case 1: return kSecond;
    case 2: return kThird;
    default: return kLast;
    }
}

HighCamp BuildHighCamp(const TerrainField& field) {
    HighCamp camp;
    camp.trailhead = field.Ground(kFirst.front().x, kFirst.front().y);
    for (std::size_t i = 0; i < HighCamp::kLetters; ++i) {
        // Beside the tracks, so that nobody has ridden through the ashes.
        const Vec2 end = TrailLeg(i).back();
        camp.fires.at(i) = field.Ground(end.x + 1.5F, end.y + 4.5F);
        camp.letters.at(i) = field.Ground(end.x - 1.6F, end.y + 5.6F) + Vec3{0.0F, 0.05F, 0.0F};
    }
    const Vec3 up{0.0F, 0.05F, 0.0F};
    camp.center = field.Ground(-1850.0F, 24.0F);
    camp.fire = field.Ground(-1855.0F, 20.0F);
    camp.hut = field.Ground(-1842.0F, -12.0F);
    camp.sister = field.Ground(-1842.0F, -8.6F) + up;
    camp.brother = field.Ground(-1675.0F, -62.0F) + up;
    camp.powder = field.Ground(-1821.6F, 63.0F);
    camp.lantern = camp.powder + Vec3{-1.35F, 3.1F, -1.35F};
    return camp;
}

} // namespace frontier
