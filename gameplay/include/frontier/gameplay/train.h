#pragma once

#include "frontier/gameplay/effects.h"
#include "frontier/gameplay/railway.h"
#include "frontier/gameplay/wreckage.h"
#include "frontier/physics/physics_world.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace frontier {

/// The train on the desert line. People can walk on it while it moves. It knows nothing of the
/// story.
class Train {
public:
    /// From the front to the back.
    enum Car : std::uint8_t { Engine, Tender, Express, Flat, Boxcar, Tail, kCars };
    enum class State : std::uint8_t {
        Standing, ///< At the halt, or wherever the brake has stopped it.
        Running,
        Braking,
        Wrecked ///< Over the edge, where the bridge was.
    };
    static constexpr float kSpeed = 8.6F;
    static constexpr float kDeck = 1.25F; ///< Of the flat cars and the cab, above the rails.
    static constexpr float kRoof = 3.6F;
    static constexpr float kHaltAt = 74.0F; ///< Where the front of the engine waits.

    /// Puts it on the rails, standing, with the front of the engine `metres` along the line.
    [[nodiscard]] Result<void> Place(PhysicsWorld& physics, float metres);
    void Remove(PhysicsWorld& physics);
    [[nodiscard]] bool Placed() const noexcept { return placed_; }
    void Start();
    void Brake();
    /// `bridge` is false once there is nothing left to carry it across.
    void Step(PhysicsWorld& physics, bool bridge, Effects& effects, float seconds);

    [[nodiscard]] State GetState() const noexcept { return state_; }
    [[nodiscard]] float Speed() const noexcept { return speed_; }
    [[nodiscard]] float Front() const noexcept { return front_; }
    /// The car somebody is on, or in the air above.
    [[nodiscard]] std::optional<Car> CarUnder(const Vec3& at) const;
    /// Where somebody beside the train would land if they jumped aboard now.
    [[nodiscard]] std::optional<Vec3> Landing(const Vec3& from) const;
    /// A place on a car: x to the right, y up from the rails, z towards the back.
    [[nodiscard]] Pose On(Car car, const Vec3& local) const;
    [[nodiscard]] Vec3 Velocity() const;
    /// Where the brake is.
    [[nodiscard]] Vec3 Lever() const { return On(Engine, {0.0F, kDeck, 2.9F}).position; }

    void Draw(DrawList& list, float alpha) const;

private:
    struct Vehicle {
        BodyHandle body;
        BodyTransform current;
        BodyTransform previous;
        bool loose{false}; ///< Off the rails, and falling.
    };
    [[nodiscard]] BodyTransform OnRails(Car car) const;

    std::array<Vehicle, kCars> cars_;
    State state_{State::Standing};
    float front_{kHaltAt};
    float speed_{0.0F};
    float rolled_{0.0F}; ///< Turns the wheels.
    float smoke_{0.0F};
    bool placed_{false};
};

inline constexpr std::uint32_t kBridgeStructure = 3;
/// The timbers of the bridge over the gorge, which all fall when one of them gives way.
[[nodiscard]] std::vector<Thing> BuildBridge();
/// Charges tied to its legs.
[[nodiscard]] std::vector<Vec3> BridgeCharges();
/// Draws rails and sleepers near the camera, except where the bridge is gone.
void DrawTrack(DrawList& list, const Vec3& eye, bool bridge);

/// The halt where the trains wait: a platform and a water tank.
struct Halt {
    Vec3 platform{0.0F};
    float yaw{0.0F};
    Vec3 tank{0.0F}; ///< Its foot. Water drips from the spout.
};
[[nodiscard]] Halt FindHalt();
[[nodiscard]] std::vector<PlacedShape> HaltColliders();
void DrawHalt(DrawList& list);

} // namespace frontier
