#include "frontier/gameplay/high_camp.h"

namespace frontier {

std::span<const Vec2> TrailLeg(std::size_t leg) {
    // Where the camp fires are.
    constexpr std::array<std::size_t, 5> kEnds{0, 6, 10, 15, 18};
    const std::size_t first = kEnds.at(leg);
    return TerrainField::Trail().subspan(first, kEnds.at(leg + 1) - first + 1);
}

HighCamp BuildHighCamp(const TerrainField& field) {
    HighCamp camp;
    camp.trailhead = field.Ground(TrailLeg(0).front().x, TrailLeg(0).front().y);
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
