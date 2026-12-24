#pragma once

#include "frontier/gameplay/models.h"

#include <array>
#include <cstdint>

namespace frontier {

/// Who someone is in the realistic cast, in the order of tools/pack_people.py.
enum class Body : std::uint8_t { Rider, Hand, Drover, Marshal, Homesteader, Shopkeeper, kCount };

/// Colours and clothing. Linear albedo. The colours are for the simple people made in code.
struct HumanLook {
    Vec3 skin{0.480F, 0.290F, 0.190F};
    Vec3 hair{0.060F, 0.035F, 0.020F};
    Vec3 hat{0.150F, 0.090F, 0.050F};
    Vec3 shirt{0.420F, 0.370F, 0.300F};
    Vec3 vest{0.130F, 0.075F, 0.045F};
    Vec3 trousers{0.120F, 0.130F, 0.165F};
    Vec3 boots{0.075F, 0.045F, 0.030F};
    bool hasHat{true};
    bool hasVest{true};
    bool hasSkirt{false};
    float height{1.0F}; ///< Multiplies the 1.8 m default.
    Body body{Body::Rider};
    Vec3 dye{0.5F}; ///< Multiplies the cloth's own colour; 0.5 leaves it as it is.
};
[[nodiscard]] HumanLook RandomLook(std::uint64_t seed);

/// What the body is doing. All motion is computed from these values; there are no stored clips.
struct HumanMotion {
    float phase{0.0F};    ///< Walk cycle in radians; two steps per turn.
    float stride{0.0F};   ///< 0 standing, 1 walking, 2 running.
    float airborne{0.0F}; ///< 0 to 1.
    float swimming{0.0F}; ///< 0 to 1.
    float talking{0.0F};  ///< 0 to 1.
    float seconds{0.0F};
    bool riding{false}; ///< Root is then the seat of the saddle.
};
void DrawHuman(DrawList& list, const Pose& root, const HumanLook& look, const HumanMotion& motion);

enum class Species : std::uint8_t { Horse, Stag, Doe };

/// The ground under a horse, relative to its root.
struct Footing {
    std::array<float, 4> hooves{}; ///< Height under each hoof.
    float lift{0.0F};              ///< Height under the middle of the body.
    float slope{0.0F};             ///< Uphill ahead is positive. Radians.
};

struct AnimalMotion {
    float phase{0.0F};   ///< One stride per turn.
    float stride{0.0F};  ///< 0 standing, 1 walking, 2 trotting, 3 galloping.
    float grazing{0.0F}; ///< 0 head up, 1 head down.
    float seconds{0.0F};
    bool saddled{false};
    float speed{0.0F}; ///< Metres per second. Only the realistic horse uses this and the footing.
    Footing footing{};
};
void DrawAnimal(DrawList& list, const Pose& root, Species species, const Vec3& coat,
                const AnimalMotion& motion);

/// Where a rider's seat is, relative to the horse root, for the same motion.
[[nodiscard]] Pose SaddleSeat(const AnimalMotion& motion);

/// Wing beat runs from -1 to 1.
void DrawBird(DrawList& list, const Pose& root, float wingBeat, float scale);

} // namespace frontier
