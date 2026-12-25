// The third story: the last train out of the desert, and the bridge it must not reach.

#include "frontier/gameplay/game.h"

#include <algorithm>
#include <cmath>

namespace frontier {

namespace {

constexpr std::string_view kVane = "Hollis Vane";
constexpr std::string_view kCole = "Silas Cole";
constexpr std::string_view kTully = "Boone Tully";
constexpr std::string_view kYou = "You";

constexpr std::array kHeat{
    Line{kYou, "Not a breath of wind, and the sand too hot to touch. There is water at the halt."}};
constexpr std::array kLeaving{
    Line{kVane, "That's the rider! Go! Go, damn you, and don't stop for anything!"},
    Line{kYou, "And here comes the dust. Get alongside the last car, and jump."}};
constexpr std::array kColeRides{
    Line{kCole, "I robbed that wagon for him. Let me help you rob him back."},
    Line{kCole, "You take the roofs. I will keep their heads down from here."}};
constexpr std::array kAboard{Line{kYou, "Forward, over the roofs. The brake is in the engine."}};
constexpr std::array kTullyAboard{
    Line{kTully, "You left me to freeze up there! I walked down that mountain on my hate!"},
    Line{kYou, "Then you know how to climb down off a train."}};
constexpr std::array kVaneBeaten{
    Line{kVane, "Don't shoot. Please. I only wanted to be gone before it went up."},
    Line{kYou, "Before what went up?"},
    Line{kVane, "The bridge. The fuse is lit. I was not going to be on this side of it."}};
constexpr std::array kBraking{Line{kYou, "Hold. Hold, you iron devil."}};
constexpr std::array kBlown{Line{kYou, "There goes the bridge. With us on it, a minute from now."}};
constexpr std::array kChoice{
    Line{kVane, "There is forty thousand in the express car. Take half. Take all of it. Nobody "
                "would ever know."},
    Line{kYou, "I would."}};

constexpr std::array kTaken{Line{kYou, "On your feet. You can explain it to the town. All of it, "
                                       "and slowly."}};
constexpr std::array kWalks{
    Line{kYou, "The money stays. The papers stay. You go, on that horse, and you never put your "
               "name to anything here again."},
    Line{kVane, "You are a fool, rider."}, Line{kYou, "I have been called worse by better."}};
constexpr std::array kShot{Line{kYou, "Forty thousand dollars. It does not weigh much."}};
constexpr std::array kGoneOver{Line{kYou, "He never saw the end of it. The money did not burn, at "
                                          "least. Let's get it home."}};

constexpr float kNear = 420.0F;   ///< The train and its crew are there from here on.
constexpr float kDeparts = 95.0F; ///< How near the player gets before they set off.
constexpr float kOpensFire = 42.0F;
constexpr float kHardLanding = 6.0F; ///< Metres a second.
constexpr float kLeverReach = 2.0F;

} // namespace

bool Game::Aboard() const {
    return !mounted_ && player_ && train_.CarUnder(player_->Current().position).has_value();
}

bool Game::Carried(const Vec3& at) const {
    return collision_->Ready(at) || train_.CarUnder(at).has_value();
}

bool Game::BridgeStands() const {
    return fight_.Loose().Stands(kBridgeStructure);
}

void Game::SetBridge(bool stands) {
    fight_.Loose().Clear(collision_->Physics(), [](const Thing& thing) {
        const Vec3& at = thing.current.position;
        return thing.kind == ThingKind::Beam &&
               (thing.structure == kBridgeStructure ||
                (at.x > 1100.0F && std::abs(at.z - Railway::kGorgeZ) < 90.0F));
    });
    if (stands) {
        for (const Thing& thing : BuildBridge()) {
            fight_.Loose().Add(thing);
        }
    }
}

void Game::SetRailway() {
    // Everything here follows from the stage, so none of it has to be saved.
    const Quest::Stage stage = quest_.GetStage();
    PhysicsWorld& physics = collision_->Physics();
    const bool over = stage >= Quest::Stage::Payroll;
    SetBridge(!over);
    blown_ = over;
    fuse_ = lost_ = 0.0F;
    toldVane_ = false;
    if (stage < Quest::Stage::RideEast) {
        train_.Remove(physics);
        return;
    }
    const float at = over ? Railway::BridgeStart() - 9.0F : Train::kHaltAt;
    if (auto placed = train_.Place(physics, at); !placed) {
        logger_.Write(LogLevel::Error, "world", "the train could not be set up",
                      {{"reason", Describe(placed.error())}});
    }
}

Result<void> Game::PrepareTrain() {
    PhysicsWorld& physics = collision_->Physics();
    using Fate = Quest::Fate;
    const Fate cole = quest_.ColesFate();
    const bool friendly = cole == Fate::Captured || cole == Fate::Released;
    if (quest_.GetStage() == Quest::Stage::Payroll) {
        return fight_.PrepareParty(physics,
                                   {.captive = quest_.VanesFate() == Fate::Captured
                                                   ? std::optional(Chief::Vane)
                                                   : std::nullopt,
                                    .cole = friendly},
                                   PlayerPosition());
    }
    const float front = train_.Front();
    fight_.Loose().Clear(physics, [front](const Thing& thing) { // Freight from the last try.
        const Vec3& at = thing.current.position;
        return thing.structure == 0 && Railway::Distance(at.x, at.z) < 40.0F &&
               Railway::Along(at.x, at.z) < front + 60.0F;
    });
    SetRailway();
    fight_.SetSite(BuildTrainSite(*field_, train_,
                                  {.tully = quest_.TullysFate() == Fate::Released,
                                   .warned = quest_.TullysFate() == Fate::Captured,
                                   .cole = friendly}));
    return fight_.Prepare(physics);
}

void Game::StepTrain(float step) {
    if (!train_.Placed()) {
        return;
    }
    PhysicsWorld& physics = collision_->Physics();
    const bool before = train_.GetState() == Train::State::Wrecked;
    const bool rode = Aboard();
    train_.Step(physics, !blown_, fight_.Sights(), step);
    if (rode && !Aboard() && train_.GetState() == Train::State::Wrecked) {
        KnockDown(Vec3{0.0F, 2.5F, 0.0F}, false, true); // Their car has just gone over the edge.
    }

    const bool running =
        quest_.GetStage() == Quest::Stage::Boarding || quest_.GetStage() == Quest::Stage::Roofs;
    const bool halted = running && braked_ && train_.GetState() == Train::State::Standing;
    fuse_ = halted ? fuse_ + step : 0.0F;
    if (!blown_ && running && (fuse_ > 1.6F || train_.Front() > Railway::BridgeStart() + 2.0F)) {
        blown_ = true;
        for (const Vec3& at : BridgeCharges()) {
            fight_.Loose().Explode(physics, at, fight_.Sights());
        }
        fight_.Sights().Shake(0.35F); // Felt all along the rails.
        slow_ = std::max(slow_, 1.8F);
        if (halted) {
            Tell(kBlown);
        }
    }
    if (train_.GetState() == Train::State::Wrecked) {
        lost_ += step;
        if (!before) {
            slow_ = std::max(slow_, 2.2F);
        }
        if (lost_ > 8.5F && !fall_) {
            Rewind("Too late. It went over with everything on it. Again, and faster.");
        }
    }
}

void Game::StepLastTrain(float step) {
    using Stage = Quest::Stage;
    using Phase = Gunfight::Phase;
    const Stage stage = quest_.GetStage();
    if (stage < Stage::RideEast || stage == Stage::Finished) {
        return;
    }
    const bool ready = prepared_ && fight_.Site().chief == Chief::Vane;
    if (stage == Stage::Payroll) {
        if (!prepared_) {
            PrepareFight();
        }
        return;
    }
    const Vec3 at = PlayerPosition();
    const float distance = glm::distance(at, train_.On(Train::Tail, Vec3{0.0F}).position);
    if (stage == Stage::RideEast) {
        if (!ready) {
            if (!train_.Placed()) {
                SetRailway(); // It can be seen from far away.
            }
            if (glm::distance(at, Railway::At(Train::kHaltAt).position) > kNear) {
                return; // Still on the road.
            }
            PrepareFight();
            weather_.Summon("heat");
            Tell(kHeat);
        } else if (distance < kDeparts || (noise_ > 0.0F && distance < kDeparts * 2.0F)) {
            checkpoint_ = Checkpoint{player_->Current(), horse_->Current(), mounted_};
            quest_.CatchTrain();
            train_.Start();
            ++horns_;
            braked_ = false;
            weather_.Summon("dust");
            std::vector<Line> lines(kLeaving.begin(), kLeaving.end());
            if (fight_.Outlaws().Waiting(Friend::Cole)) {
                fight_.Join(collision_->Physics(), Friend::Cole);
                lines.insert(lines.end(), kColeRides.begin(), kColeRides.end());
            }
            Tell(lines);
        }
        return;
    }
    const Phase phase = fight_.GetPhase();
    ride_ = stage == Stage::Boarding ? ride_ + step : 0.0F;
    if (phase == Phase::Waiting && (distance < kOpensFire || noise_ > 0.0F || ride_ > 14.0F)) {
        fight_.Attack();
    }
    if (stage == Stage::Boarding && Aboard()) {
        quest_.BoardTrain();
        if (quest_.TullysFate() == Quest::Fate::Released) {
            Tell(kTullyAboard);
        } else {
            Tell(kAboard);
        }
    }
    const bool beaten = fight_.Outlaws().LeaderMood() == Gang::Mood::Beaten;
    if (beaten && !toldVane_ && !braked_) {
        toldVane_ = true;
        Tell(kVaneBeaten);
    }
    // First the train has to stand, then everybody has to give up.
    if (stage == Stage::Roofs && braked_ && blown_ && train_.GetState() == Train::State::Standing &&
        (phase == Phase::Beaten || phase == Phase::Dead)) {
        quest_.BeginReckoning();
        if (phase == Phase::Beaten) {
            Tell(kChoice);
        }
    }
    if (quest_.GetStage() == Stage::Brink && fight_.GetPhase() == Phase::Dead) {
        Judge(Quest::Fate::Killed);
    }
}

void Game::TellVane(Quest::Fate fate) {
    if (fate == Quest::Fate::Killed) {
        // By the player's hand after he had given up, or earlier, in the shooting.
        Tell(toldVane_ ? std::span<const Line>(kShot) : std::span<const Line>(kGoneOver));
        return;
    }
    const bool captive = fate == Quest::Fate::Captured;
    fight_.Release(collision_->Physics(), captive);
    Tell(captive ? std::span<const Line>(kTaken) : std::span<const Line>(kWalks));
}

bool Game::LeverInReach() const {
    return quest_.GetStage() == Quest::Stage::Roofs && train_.GetState() == Train::State::Running &&
           Aboard() && glm::distance(player_->Current().position, train_.Lever()) < kLeverReach;
}

void Game::PullBrake() {
    train_.Brake();
    ++horns_;
    braked_ = true;
    Tell(kBraking);
}

std::optional<Vec3> Game::LeapTarget() const {
    const Quest::Stage stage = quest_.GetStage();
    if ((stage != Quest::Stage::Boarding && stage != Quest::Stage::Roofs) || Aboard()) {
        return std::nullopt;
    }
    return train_.Landing(PlayerPosition());
}

void Game::LeapAboard() {
    const auto target = LeapTarget();
    if (!target) {
        return;
    }
    constexpr float kSeconds = 0.6F;
    constexpr float kFall = 18.0F; // As in the physics.
    const Vec3 from = PlayerPosition() + Vec3{0.0F, mounted_ ? 1.0F : 0.1F, 0.0F};
    const Vec3 offset = *target - from;
    const Vec3 train = train_.Velocity();
    const Vec3 leap = train + (Vec3{offset.x, 0.0F, offset.z} / kSeconds) +
                      Vec3{0.0F, (offset.y / kSeconds) + (0.5F * kFall * kSeconds), 0.0F};
    player_->Launch(collision_->Physics(), {from, YawOf({train.x, train.z + 0.001F})}, leap,
                    {train.x, train.z});
    mounted_ = false;
}

void Game::LandHard() {
    if (fall_ || player_->Impact() < kHardLanding) {
        return;
    }
    KnockDown({0.0F, 1.5F, 0.0F}, false, false);
    ++hurts_;
    if (vitality_.Health() > 30.0F) {
        vitality_.Hurt(14.0F);
    }
}

Vec2 Game::RoofWind() const {
    // Never in the middle of a jump, which nobody could plan for.
    if (train_.GetState() != Train::State::Running || !Aboard() || !player_->Grounded()) {
        return Vec2{0.0F};
    }
    const auto t = static_cast<float>(std::fmod(seconds_, 1000.0));
    const float gust = std::max(0.0F, std::sin(t * 0.9F) * std::sin((t * 0.37F) + 1.0F));
    const Vec2 wind = weather_.Wind();
    const float speed = glm::length(wind);
    return speed < 1.0F ? Vec2{0.0F} : wind / speed * (gust * weather_.Current().dust * 0.6F);
}

void Game::DrawRailway(float alpha) {
    DrawTrack(draws_, camera_.position, !blown_);
    DrawHalt(draws_);
    train_.Draw(draws_, alpha);
}

} // namespace frontier
