#include "frontier/gameplay/train.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace frontier {

namespace {

constexpr float kGap = 0.8F;
constexpr std::array<float, Train::kCars> kLengths{9.0F, 5.4F, 12.0F, 10.4F, 11.0F, 10.4F};
constexpr float kPlate = 0.7F; ///< Lies over the gap to the next car.
constexpr float kPull = 0.75F; ///< Metres a second, each second.
constexpr float kStop = 2.3F;
constexpr float kStepUp = 0.8F; ///< What a person can jump.
constexpr float kTrackPiece = 6.0F;
constexpr Vec3 kTimber{0.200F, 0.135F, 0.085F};

/// Metres from the front of the engine to the middle of a car.
float Middle(Train::Car car) {
    float at = kLengths.at(car) * 0.5F;
    for (std::size_t i = 0; i < car; ++i) {
        at += kLengths.at(i) + kGap;
    }
    return at;
}

ModelPart PartOf(Train::Car car) {
    switch (car) {
    case Train::Engine: return ModelPart::Engine;
    case Train::Tender: return ModelPart::Tender;
    case Train::Express: return ModelPart::ExpressCar;
    case Train::Boxcar: return ModelPart::Boxcar;
    default: return ModelPart::FlatCar;
    }
}

std::vector<PlacedShape> ShapesOf(Train::Car car) {
    const float half = kLengths.at(car) * 0.5F;
    std::vector<PlacedShape> shapes;
    const auto box = [&](const Vec3& low, const Vec3& high) {
        shapes.push_back({BoxShape{(high - low) * 0.5F}, (low + high) * 0.5F});
    };
    constexpr float kDeck = Train::kDeck;
    switch (car) {
    case Train::Engine:
        box({-1.45F, 0.5F, 1.4F}, {1.45F, kDeck, half + 0.35F});
        box({-0.80F, 0.9F, -half}, {0.80F, 2.85F, 1.5F});
        box({-1.45F, 0.5F, 1.3F}, {1.45F, 3.55F, 1.5F});
        for (const float side : {-1.0F, 1.0F}) { // The cab is open towards the tender.
            box({(side * 1.40F) - 0.06F, kDeck, 1.5F}, {(side * 1.40F) + 0.06F, 2.25F, 3.6F});
        }
        box({-1.6F, 3.60F, 1.1F}, {1.6F, 3.72F, 3.7F});
        break;
    case Train::Tender: box({-1.35F, 0.5F, -half}, {1.35F, 2.05F, half + kPlate}); break;
    case Train::Express:
    case Train::Boxcar: box({-1.45F, 0.6F, -half}, {1.45F, Train::kRoof, half}); break;
    default:
        box({-1.5F, 0.85F, -half}, {1.5F, kDeck, half});
        box({-0.8F, kDeck - 0.12F, half}, {0.8F, kDeck, half + kPlate});
        box({-0.8F, kDeck + (2.0F * kStepUp) - 0.1F, -half - kPlate},
            {0.8F, kDeck + (2.0F * kStepUp), -half + 0.1F});
        // Freight stacked up against the car in front, as steps to its roof.
        box({-1.48F, kDeck, -half + 0.1F}, {1.48F, kDeck + (2.0F * kStepUp), -half + 1.4F});
        box({-1.48F, kDeck, -half + 1.4F}, {1.48F, kDeck + kStepUp, -half + 2.7F});
        break;
    }
    return shapes;
}

/// Pitch and yaw of something that faces along a direction.
Quat Facing(const Vec3& direction) {
    const float yaw = std::atan2(-direction.x, -direction.z);
    const float pitch = std::asin(std::clamp(direction.y, -1.0F, 1.0F));
    return YawRotation(yaw) * glm::angleAxis(pitch, Vec3{1.0F, 0.0F, 0.0F});
}

} // namespace

BodyTransform Train::OnRails(Car car) const {
    const float middle = front_ - Middle(car);
    const float reach = kLengths.at(car) * 0.32F; // From bogie to bogie.
    const Vec3 ahead = Railway::At(middle + reach).position;
    const Vec3 behind = Railway::At(middle - reach).position;
    return {(ahead + behind) * 0.5F, Facing(glm::normalize(ahead - behind))};
}

Result<void> Train::Place(PhysicsWorld& physics, float metres) {
    state_ = State::Standing;
    front_ = metres;
    speed_ = 0.0F;
    placed_ = false;
    for (std::uint8_t i = 0; i < kCars; ++i) {
        Vehicle& vehicle = cars_.at(i);
        physics.Remove(vehicle.body);
        vehicle = {};
        vehicle.current = vehicle.previous = OnRails(static_cast<Car>(i));
        const auto shape = PhysicsWorld::BuildGeometry(std::nullopt, ShapesOf(static_cast<Car>(i)));
        if (!shape) {
            return std::unexpected(shape.error());
        }
        const auto body = physics.AddMoving(*shape, vehicle.current);
        if (!body) {
            return std::unexpected(body.error());
        }
        vehicle.body = *body;
    }
    placed_ = true;
    return {};
}

void Train::Remove(PhysicsWorld& physics) {
    for (Vehicle& vehicle : cars_) {
        physics.Remove(vehicle.body);
        vehicle = {};
    }
    placed_ = false;
    state_ = State::Standing;
    speed_ = 0.0F;
}

void Train::Start() {
    if (state_ == State::Standing) {
        state_ = State::Running;
    }
}

void Train::Brake() {
    if (state_ == State::Running) {
        state_ = State::Braking;
    }
}

void Train::Step(PhysicsWorld& physics, bool bridge, Effects& effects, float seconds) {
    if (!placed_) {
        return;
    }
    switch (state_) {
    case State::Standing: speed_ = 0.0F; break;
    case State::Running: speed_ = std::min(kSpeed, speed_ + (kPull * seconds)); break;
    case State::Braking:
        speed_ = std::max(0.0F, speed_ - (kStop * seconds));
        if (speed_ <= 0.0F) {
            state_ = State::Standing;
        }
        break;
    case State::Wrecked: break; // What still rolls, rolls on, over the edge.
    }
    front_ += speed_ * seconds;
    rolled_ = std::fmod(rolled_ + (speed_ * seconds), 1000.0F);
    const float edge = Railway::BridgeStart() + 9.0F;
    for (std::uint8_t i = 0; i < kCars; ++i) {
        const auto car = static_cast<Car>(i);
        Vehicle& vehicle = cars_.at(i);
        vehicle.previous = vehicle.current;
        if (vehicle.loose) {
            vehicle.current = physics.Transform(vehicle.body).value_or(vehicle.current);
            continue;
        }
        const BodyTransform next = OnRails(car);
        if (!bridge && speed_ > 0.0F && front_ - Middle(car) > edge) {
            // Its own weight takes it from here.
            const Vec3 forward = next.rotation * Vec3{0.0F, 0.0F, -1.0F};
            const Vec3 sideways = next.rotation * Vec3{1.0F, 0.0F, 0.0F};
            const Vec3 half{1.35F, i == Flat || i == Tail ? 0.4F : 1.4F,
                            (kLengths.at(i) * 0.5F) - 0.2F};
            physics.Remove(vehicle.body);
            const auto body = physics.AddDynamic(
                {.shape = BoxShape{half},
                 .position = next.position + Vec3{0.0F, 0.7F + half.y, 0.0F},
                 .rotation = next.rotation,
                 .mass = 9000.0F,
                 .velocity = forward * speed_,
                 .spin = (sideways * -0.55F) + (forward * (i % 2 == 0 ? 0.5F : -0.4F))});
            vehicle.body = body.value_or(BodyHandle{});
            vehicle.loose = true;
            state_ = State::Wrecked;
            vehicle.current = {next.position + Vec3{0.0F, 0.7F + half.y, 0.0F}, next.rotation};
            vehicle.previous = vehicle.current;
            effects.Shake(0.7F);
            continue;
        }
        vehicle.current = next;
        physics.MoveTo(vehicle.body, next, seconds);
    }

    smoke_ -= seconds * (0.25F + (speed_ / kSpeed));
    if (smoke_ <= 0.0F && !cars_[Engine].loose) {
        smoke_ = 0.16F;
        effects.Smoke(On(Engine, {0.0F, 4.3F, -3.4F}).position,
                      (Velocity() * 0.55F) + Vec3{0.0F, 3.4F, 0.0F});
    }
    if (state_ == State::Braking && speed_ > 0.3F) {
        for (const float side : {-0.75F, 0.75F}) {
            for (const Car car : {Engine, Express, Boxcar}) {
                effects.Sparks(On(car, {side, 0.05F, 2.0F}).position, Velocity());
            }
        }
        effects.Shake(0.03F);
    }
}

Pose Train::On(Car car, const Vec3& local) const {
    const Vehicle& vehicle = cars_.at(car);
    return Pose{vehicle.current.position, vehicle.current.rotation} * Pose{local};
}

Vec3 Train::Velocity() const {
    return Railway::At(front_ - Middle(Express)).direction * speed_;
}

std::optional<Train::Car> Train::CarUnder(const Vec3& at) const {
    for (std::uint8_t i = 0; i < kCars && placed_; ++i) {
        const Vehicle& vehicle = cars_.at(i);
        const Vec3 local =
            glm::conjugate(vehicle.current.rotation) * (at - vehicle.current.position);
        if (!vehicle.loose && std::abs(local.x) < 1.9F && local.y > 1.0F && local.y < 6.5F &&
            std::abs(local.z) < (kLengths.at(i) + kGap) * 0.5F) {
            return static_cast<Car>(i);
        }
    }
    return std::nullopt;
}

std::optional<Vec3> Train::Landing(const Vec3& from) const {
    for (const Car car : {Tail, Flat}) {
        const Vehicle& vehicle = cars_.at(car);
        const Vec3 local =
            glm::conjugate(vehicle.current.rotation) * (from - vehicle.current.position);
        const float half = kLengths.at(car) * 0.5F;
        // From beside the car, or from right behind the last one.
        const bool beside = std::abs(local.x) > 1.5F && local.z < half + 1.5F;
        const bool behind = car == Tail && local.z > half - 0.3F && local.z < half + 3.8F;
        if (placed_ && !vehicle.loose && (beside || behind) && std::abs(local.x) < 5.2F &&
            std::abs(local.y) < 2.5F && local.z > -half) {
            // Clear of the freight at the front of the car.
            return On(car, {0.0F, kDeck + 0.05F, std::clamp(local.z, 3.4F - half, half - 1.0F)})
                .position;
        }
    }
    return std::nullopt;
}

void Train::Draw(DrawList& list, float alpha) const {
    for (std::uint8_t i = 0; i < kCars && placed_; ++i) {
        const Vehicle& vehicle = cars_.at(i);
        const bool low = i == Flat || i == Tail;
        // The body of a wreck lies around its middle, not on the rails.
        const Vec3 foot{0.0F, vehicle.loose ? -0.7F - (low ? 0.4F : 1.4F) : 0.0F, 0.0F};
        const Pose at =
            Pose{glm::mix(vehicle.previous.position, vehicle.current.position, alpha),
                 glm::slerp(vehicle.previous.rotation, vehicle.current.rotation, alpha)} *
            Pose{foot};
        list.Add(PartOf(static_cast<Car>(i)), at);
        const auto wheels = [&](float z, float radius) {
            const Quat turn = glm::angleAxis(-rolled_ / radius, Vec3{1.0F, 0.0F, 0.0F});
            list.Add(ModelPart::TrainWheels, at * Pose{{0.0F, radius, z}, turn}, Vec3{0.5F},
                     {1.0F, radius, radius});
        };
        if (i == Engine) {
            wheels(-3.4F, 0.38F);
            wheels(-2.5F, 0.38F);
            wheels(-0.6F, 0.78F);
            wheels(1.2F, 0.78F);
            // The rod between the driving wheels goes round with them.
            const float turn = -rolled_ / 0.78F;
            for (const float side : {-1.0F, 1.0F}) {
                const Vec3 crank{side * 0.95F, 0.78F + (0.32F * std::cos(turn)),
                                 0.3F + (0.32F * std::sin(turn))};
                list.Add(ModelPart::Bolt, at * Pose{crank}, Vec3{0.32F}, {0.06F, 0.10F, 2.1F});
            }
            continue;
        }
        const float bogie = (kLengths.at(i) * 0.5F) - 1.5F;
        for (const float end : {-bogie, bogie}) {
            wheels(end - 0.55F, 0.40F);
            wheels(end + 0.55F, 0.40F);
        }
    }
}

std::vector<Thing> BuildBridge() {
    std::vector<Thing> things;
    const float start = Railway::BridgeStart();
    const float length = Railway::BridgeEnd() - start;
    const auto beam = [&](const Pose& at, const Vec3& size, float shade) {
        const BodyTransform place{at.position, at.rotation};
        things.push_back({.kind = ThingKind::Beam,
                          .current = place,
                          .previous = place,
                          .size = size,
                          .tint = kTimber * shade,
                          .structure = kBridgeStructure});
    };
    constexpr int kBents = 7;
    const float bay = length / static_cast<float>(kBents - 1);
    for (int i = 0; i < kBents; ++i) {
        const Railway::Spot spot = Railway::At(start + (static_cast<float>(i) * bay));
        const Pose at{spot.position, Facing(spot.direction)};
        const float shade = 0.9F + (0.12F * static_cast<float>(i % 3));
        // The deck, wide enough for a horse.
        if (i + 1 < kBents) {
            for (const float side : {-0.95F, 0.0F, 0.95F}) {
                beam(at * Pose{{side, -0.32F, -bay * 0.5F}}, {0.93F, 0.30F, bay - 0.02F},
                     shade + (0.1F * side));
            }
        }
        if (i == 0 || i + 1 == kBents) {
            continue; // Rests on the bank.
        }
        beam(at * Pose{{0.0F, -0.67F, 0.0F}}, {4.0F, 0.36F, 0.42F}, shade * 0.8F);
        constexpr float kLeg = 12.4F;
        for (const float side : {-1.0F, 1.0F}) {
            for (const float foot : {0.6F, 1.5F}) {
                const float lean = side * foot * 0.10F;
                beam(at * Pose{{side * (foot + 0.55F), -0.85F - (kLeg * 0.5F), 0.0F},
                               glm::angleAxis(lean, Vec3{0.0F, 0.0F, 1.0F})},
                     {0.34F, kLeg, 0.34F}, shade);
            }
            beam(at * Pose{{0.0F, -5.6F, side * 0.24F},
                           glm::angleAxis(side * 0.46F, Vec3{0.0F, 0.0F, 1.0F})},
                 {0.14F, 9.0F, 0.12F}, shade * 1.1F);
        }
    }
    return things;
}

std::vector<Vec3> BridgeCharges() {
    std::vector<Vec3> charges;
    for (const float share : {0.18F, 0.5F, 0.82F}) {
        charges.push_back(
            Railway::At(std::lerp(Railway::BridgeStart(), Railway::BridgeEnd(), share)).position -
            Vec3{0.0F, 2.2F, 0.0F});
    }
    return charges;
}

void DrawTrack(DrawList& list, const Vec3& eye, bool bridge) {
    constexpr float kReach = 420.0F;
    if (Railway::Distance(std::clamp(eye.x, 701.0F, 1499.0F), eye.z) > kReach) {
        return;
    }
    const float nearest = Railway::Along(eye.x, eye.z);
    const auto last = static_cast<int>(Railway::Length() / kTrackPiece);
    const int from = std::max(0, static_cast<int>((nearest - kReach) / kTrackPiece));
    const int to = std::min(last, static_cast<int>((nearest + kReach) / kTrackPiece));
    for (int i = from; i < to; ++i) {
        const float middle = (static_cast<float>(i) + 0.5F) * kTrackPiece;
        if (!bridge && middle > Railway::BridgeStart() && middle < Railway::BridgeEnd()) {
            continue;
        }
        const Railway::Spot spot = Railway::At(middle);
        list.Add(ModelPart::Track, {spot.position, Facing(spot.direction)});
    }
}

Halt FindHalt() {
    const Railway::Spot platform = Railway::At(36.0F);
    const Railway::Spot tank = Railway::At(66.0F);
    const auto aside = [](const Railway::Spot& spot, float metres) {
        const Vec3 right = glm::normalize(glm::cross(spot.direction, Vec3{0.0F, 1.0F, 0.0F}));
        return spot.position + (right * metres) - Vec3{0.0F, 0.35F, 0.0F};
    };
    // On the east side, so that the west stays free for whoever rides up.
    return {.platform = aside(platform, -3.7F),
            .yaw = std::atan2(-platform.direction.x, -platform.direction.z),
            .tank = aside(tank, -4.2F)};
}

std::vector<PlacedShape> HaltColliders() {
    const Halt halt = FindHalt();
    return {{BoxShape{{1.5F, 0.6F, 9.0F}}, halt.platform + Vec3{0.0F, 0.4F, 0.0F},
             YawRotation(halt.yaw)},
            {CylinderShape{1.5F, 1.2F}, halt.tank + Vec3{0.0F, 5.2F, 0.0F}},
            {BoxShape{{1.1F, 2.0F, 1.1F}}, halt.tank + Vec3{0.0F, 2.0F, 0.0F}}};
}

void DrawHalt(DrawList& list) {
    const Halt halt = FindHalt();
    const Pose platform{halt.platform, YawRotation(halt.yaw)};
    for (int i = 0; i < 6; ++i) {
        const float x = (static_cast<float>(i) - 2.5F) * 0.5F;
        list.Add(ModelPart::Beam, platform * Pose{{x, 0.93F, 0.0F}},
                 kTimber * (1.3F + (0.12F * static_cast<float>(i % 3))), {0.48F, 0.14F, 18.0F});
    }
    for (int i = 0; i < 5; ++i) {
        const float z = (static_cast<float>(i) - 2.0F) * 4.2F;
        list.Add(ModelPart::Beam, platform * Pose{{0.0F, 0.4F, z}}, kTimber, {2.8F, 0.95F, 0.22F});
        list.Add(ModelPart::Beam, platform * Pose{{1.35F, 2.3F, z}}, kTimber * 1.1F,
                 {0.16F, 2.7F, 0.16F});
    }
    list.Add(ModelPart::Beam,
             platform * Pose{{0.55F, 3.7F, 0.0F}, glm::angleAxis(0.12F, Vec3{0.0F, 0.0F, 1.0F})},
             kTimber * 0.8F, {2.6F, 0.09F, 18.6F});
    list.Add(ModelPart::WaterTank, {halt.tank, YawRotation(halt.yaw)});
}

} // namespace frontier
