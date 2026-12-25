#pragma once

#include "frontier/core/math.h"

#include <span>

namespace frontier {

/// The railway through the desert, as pure functions of position: from the halt near the end of the
/// road, south between the mesas, and over a dry gorge on a wooden bridge. The line never turns
/// back on itself, so every z along it has exactly one x.
class Railway {
public:
    static constexpr float kFirstZ = -240.0F;
    static constexpr float kLastZ = 1260.0F;
    static constexpr float kGorgeZ = 1010.0F;
    static constexpr float kBridgeHalf = 27.0F; ///< Metres to each side of the middle of the gorge.

    /// A place on the line, by the metres from its beginning.
    struct Spot {
        Vec3 position{0.0F};              ///< On top of the rails.
        Vec3 direction{0.0F, 0.0F, 1.0F}; ///< The way the trains go.
    };
    [[nodiscard]] static Spot At(float metres);
    [[nodiscard]] static float Length();
    /// How far along the line the point nearest to a place is.
    [[nodiscard]] static float Along(float x, float z);
    /// Where the bridge begins and ends.
    [[nodiscard]] static float BridgeStart();
    [[nodiscard]] static float BridgeEnd();

    /// Metres to the middle of the track, level with the ground.
    [[nodiscard]] static float Distance(float x, float z);
    /// Shapes the ground: level beside the track, and cut by the gorge.
    [[nodiscard]] static float Shape(float x, float z, float height);
};

} // namespace frontier
