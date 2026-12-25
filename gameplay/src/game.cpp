#include "frontier/gameplay/game.h"

#include "frontier/core/json.h"
#include "frontier/gameplay/fly_camera.h"
#include "frontier/gameplay/prop_meshes.h"

#include <cmath>
#include <numbers>
#include <utility>

namespace frontier {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kTalkReach = 2.6F;
constexpr float kPickupReach = 2.2F;
constexpr float kMountReach = 2.9F;
constexpr Vec3 kHorseCoat{0.215F, 0.105F, 0.055F};
constexpr float kJudgeReach = 6.0F;
constexpr float kAmbushRange = 66.0F;
constexpr float kAimedLook = 0.6F; ///< Slower turning, for a steadier hand.
constexpr float kSlowMotion = 0.28F;

constexpr std::string_view kCole = "Silas Cole";
constexpr std::string_view kYou = "You";
constexpr std::array kFound{
    Line{kYou, "Bullet holes, all down this side. This wagon never broke down."},
    Line{kYou, "And a box of the rail camp's dynamite. Whoever did this missed something."}};
constexpr std::array kWarning{
    Line{kCole, "That is far enough, rider."},
    Line{kCole, "One of those letters has my name in it. Leave the satchel in the road and go."},
    Line{kYou, "The wagon did not break down, did it?"}, Line{kCole, "No. It did not."}};
constexpr std::array kRunning{Line{kCole, "Hold them here! Hold them!"},
                              Line{kYou, "Not this time, Cole."}};
constexpr std::array kBeaten{Line{kCole, "Go on, then. You have read it. You know what I am."},
                             Line{kYou, "I have not read anything. It is not my letter."},
                             Line{kCole, "It is from my sister. She wrote to the marshal, so I "
                                         "would be stopped before I did worse."},
                             Line{kCole, "She was always the one with sense."}};
constexpr std::array kCaptured{Line{kYou, "You can tell her so yourself. Get on the horse."},
                               Line{kCole, "That is fair. That is more than fair."}};
constexpr std::array kReleased{Line{kYou, "Ride east. Give back what you took. And write to her."},
                               Line{kCole, "You would trust me to do that?"},
                               Line{kYou, "No. But she would."}};
constexpr std::array kKilled{Line{kYou, "..."}, Line{kYou, "He had stopped fighting."}};

/// 0 by day, 1 when lamps should burn.
float LampLevel(double hour) {
    const auto sun = static_cast<float>(std::sin((hour - 6.0) / 12.0 * std::numbers::pi));
    return 1.0F - Smoothstep(-0.02F, 0.20F, sun);
}

/// Degrees clockwise from north, which is -Z.
double Bearing(const Vec2& direction) {
    const double degrees = glm::degrees(
        std::atan2(static_cast<double>(direction.x), -static_cast<double>(direction.y)));
    return degrees < 0.0 ? degrees + 360.0 : degrees;
}

HumanLook PlayerLook() {
    return {.skin = {0.430F, 0.255F, 0.165F},
            .hair = {0.075F, 0.040F, 0.022F},
            .hat = {0.190F, 0.115F, 0.065F},
            .shirt = {0.110F, 0.165F, 0.215F},
            .vest = {0.170F, 0.090F, 0.050F},
            .trousers = {0.150F, 0.130F, 0.105F}};
}

} // namespace

Game::Game(const RuntimeConfig& config, Logger& logger)
    : config_(config), logger_(logger), flying_(config.camera == "fly"),
      field_(std::make_shared<const TerrainField>()), town_(BuildSettlement(*field_)),
      buildingBounds_(town_.buildings.ComputeBounds()), wagonBounds_(town_.wagon.ComputeBounds()),
      mineBounds_(town_.mine.ComputeBounds()), view_(field_), creatures_(field_, town_),
      weather_(config.weather), quest_(town_), fight_(field_), look_(PlayerLook()),
      hour_(config.startHour) {
    if (config.figures) {
        figure_.emplace();
    }
    fight_.SetShape({.seat = [this](const AnimalMotion& motion) { return Seat(motion); },
                     .muzzle = [this](const HumanDraw& person) { return Muzzle(person); }});
}

void Game::OnStart() {
    camera_.nearPlane = 0.2F;
    camera_.farPlane = 6000.0F;
    camera_.position = field_->Ground(-20.0F, 190.0F) + Vec3{0.0F, 6.0F, 0.0F};

    auto collision = CollisionWorld::Create(field_, town_);
    if (!collision) {
        logger_.Write(LogLevel::Error, "world", "physics could not start",
                      {{"reason", Describe(collision.error())}});
        flying_ = true;
        return;
    }
    collision_ = std::move(*collision);
    const auto walker = [&](const Walker::Tuning& tuning, const Motion& start) {
        auto created = Walker::Create(collision_->Physics(), tuning, start);
        return created ? std::make_unique<Walker>(*created) : nullptr;
    };
    player_ = walker(HumanTuning(), {town_.playerStart, town_.playerYaw});
    horse_ = walker(HorseTuning(), {town_.horseStart, town_.horseYaw});
    if (!player_ || !horse_) {
        logger_.Write(LogLevel::Error, "world", "characters could not be created", {});
        flying_ = true;
        return;
    }
    follow_.Reset(town_.playerYaw);
    for (const Vec3& at : town_.crates) {
        const BodyTransform start{at, YawRotation(at.x)};
        fight_.Loose().Add({.kind = ThingKind::Crate, .current = start, .previous = start});
    }
    for (const Vec3& at : town_.barrels) {
        const BodyTransform start{at};
        fight_.Loose().Add({.kind = ThingKind::Barrel, .current = start, .previous = start});
    }
    SetRailway();
}

const Vec3& Game::PlayerPosition() const {
    if (flying_ || !player_ || !horse_) {
        return camera_.position;
    }
    return mounted_ ? horse_->Current().position : player_->Current().position;
}

void Game::OnFrame(const InputState& input, double deltaSeconds) {
    input_ = portrait_ ? InputState{} : input;
    frameSeconds_ = static_cast<float>(deltaSeconds);
    if (portrait_) {
        return;
    }
    if (flying_) {
        UpdateFlyCamera(camera_, input, frameSeconds_,
                        field_->Height(camera_.position.x, camera_.position.z));
        return;
    }
    const float keys =
        (input.IsDown(Key::Left) ? 1.0F : 0.0F) - (input.IsDown(Key::Right) ? 1.0F : 0.0F);
    const float look = kLookRadiansPerPixel * (Aiming() ? kAimedLook : 1.0F);
    follow_.Turn((keys * 1.9F * frameSeconds_) - (input.pointerDeltaX * look),
                 -input.pointerDeltaY * look);
    follow_.Zoom(input.wheelDelta);
    // Kept until a fixed step uses them, because a frame may run none.
    jumpQueued_ = jumpQueued_ || input.WasPressed(Key::Space);
    interactQueued_ = interactQueued_ || input.WasPressed(Key::E);
    whistleQueued_ = whistleQueued_ || input.WasPressed(Key::H);
    fireQueued_ = fireQueued_ || input.clicked || input.WasPressed(Key::F);
    reloadQueued_ = reloadQueued_ || input.WasPressed(Key::R);
    weatherQueued_ = weatherQueued_ || input.WasPressed(Key::T);
    throwQueued_ = throwQueued_ || input.WasPressed(Key::G);
    otherQueued_ = otherQueued_ || input.WasPressed(Key::Q);
}

MoveIntent Game::Intent() const {
    if (dialog_) {
        return {};
    }
    const auto down = [this](Key a, Key b) {
        return input_.IsDown(a) || input_.IsDown(b) ? 1.0F : 0.0F;
    };
    const float forward = down(Key::W, Key::Up) - down(Key::S, Key::Down);
    const float right = down(Key::D, Key::D) - down(Key::A, Key::A);
    const float yaw = follow_.Yaw();
    const Vec2 ahead{-std::sin(yaw), -std::cos(yaw)};
    const Vec2 aside{std::cos(yaw), -std::sin(yaw)};
    Vec2 direction = (ahead * forward) + (aside * right);
    const float length = glm::length(direction);
    if (length > 1.0F) {
        direction /= length;
    }
    MoveIntent intent{
        .direction = direction, .run = input_.IsDown(Key::Shift), .jump = jumpQueued_};
    if (aim_ > 0.0F && !mounted_) {
        intent.facing = yaw; // Eyes and revolver stay on the target.
        intent.run = intent.run && !Aiming();
    }
    return intent;
}

bool Game::MayShoot() const {
    return quest_.GetStage() != Quest::Stage::MeetMarshal && !dialog_ && !fall_ && rise_ >= 1.0F &&
           !(mounted_ ? horse_->Swimming() : player_->Swimming());
}

bool Game::Aiming() const {
    // Beside a beaten Cole, Q lets him go instead.
    return MayShoot() &&
           (input_.secondaryDown || (action_ != Action::Judge && input_.IsDown(Key::Q)));
}

void Game::Say(std::string_view speaker, std::string_view text, float seconds) {
    script_.clear();
    subtitle_ = {speaker, text};
    subtitleSeconds_ = seconds;
    ++talkCount_;
}

void Game::Tell(std::span<const Line> lines) {
    script_.clear();
    subtitleSeconds_ = 0.0F;
    for (const Line& line : lines) {
        // About as long as it takes to read.
        script_.push_back({line, 1.5F + (static_cast<float>(line.text.size()) * 0.045F)});
    }
}

void Game::UpdateAction() {
    action_ = Action::None;
    person_.reset();
    if (dialog_ || fall_) {
        return;
    }
    if (quest_.Deciding()) {
        const float toHim = glm::distance(PlayerPosition(), fight_.Outlaws().LeaderPosition());
        if (toHim < kJudgeReach) {
            action_ = Action::Judge;
            return;
        }
    }
    if (mounted_) {
        action_ = LeapTarget()             ? Action::Leap
                  : horse_->Speed() < 3.0F ? Action::Dismount
                                           : Action::None;
        return;
    }
    if (LeverInReach() || LeapTarget()) {
        action_ = LeverInReach() ? Action::Brake : Action::Leap;
        return;
    }
    const Vec3 position = player_->Current().position;
    if (quest_.MailNear(position, kPickupReach) || quest_.LetterNear(position, kPickupReach)) {
        action_ = Action::Collect;
        return;
    }
    person_ = creatures_.PersonNear(position, kTalkReach);
    const float toHorse = glm::distance(position, horse_->Current().position);
    const float toPerson =
        person_ ? glm::distance(position, creatures_.PositionOf(*person_)) : kTalkReach;
    if (person_ && toPerson < toHorse) {
        action_ = Action::Talk;
    } else if (toHorse < kMountReach && !horseFall_ && horseRise_ >= 1.0F) {
        action_ = Action::Mount;
    }
    if (const auto fire = ColdFireNear(position);
        fire && glm::distance(position, town_.camp.fires.at(*fire)) < toHorse) {
        action_ = Action::Kindle;
    }
}

void Game::Interact() {
    if (dialog_) {
        ++talkCount_;
        if (++dialog_->index >= dialog_->lines.size()) {
            dialog_.reset();
            quest_.FinishTalk();
        }
        return;
    }
    const Vec3 position = PlayerPosition();
    switch (action_) {
    case Action::Talk:
        if (!person_) {
            break;
        }
        if (creatures_.IsMarshal(*person_)) {
            dialog_ = Dialog{quest_.MarshalLines(), 0};
            subtitleSeconds_ = 0.0F;
            ++talkCount_;
        } else {
            Say("Townsperson", creatures_.Greet(*person_, position, hour_, WeatherRemark()), 5.0F);
        }
        break;
    case Action::Collect:
        if (const auto item = quest_.MailNear(position, kPickupReach)) {
            quest_.Collect(*item);
            if (quest_.GetStage() == Quest::Stage::ReturnToMarshal) {
                Tell(kFound);
            }
        } else if (const auto letter = quest_.LetterNear(position, kPickupReach)) {
            quest_.TakeLetter(*letter);
            Tell(LetterLines(*letter));
        }
        break;
    case Action::Kindle:
        if (const auto fire = ColdFireNear(position)) {
            lit_.at(*fire) = true;
            ++talkCount_;
        }
        break;
    case Action::Mount: Mount(); break;
    case Action::Dismount: Dismount(); break;
    case Action::Judge: Judge(Quest::Fate::Captured); break;
    case Action::Leap: LeapAboard(); break;
    case Action::Brake: PullBrake(); break;
    case Action::None: break;
    }
}

void Game::Mount() {
    mounted_ = true;
    horseCalled_ = 0.0F;
}

void Game::Dismount() {
    const Motion& horse = horse_->Current();
    const PhysicsWorld& physics = collision_->Physics();
    const Vec3 chest = horse.position + Vec3{0.0F, 1.0F, 0.0F};
    // On the left, as riders do, unless something is in the way.
    Vec3 side = YawRotation(horse.yaw) * Vec3{-1.0F, 0.0F, 0.0F};
    if (physics.CastRay(chest, side, 1.6F)) {
        side = -side;
    }
    Vec3 spot = horse.position + (side * 1.25F);
    spot.y = std::max(spot.y, field_->Height(spot.x, spot.z)) + 0.05F;
    player_->Teleport(collision_->Physics(), {spot, horse.yaw});
    mounted_ = false;
}

void Game::Whistle() {
    ++whistleCount_;
    if (mounted_ || horseFall_) {
        return;
    }
    horseCalled_ = 25.0F;
    const Vec3 player = player_->Current().position;
    if (glm::distance(player, horse_->Current().position) < 80.0F &&
        collision_->Ready(horse_->Current().position)) {
        return;
    }
    // Too far to walk: it turns up from behind the player, just out of sight.
    const float yaw = follow_.Yaw();
    for (const float turn : {0.0F, 0.7F, -0.7F, 1.4F, -1.4F, kPi}) {
        const Vec2 back{std::sin(yaw + turn), std::cos(yaw + turn)};
        const Vec3 spot = field_->Ground(player.x + (back.x * 32.0F), player.z + (back.y * 32.0F));
        if (spot.y > -0.8F && field_->Normal(spot.x, spot.z).y > 0.8F && collision_->Ready(spot)) {
            horse_->Teleport(collision_->Physics(), {spot + Vec3{0.0F, 0.1F, 0.0F}, yaw});
            return;
        }
    }
}

void Game::StepPlayer(float step) {
    if (fall_) {
        return;
    }
    MoveIntent intent = rise_ < 1.0F ? MoveIntent{} : Intent();
    Hinder(intent, mounted_);
    PhysicsWorld& physics = collision_->Physics();
    if (mounted_) {
        horse_->Step(physics, intent, {}, step);
        player_->Teleport(physics, horse_->Current());
        return;
    }
    std::vector<Obstacle> obstacles;
    creatures_.CollectObstacles(player_->Current().position, obstacles);
    fight_.Outlaws().CollectObstacles(player_->Current().position, obstacles);
    if (!horseFall_) {
        // Two circles stand in for the horse's long body.
        const Motion& horse = horse_->Current();
        const Vec3 along = YawRotation(horse.yaw) * Vec3{0.0F, 0.0F, -0.55F};
        obstacles.push_back({horse.position + along, 0.42F});
        obstacles.push_back({horse.position - along, 0.42F});
    }
    player_->Step(physics, intent, obstacles, step);
    LandHard();
}

void Game::StepHorse(float step) {
    if (horseFall_) {
        return;
    }
    if (mounted_) {
        horseIdle_ = 0.0F;
        horseGrazing_ = 0.0F;
        return;
    }
    if (!collision_->Ready(horse_->Current().position)) {
        horse_->Hold();
        return;
    }
    MoveIntent intent;
    horseCalled_ = std::max(0.0F, horseCalled_ - step);
    const Vec3 offset = player_->Current().position - horse_->Current().position;
    const float distance = glm::length(Vec2{offset.x, offset.z});
    if (Aboard()) {
        // Keeps up beside the train, in case it is needed.
        const Vec3 train = train_.Velocity();
        const Vec2 beside = Vec2{offset.x - 9.0F, offset.z} + (Vec2{train.x, train.z} * 0.8F);
        const float gap = glm::length(beside);
        if (gap > 3.0F) {
            intent.direction = beside / gap;
            intent.run = gap > 5.0F;
        }
        horseCalled_ = 0.0F;
    } else if (horseCalled_ > 0.0F && distance > 2.8F) {
        intent.direction = Vec2{offset.x, offset.z} / distance * (distance > 7.0F ? 1.0F : 0.45F);
        intent.run = distance > 25.0F;
    } else {
        horseCalled_ = 0.0F;
    }
    std::vector<Obstacle> obstacles;
    creatures_.CollectObstacles(horse_->Current().position, obstacles);
    horse_->Step(collision_->Physics(), intent, obstacles, step);
    horseIdle_ = horse_->Speed() > 0.1F ? 0.0F : horseIdle_ + step;
    const bool graze = horseIdle_ > 7.0F && std::fmod(horseIdle_, 19.0F) > 7.0F && distance > 4.0F;
    horseGrazing_ += ((graze ? 1.0F : 0.0F) - horseGrazing_) * std::min(1.0F, 2.0F * step);
}

void Game::KnockDown(const Vec3& velocity, bool horseToo, bool beaten) {
    if (fall_) {
        fall_->beaten = fall_->beaten || beaten;
        return;
    }
    PhysicsWorld& physics = collision_->Physics();
    const HumanLimbs limbs = [&] {
        const HumanDraw drawn = PlayerDraw(1.0F);
        return drawn.limbs ? *drawn.limbs : PoseHuman(drawn.root, drawn.look, drawn.motion);
    }();
    const Vec3 carried = (mounted_ ? horse_ : player_)->Velocity();
    if (mounted_ && horseToo && !horseFall_) {
        const HorseLimbs horse = PoseHorse(PlayerHorseDraw(1.0F).root, HorseGait(1.0F));
        if (auto body = HorseTumble::Start(physics, horse,
                                           HorseParts(horse, carried + (velocity * 0.45F)))) {
            horseFall_ = HorseFall{*body};
        }
    }
    if (auto body = HumanTumble::Start(physics, limbs,
                                       HumanParts(limbs, look_.height, carried + velocity))) {
        fall_ = Fall{.body = *body, .beaten = beaten};
        mounted_ = false;
        riseFrom_.reset();
        rise_ = 1.0F;
    }
}

void Game::StepFalls(float step) {
    PhysicsWorld& physics = collision_->Physics();
    rise_ = std::min(1.0F, rise_ + (1.4F * step));
    horseRise_ = std::min(1.0F, horseRise_ + (0.9F * step));
    const auto standAt = [&](const Vec3& at) {
        // Under a ledge or a floor, the ground itself may be far below.
        const float ground = field_->Height(at.x, at.z);
        return Vec3{at.x, std::max(ground, at.y - 0.45F) + 0.05F, at.z};
    };
    if (horseFall_) {
        HorseFall& fall = *horseFall_;
        fall.seconds += step;
        fall.body.Step(physics);
        const bool still = fall.seconds > 3.2F && fall.body.Speed(physics) < 1.0F;
        if (still || fall.seconds > 7.0F) {
            horseRiseFrom_ = fall.body.At(1.0F);
            horseRise_ = 0.0F;
            const Vec3 at = fall.body.Position();
            fall.body.Remove(physics);
            horseFall_.reset();
            horse_->Teleport(physics, {standAt(at), horse_->Current().yaw});
        }
    }
    if (fall_) {
        Fall& fall = *fall_;
        fall.seconds += step;
        fall.body.Step(physics);
        const Vec3 at = fall.body.Position();
        const Vec3 feet = standAt(at);
        player_->Teleport(physics, {feet, player_->Current().yaw});
        if (fall.beaten) {
            if (fall.seconds > 3.4F) {
                StartOver();
            }
        } else if ((fall.seconds > 1.7F && fall.body.Speed(physics) < 1.2F) ||
                   fall.seconds > 5.0F) {
            riseFrom_ = fall.body.At(1.0F);
            rise_ = 0.0F;
            fall.body.Remove(physics);
            fall_.reset();
        }
    }
}

void Game::StartOver() {
    if (!fall_) {
        return;
    }
    if (!quest_.InFight() || !checkpoint_) {
        // Hurt by their own dynamite somewhere else: they come round where they fell.
        vitality_.Restore();
        riseFrom_ = fall_->body.At(1.0F);
        rise_ = 0.0F;
        fall_->body.Remove(collision_->Physics());
        fall_.reset();
        return;
    }
    Rewind("Not like that. Try it another way.");
}

void Game::Rewind(std::string_view remark) {
    if (!checkpoint_) {
        return;
    }
    PhysicsWorld& physics = collision_->Physics();
    if (fall_) {
        fall_->body.Remove(physics);
        fall_.reset();
    }
    if (horseFall_) {
        horseRiseFrom_.reset();
        horseFall_->body.Remove(physics);
        horseFall_.reset();
    }
    vitality_.Restore();
    rise_ = horseRise_ = 1.0F;
    quest_.Retreat();
    prepared_ = false;
    script_.clear();
    subtitleSeconds_ = 0.0F;
    player_->Teleport(physics, checkpoint_->player);
    horse_->Teleport(physics, checkpoint_->horse);
    mounted_ = checkpoint_->mounted;
    follow_.Reset(checkpoint_->mounted ? checkpoint_->horse.yaw : checkpoint_->player.yaw);
    placed_ = false;
    PrepareFight();
    Say(kYou, remark, 3.5F);
}

void Game::PrepareFight() {
    prepared_ = true;
    fight_.GiveSticks();
    PhysicsWorld& physics = collision_->Physics();
    using Fate = Quest::Fate;
    const Fate cole = quest_.ColesFate();
    const auto ready = [&]() -> Result<void> {
        if (quest_.GetStage() >= Quest::Stage::RideEast) {
            return PrepareTrain();
        }
        if (quest_.GetStage() == Quest::Stage::ReturnToMarshal && cole == Fate::Captured) {
            return fight_.PrepareParty(physics, {.captive = Chief::Cole}, PlayerPosition());
        }
        if (quest_.GetStage() == Quest::Stage::Descent) {
            const bool tully = quest_.TullysFate() == Fate::Captured;
            return fight_.PrepareParty(
                physics,
                {.captive = tully ? std::optional(Chief::Tully) : std::nullopt,
                 .ruth = true,
                 .cole = cole == Fate::Released},
                PlayerPosition());
        }
        slid_ = false;
        fight_.SetSite(quest_.GetStage() == Quest::Stage::ReturnToMarshal
                           ? BuildAmbush(*field_)
                           : BuildCampSite(*field_, town_.camp, Crew()));
        return fight_.Prepare(physics);
    }();
    if (!ready) {
        // Without room for the gang, the way is simply free.
        logger_.Write(LogLevel::Error, "world", "the fight could not be set up",
                      {{"reason", Describe(ready.error())}});
        fight_.Disperse(physics);
    }
}

void Game::Judge(Quest::Fate fate) {
    const Quest::Stage stage = quest_.GetStage();
    const bool ford = stage == Quest::Stage::Reckoning;
    quest_.Decide(fate);
    checkpoint_.reset();
    if (stage == Quest::Stage::Brink) {
        TellVane(fate);
        return;
    }
    if (!ford) {
        TellVerdict(fate);
        return;
    }
    if (fate == Quest::Fate::Killed) {
        Tell(kKilled);
        return;
    }
    const bool captive = fate == Quest::Fate::Captured;
    fight_.Release(collision_->Physics(), captive);
    Tell(captive ? std::span<const Line>(kCaptured) : std::span<const Line>(kReleased));
}

void Game::StepStory(float step) {
    subtitleSeconds_ = std::max(0.0F, subtitleSeconds_ - step);
    if (subtitleSeconds_ <= 0.0F && !script_.empty() && !dialog_) {
        subtitle_ = script_.front().line;
        subtitleSeconds_ = script_.front().seconds;
        script_.pop_front();
        ++talkCount_;
    }
    StepAmbush();
    StepHunt(step);
    StepLastTrain(step);
}

void Game::StepAmbush() {
    using Stage = Quest::Stage;
    const Stage stage = quest_.GetStage();
    const Gunfight::Phase phase = fight_.GetPhase();
    const Vec3 at = PlayerPosition();
    if (stage == Stage::ReturnToMarshal && !prepared_ &&
        (quest_.ColesFate() == Quest::Fate::Open || quest_.ColesFate() == Quest::Fate::Captured)) {
        PrepareFight();
    } else if (stage == Stage::ReturnToMarshal && phase != Gunfight::Phase::Quiet &&
               quest_.ColesFate() == Quest::Fate::Open) {
        const bool provoked = phase != Gunfight::Phase::Waiting || noise_ > 0.0F;
        const float distance = glm::distance(at, fight_.Site().center);
        if (distance < kAmbushRange || (provoked && distance < kAmbushRange * 2.0F)) {
            checkpoint_ = Checkpoint{player_->Current(), horse_->Current(), mounted_};
            quest_.SpringAmbush();
            if (phase == Gunfight::Phase::Waiting) {
                Tell(kWarning);
            }
        }
    } else if (stage == Stage::Ambush &&
               glm::distance(at, fight_.Site().center) > kAmbushRange * 3.0F) {
        // Got away. The gang goes back to waiting, in case the player does too.
        quest_.Retreat();
        PrepareFight();
        Say(kYou, "Lost them. There must be another way across.", 3.0F);
    } else if (stage == Stage::Ambush) {
        if (phase == Gunfight::Phase::Waiting) {
            const bool close = glm::distance(at, fight_.Site().center) < 34.0F;
            const bool heard = script_.empty() && subtitleSeconds_ <= 0.0F;
            if (heard || close || noise_ > 0.0F) {
                fight_.Attack();
                Say(kCole, "Have it your way!", 2.0F);
            }
        } else if (phase == Gunfight::Phase::Chasing) {
            quest_.BeginChase();
            Tell(kRunning);
        }
    }
    if ((stage == Stage::Ambush || stage == Stage::Chase) && phase == Gunfight::Phase::Beaten) {
        quest_.BeginReckoning();
        Tell(kBeaten);
    }
    if (stage == Stage::Reckoning && phase == Gunfight::Phase::Dead) {
        Judge(Quest::Fate::Killed);
    }
    const bool home = stage == Stage::Home || stage == Stage::Finished;
    const bool jailed = quest_.ColesFate() == Quest::Fate::Captured || home;
    if ((stage == Stage::Done || stage == Stage::RideWest || home) && prepared_ &&
        (!jailed || glm::distance(at, town_.marshal) > 130.0F)) {
        prepared_ = false; // Locked up by now, or gone.
        fight_.Disperse(collision_->Physics());
    }
}

void Game::StepFight(float step) {
    const bool allowed = MayShoot();
    const Vec3 at = PlayerPosition();
    const bool inTown = std::abs(at.x) < 92.0F && std::abs(at.z) < 42.0F;
    Gunfight::Trigger trigger{.fire = std::exchange(fireQueued_, false) && allowed,
                              .reload = std::exchange(reloadQueued_, false) && allowed,
                              .throwStick = std::exchange(throwQueued_, false) && allowed,
                              .look = {camera_.position, camera_.Forward()}};
    if (inTown && (trigger.fire || trigger.throwStick)) {
        trigger.fire = trigger.throwStick = false;
        Say(kYou, "Not in town.", 2.0F);
    }
    drawn_ = std::max(0.0F, drawn_ - step);
    if (Aiming() || trigger.fire || trigger.reload) {
        drawn_ = 3.0F;
    }
    const bool raised = Aiming() || (drawn_ > 2.2F && !fight_.Gun().Reloading());
    aim_ = trigger.fire ? 1.0F : std::clamp(aim_ + ((raised ? 6.0F : -4.0F) * step), 0.0F, 1.0F);

    const HumanDraw drawn = PlayerDraw(1.0F);
    const HumanLimbs limbs = PoseHuman(drawn.root, drawn.look, drawn.motion);
    const Walker& mover = mounted_ ? *horse_ : *player_;
    // Once the story is over Cole waits by the marshal rather than following the player.
    const Quest::Stage stage = quest_.GetStage();
    const bool delivered = stage == Quest::Stage::Done || stage == Quest::Stage::RideWest ||
                           stage == Quest::Stage::Home || stage == Quest::Stage::Finished;
    const Vec3 target = delivered ? town_.marshal + Vec3{0.0F, 0.0F, 9.0F} : at;
    const Gunfight::Shooter shooter{
        .target = {.position = target,
                   .chest = limbs[static_cast<std::size_t>(HumanLimb::Chest)].position +
                            Vec3{0.0F, 0.35F, 0.0F},
                   .velocity = fall_ ? Vec3{0.0F} : mover.Velocity(),
                   .carried = mover.Carried(),
                   .mounted = mounted_ && !fall_,
                   .standing = !fall_ && rise_ >= 1.0F,
                   .hidden = stage >= Quest::Stage::Trail,
                   .sight = 95.0F * (1.0F - (0.35F * std::min(weather_.Current().fog, 1.0F)))},
        .muzzle = trigger.fire ? Muzzle(drawn) : at};
    const auto loud = [this] { return fight_.Shots() + fight_.Loose().Blasts(); };
    const std::uint32_t before = loud();
    const Gunfight::Harm harm = fight_.Step(
        shooter, trigger, collision_->Physics(),
        [this](const Vec3& place) { return Carried(place); }, step);
    noise_ = loud() != before ? 1.5F : std::max(0.0F, noise_ - step);
    slow_ = std::max(slow_, fight_.Drama());
    vitality_.Step(step);
    if (harm.damage > 0.0F && !(fall_ && fall_->beaten)) {
        ++hurts_;
        vitality_.Hurt(harm.damage);
        if (!vitality_.Alive()) {
            KnockDown(harm.thrown + Vec3{0.0F, 1.5F, 0.0F}, glm::length(harm.thrown) > 0.0F, true);
        }
    }
    if (glm::length(harm.thrown) > 0.0F) {
        KnockDown(harm.thrown, true, false);
    }
}

void Game::OnFixedUpdate(double stepSeconds, JobSystem& jobs) {
    if (slow_ > 0.0F) {
        slow_ -= static_cast<float>(stepSeconds);
        stepSeconds *= static_cast<double>(kSlowMotion);
    }
    const auto step = static_cast<float>(stepSeconds);
    seconds_ += stepSeconds;
    if (config_.dayMinutes > 0.0) {
        hour_ += stepSeconds * 24.0 / (config_.dayMinutes * 60.0);
        if (hour_ >= 24.0) {
            hour_ -= 24.0;
            ++day_;
        }
    }
    StepWeather(step);
    if (collision_ == nullptr) {
        return;
    }
    if (auto streamed = collision_->Stream(PlayerPosition(), jobs); !streamed) {
        logger_.Write(LogLevel::Warn, "world", "ground could not be loaded, will retry",
                      {{"reason", Describe(streamed.error())}});
    }
    if (flying_) {
        creatures_.Step({camera_.position, 0.0F}, hour_, collision_->Physics(), step);
        collision_->Physics().Step(step);
        return;
    }

    StepFalls(step);
    if (collision_->Ready(PlayerPosition())) {
        placed_ = true;
        UpdateAction();
        if (std::exchange(interactQueued_, false)) {
            Interact();
        }
        if (std::exchange(otherQueued_, false) && action_ == Action::Judge) {
            Judge(Quest::Fate::Released);
        }
        if (std::exchange(whistleQueued_, false)) {
            Whistle();
        }
        StepTrain(step);
        StepPlayer(step);
        jumpQueued_ = false;
        quest_.Step(PlayerPosition());
        StepStory(step);
    } else {
        player_->Hold();
        if (mounted_) {
            horse_->Hold();
        }
    }
    StepHorse(step);
    StepFight(step);
    if (dialog_) {
        if (const auto listener = creatures_.PersonNear(PlayerPosition(), kTalkReach * 1.5F)) {
            creatures_.Hold(*listener, PlayerPosition(), 1.0F);
        }
    }
    const float noise =
        mounted_ ? std::min(horse_->Stride(), 2.0F) : std::min(player_->Speed() / 4.0F, 1.2F);
    const Weather& weather = weather_.Current();
    creatures_.Step({.position = PlayerPosition(),
                     .noise = noise_ > 0.0F ? 4.0F : noise,
                     .foulWeather = weather.dust > 0.6F || weather.wind > 1.1F},
                    hour_, collision_->Physics(), step);
    collision_->Physics().Step(step);
}

Result<void> Game::OnGraphicsReady(Renderer& renderer) {
    if (auto ready = view_.OnGraphicsReady(renderer); !ready) {
        return ready;
    }
    const auto upload = [&renderer](std::string_view label, const MeshData& mesh,
                                    MeshHandle& target) -> Result<void> {
        const auto handle = renderer.CreateMesh(label, mesh);
        if (!handle) {
            return std::unexpected(handle.error());
        }
        target = *handle;
        return {};
    };
    for (std::size_t i = 0; i < kModelParts; ++i) {
        const MeshData mesh = BuildModelPart(static_cast<ModelPart>(i));
        if (auto done = upload("model-part", mesh, meshes_.parts[i]); !done) {
            return done;
        }
    }
    if (auto done = upload("buildings", town_.buildings, meshes_.buildings); !done) {
        return done;
    }
    if (auto done = upload("windows", town_.windows, meshes_.windows); !done) {
        return done;
    }
    if (auto done = upload("wagon", town_.wagon, meshes_.wagon); !done) {
        return done;
    }
    if (auto done = upload("mine", town_.mine, meshes_.mine); !done) {
        return done;
    }
    if (figure_) {
        const auto mesh = renderer.CreateSkinnedMesh("figure", figure_->Mesh(), figure_->Skin());
        if (!mesh) {
            return std::unexpected(mesh.error());
        }
        meshes_.figure = *mesh;
    }
    const std::array identity{Instance{}};
    const auto instances = renderer.CreateInstances(identity);
    if (!instances) {
        return std::unexpected(instances.error());
    }
    meshes_.identity = *instances;
    return {};
}

void Game::OnGraphicsLost() noexcept {
    view_.OnGraphicsLost();
    meshes_ = {};
    scanned_ = false;
}

Result<void> Game::SetModels(std::span<const std::byte> file) {
    auto models = ParseModels(file);
    if (!models) {
        return std::unexpected(models.error());
    }
    if (models->size() != kScannedModels) {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
                                     .subsystem = "game",
                                     .message = "unexpected number of scanned models",
                                     .recoverability = Recoverability::Recoverable,
                                     .resource = {},
                                     .context = {}});
    }
    models_ = std::move(*models);
    return {};
}

Result<void> Game::SetPeople(std::span<const std::byte> file) {
    auto cast = Cast::Parse(file);
    if (!cast) {
        return std::unexpected(cast.error());
    }
    cast_ = std::move(*cast);
    return {};
}

Result<void> Game::SetPlayerBody(std::span<const std::byte> file) {
    auto body = PlayerBody::Parse(file);
    if (!body) {
        return std::unexpected(body.error());
    }
    playerBody_ = std::move(*body);
    return {};
}

Result<void> Game::DressPlayer(PlayerBody::Slot slot, std::span<const std::byte> file) {
    if (!playerBody_ || slot >= PlayerBody::Slot::kCount) {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
                                     .subsystem = "game",
                                     .message = "there is no body to dress, or no such slot",
                                     .recoverability = Recoverability::Recoverable,
                                     .resource = {},
                                     .context = {}});
    }
    if (file.empty()) {
        playerBody_->TakeOff(slot);
        return {};
    }
    return playerBody_->Wear(slot, file);
}

void Game::ShapePlayer(const PlayerShape& shape) {
    playerShape_ = shape;
    if (cast_ && playerBody_ && playerBody_->Complete()) {
        PlayerBody::Shaped shaped = playerBody_->Shape(shape);
        cast_->SetRider(std::move(shaped.skeleton), std::move(shaped.model));
        reshaped_ = true;
    }
}

Result<void> Game::UploadRider(Renderer& renderer) {
    reshaped_ = false;
    if (!cast_) {
        return {};
    }
    const Cast::Model& model = cast_->ModelOf(Body::Rider, 0);
    if (model.mesh.indices.empty()) {
        return {};
    }
    const auto mesh = renderer.CreateSkinnedMesh("player", model.mesh, model.skin);
    if (!mesh) {
        return std::unexpected(mesh.error());
    }
    MeshHandle& target = meshes_.people.front().front();
    renderer.Destroy(target);
    target = *mesh;
    return {};
}

Result<void> Game::SetHorse(std::span<const std::byte> file) {
    auto horse = HorseBody::Parse(file);
    if (!horse) {
        return std::unexpected(horse.error());
    }
    horseBody_ = std::move(*horse);
    return {};
}

Result<void> Game::UseScans(Renderer& renderer) {
    scanned_ = true; // Even when it fails: the meshes made in code stay in use.
    struct Swap {
        ModelPart part;
        ScannedModel model;
    };
    for (const Swap& swap : {Swap{ModelPart::Crate, ScannedModel::Crate},
                             Swap{ModelPart::Barrel, ScannedModel::Barrel}}) {
        const auto mesh = renderer.CreateMesh("model-part", FitScannedModel(swap.model, models_));
        if (!mesh) {
            return std::unexpected(mesh.error());
        }
        MeshHandle& target = meshes_.parts[static_cast<std::size_t>(swap.part)];
        renderer.Destroy(target);
        target = *mesh;
    }
    if (horseBody_) {
        for (std::size_t level = 0; level < HorseBody::kLevels; ++level) {
            const SkinnedModel& model = horseBody_->ModelOf(level);
            const auto mesh = renderer.CreateSkinnedMesh("horse", model.mesh, model.skin);
            if (!mesh) {
                return std::unexpected(mesh.error());
            }
            meshes_.horse[level] = *mesh;
        }
    }
    if (auto uploaded = UploadRider(renderer); !uploaded) {
        return uploaded;
    }
    if (cast_) {
        for (std::size_t body = 1; body < kBodies; ++body) {
            for (std::size_t level = 0; level < Cast::kLevels; ++level) {
                const Cast::Model& model = cast_->ModelOf(static_cast<Body>(body), level);
                const auto mesh = renderer.CreateSkinnedMesh("person", model.mesh, model.skin);
                if (!mesh) {
                    return std::unexpected(mesh.error());
                }
                meshes_.people[body][level] = *mesh;
            }
        }
    }
    return view_.UseScans(renderer, models_);
}

void Game::OnStream(Renderer& renderer, JobSystem& jobs, const QualitySettings& quality) {
    if (!scanned_ && !models_.empty() && renderer.ScansReady()) {
        if (auto used = UseScans(renderer); !used) {
            logger_.Write(LogLevel::Warn, "world", "scanned meshes were not uploaded",
                          {{"reason", Describe(used.error())}});
        }
    }
    if (reshaped_ && RealisticPeople()) {
        if (auto uploaded = UploadRider(renderer); !uploaded) {
            logger_.Write(LogLevel::Warn, "world", "the player's body was not uploaded",
                          {{"reason", Describe(uploaded.error())}});
        }
    }
    const Vec3 focus = PlayerPosition();
    if (auto streamed = view_.Stream(focus, renderer, jobs, quality); !streamed) {
        logger_.Write(LogLevel::Warn, "world", "cell upload failed, will retry",
                      {{"reason", Describe(streamed.error())}});
    }
}

void Game::DrawActors(float alpha) {
    const auto seconds = static_cast<float>(std::fmod(seconds_, 3600.0));
    people_.clear();
    horses_.clear();
    creatures_.Draw(draws_, people_, camera_.position, alpha, seconds);
    if (flying_ || !player_ || !horse_) {
        return;
    }
    if (portrait_) {
        const float facing = studio_.yaw + kPi + portrait_->turn;
        people_.push_back({.root = {studio_.position, YawRotation(facing)},
                           .look = look_,
                           .motion = {.seconds = seconds}});
    } else {
        horses_.push_back(PlayerHorseDraw(alpha));
        people_.push_back(PlayerDraw(alpha));
    }
    fight_.Outlaws().Draw(people_, horses_, alpha, seconds);
    for (HorseDraw& horse : horses_) {
        if (!horse.limbs) {
            Settle(horse);
        }
    }
}

AnimalMotion Game::HorseGait(float alpha) const {
    return {.phase = horse_->PhaseAt(alpha),
            .stride = horse_->Stride() * 1.5F,
            .grazing = horseGrazing_,
            .seconds = static_cast<float>(std::fmod(seconds_, 3600.0)),
            .saddled = true,
            .speed = horse_->Speed()};
}

HorseDraw Game::PlayerHorseDraw(float alpha) const {
    const Motion at = horse_->At(alpha);
    HorseDraw horse{
        .root = {at.position, YawRotation(at.yaw)}, .coat = kHorseCoat, .motion = HorseGait(alpha)};
    if (horseFall_) {
        horse.limbs = horseFall_->body.At(alpha);
        horse.root.position = (*horse.limbs)[0].position;
    } else if (horseRiseFrom_ && horseRise_ < 1.0F) {
        horse.limbs = MixLimbs(*horseRiseFrom_, PoseHorse(horse.root, horse.motion),
                               Smoothstep(0.0F, 1.0F, horseRise_));
    }
    return horse;
}

HumanDraw Game::PlayerDraw(float alpha) const {
    const float reload = fight_.Gun().Reloading() ? 1.0F : 0.0F;
    HumanDraw drawn{.look = look_,
                    .motion = {.seconds = static_cast<float>(std::fmod(seconds_, 3600.0)),
                               .riding = mounted_,
                               .aim = aim_ * (1.0F - reload),
                               .aimPitch = camera_.pitch,
                               .recoil = fight_.Gun().Recoil(),
                               .reloading = reload,
                               .armed = drawn_ > 0.0F || reload > 0.0F}};
    if (mounted_) {
        const Motion horse = horse_->At(alpha);
        const AnimalMotion gait = HorseGait(alpha);
        drawn.root = Pose{horse.position, YawRotation(horse.yaw)} * Seat(gait);
        drawn.motion.aimYaw =
            std::clamp(std::remainder(follow_.Yaw() - horse.yaw, 2.0F * kPi), -2.2F, 2.2F);
    } else {
        const Motion player = player_->At(alpha);
        drawn.root = {player.position, YawRotation(player.yaw)};
        drawn.motion.phase = player_->PhaseAt(alpha);
        drawn.motion.stride = player_->Stride();
        drawn.motion.airborne = player_->Airborne();
        drawn.motion.swimming = player_->SwimBlend();
    }
    if (fall_) {
        drawn.limbs = fall_->body.At(alpha);
        drawn.root.position = (*drawn.limbs)[0].position;
    } else if (riseFrom_ && rise_ < 1.0F) {
        drawn.limbs = MixLimbs(*riseFrom_, PoseHuman(drawn.root, drawn.look, drawn.motion),
                               Smoothstep(0.0F, 1.0F, rise_));
    }
    return drawn;
}

bool Game::RealisticPeople() const {
    return !figure_ && cast_ && meshes_.people.front().front() && meshes_.people.back().back();
}

Pose Game::Seat(const AnimalMotion& motion) const {
    return RealisticHorse() != nullptr ? HorseBody::Seat(motion) : SaddleSeat(motion);
}

void Game::DrawPeople(RenderScene& scene) {
    if (cast_ && RealisticPeople()) {
        DrawCast(*cast_, scene);
        return;
    }
    if (!figure_) {
        for (const HumanDraw& person : people_) {
            if (person.limbs) {
                DrawHuman(draws_, *person.limbs, person.look, person.look.hasSkirt,
                          person.motion.armed);
            } else {
                DrawHuman(draws_, person.root, person.look, person.motion);
            }
        }
        return;
    }
    SkinnedBatch batch{.mesh = meshes_.figure};
    for (const HumanDraw& person : people_) {
        Instance instance{.position = person.root.position, .scale = Vec3{person.look.height}};
        instance.SetRotation(person.root.rotation);
        instance.tint = PackColor(person.look.shirt, 1.0F);
        batch.instances.push_back(instance);
        figure_->Animate(person.motion, batch.joints);
    }
    scene.bodies.push_back(std::move(batch));
}

namespace {

/// Limbs in the world, seen from a place, for a body that will be drawn at a scale.
template <std::size_t N>
std::array<Pose, N> LimbsFrom(std::array<Pose, N> limbs, const Vec3& place, float scale) {
    for (Pose& limb : limbs) {
        limb.position = (limb.position - place) / scale;
    }
    return limbs;
}

/// An aim is meant for the world. Takes out the tilt of a saddle on a hill.
HumanMotion LevelAim(HumanMotion motion, const Quat& root) {
    if (motion.aim > 0.0F) {
        const Vec3 ahead = root * Vec3{0.0F, 0.0F, -1.0F};
        const float facing = std::atan2(-ahead.x, -ahead.z);
        const Vec3 aim = YawRotation(facing + motion.aimYaw) *
                         Vec3{0.0F, std::sin(motion.aimPitch), -std::cos(motion.aimPitch)};
        const Vec3 inBody = glm::conjugate(root) * aim;
        motion.aimYaw = std::atan2(-inBody.x, -inBody.z);
        motion.aimPitch = std::asin(std::clamp(inBody.y, -1.0F, 1.0F));
    }
    return motion;
}

} // namespace

const HorseBody* Game::RealisticHorse() const {
    return horseBody_ && meshes_.horse.back() ? &*horseBody_ : nullptr;
}

void Game::Settle(HorseDraw& horse) const {
    const HorseBody* body = RealisticHorse();
    if (body == nullptr || !field_) {
        return;
    }
    const auto ground = [&](const Vec3& at) {
        const Vec3 place = (horse.root * Pose{at}).position;
        return field_->Height(place.x, place.z) - horse.root.position.y;
    };
    // Afloat, or up on something built, the ground below says nothing about the hooves.
    const float touching = 1.0F - Smoothstep(0.25F, 0.5F, std::abs(ground(Vec3{0.0F})));
    horse.motion.footing = body->FootingOn(horse.motion, [&](const Vec3& at) {
        return std::clamp(ground(at), -0.8F, 0.8F) * touching;
    });
}

void Game::DrawHorses(RenderScene& scene) {
    constexpr float kNear = 25.0F;
    const HorseBody* body = RealisticHorse();
    if (body == nullptr) {
        for (const HorseDraw& horse : horses_) {
            if (horse.limbs) {
                frontier::DrawHorse(draws_, *horse.limbs, horse.coat);
            } else {
                DrawAnimal(draws_, horse.root, Species::Horse, horse.coat, horse.motion);
            }
        }
        return;
    }
    std::array<SkinnedBatch, HorseBody::kLevels> batches;
    for (const HorseDraw& horse : horses_) {
        const Pose root = horse.limbs ? Pose{horse.limbs->front().position} : horse.root;
        const bool far = glm::distance(root.position, camera_.position) > kNear;
        SkinnedBatch& batch = batches[far ? 1 : 0];
        Instance instance{.position = root.position, .scale = Vec3{1.0F}};
        instance.SetRotation(root.rotation);
        // The colours of the file are for a bay horse. The tint makes others from it, mostly darker
        // and lighter ones, because it reaches the saddle and blanket too.
        const Vec3 coat = horse.coat / kHorseCoat;
        const float shade = (coat.x + coat.y + coat.z) / 3.0F;
        instance.tint =
            PackColor(glm::min(glm::mix(Vec3{shade}, coat, 0.3F) * 0.5F, Vec3{1.0F}), 1.0F);
        batch.instances.push_back(instance);
        if (horse.limbs) {
            body->Animate(LimbsFrom(*horse.limbs, root.position, 1.0F), batch.joints);
        } else {
            body->Animate(horse.motion, batch.joints);
        }
    }
    for (std::size_t level = 0; level < HorseBody::kLevels; ++level) {
        if (!batches[level].instances.empty()) {
            batches[level].mesh = meshes_.horse[level];
            scene.bodies.push_back(std::move(batches[level]));
        }
    }
}

Vec3 Game::Muzzle(const HumanDraw& person) const {
    if (!cast_ || !RealisticPeople() || person.limbs) {
        return MuzzleOf(person);
    }
    std::vector<JointMatrix> unused;
    Pose grip =
        cast_->Animate(person.look.body, LevelAim(person.motion, person.root.rotation), unused);
    grip.position *= person.look.height;
    return (person.root * grip * Pose{kMuzzle}).position;
}

void Game::DrawCast(const Cast& cast, RenderScene& scene) {
    constexpr float kNear = 22.0F;
    std::array<std::array<SkinnedBatch, Cast::kLevels>, kBodies> batches;
    for (const HumanDraw& person : people_) {
        const auto body = static_cast<std::size_t>(person.look.body);
        const float height = person.look.height;
        const Pose root = person.limbs ? Pose{person.limbs->front().position} : person.root;
        const bool far = person.look.body != Body::Rider &&
                         glm::distance(root.position, camera_.position) > kNear;
        SkinnedBatch& batch = batches[body][far ? 1 : 0];
        Instance instance{.position = root.position, .scale = Vec3{height}};
        instance.SetRotation(root.rotation);
        instance.tint = PackColor(person.look.dye, 1.0F);
        batch.instances.push_back(instance);
        Pose grip =
            person.limbs
                ? cast.Animate(person.look.body, LimbsFrom(*person.limbs, root.position, height),
                               batch.joints)
                : cast.Animate(person.look.body, LevelAim(person.motion, root.rotation),
                               batch.joints);
        if (person.motion.armed) {
            grip.position *= height;
            draws_.Add(ModelPart::Revolver, root * grip);
        }
    }
    for (std::size_t body = 0; body < kBodies; ++body) {
        for (std::size_t level = 0; level < Cast::kLevels; ++level) {
            SkinnedBatch& batch = batches[body][level];
            if (!batch.instances.empty()) {
                batch.mesh = meshes_.people[body][level];
                scene.bodies.push_back(std::move(batch));
            }
        }
    }
}

Place Game::PlaceAt(const Vec3& at) const {
    return {.height = at.y, .aridity = field_->Aridity(at.x, at.z)};
}

float Game::TemperatureHere() const {
    return Temperature(Now(), weather_.Current(), PlaceAt(PlayerPosition()));
}

std::string_view Game::WeatherRemark() const {
    const Weather& weather = weather_.Current();
    const float temperature = TemperatureHere();
    if (weather.dust > 0.3F) {
        return "Get a cloth over your face and get inside. This dust will skin you.";
    }
    if (weather.rain > 0.3F) {
        return SnowShare(temperature) > 0.5F
                   ? "Snow, down here! Stay by the fire, or it will have your fingers."
                   : "Rain at last. The creek needed it, even if my boots did not.";
    }
    if (temperature > 33.0F) {
        return "Hot enough to fry an egg on the anvil. The river is the only cool place left.";
    }
    return temperature < 0.0F ? "Cold enough to freeze the pump. Keep moving, or find a fire."
                              : std::string_view{};
}

void Game::Hinder(MoveIntent& intent, bool rider) const {
    if (quest_.InFight()) {
        intent.wind = RoofWind();
        return; // Nobody loses a gunfight to the weather.
    }
    const Vec3& at = PlayerPosition();
    const float snow = SnowCover(weather_.SnowLine(), at.y);
    intent.pace = (rider ? 0.5F + (0.5F * exposure_.Pace()) : exposure_.Pace()) *
                  (1.0F - ((rider ? 0.15F : 0.28F) * snow));
    constexpr float kPushes = 9.0F;
    const Vec2 wind = weather_.Wind();
    const float speed = glm::length(wind);
    if (speed > kPushes) {
        intent.wind = wind / speed * ((speed - kPushes) * (rider ? 0.07F : 0.14F));
    }
}

void Game::StrikeLightning() {
    // Close enough to feel, and close enough to be thrown when luck is out. Never in a fight.
    Random random((static_cast<std::uint64_t>(weather_.Strikes()) * 977U) + day_);
    const float turn = follow_.Yaw() + random.Range(-1.0F, 1.0F); // Mostly where it can be seen.
    const float distance = random.Range(quest_.InFight() || dialog_ ? 38.0F : 5.0F, 60.0F);
    const Vec3 at = PlayerPosition();
    const Vec3 spot =
        field_->Ground(at.x - (std::sin(turn) * distance), at.z - (std::cos(turn) * distance));
    const bool town = glm::length(Vec2{spot.x, spot.z}) < 90.0F;
    if (collision_->Ready(spot) && !town) {
        fight_.Strike(collision_->Physics(), {spot.x, std::max(spot.y, 0.0F), spot.z});
    }
}

void Game::StepWeather(float step) {
    const Vec3 at = PlayerPosition();
    const Place place = PlaceAt(at);
    if (std::exchange(weatherQueued_, false)) {
        weather_.Advance();
        ++weatherChanges_;
    }
    weather_.Step(step, Now(), place, quest_.InFight());

    const Weather& weather = weather_.Current();
    const Vec2 wind = weather_.Wind();
    const auto carry = [step](Vec3& drift, const Vec3& velocity) {
        // Every box that wraps these fits a whole number of times.
        drift = glm::mod(drift + (velocity * step), Vec3{1872.0F});
    };
    carry(rainDrift_, {wind.x * 0.25F, -13.0F, wind.y * 0.25F});
    carry(snowDrift_, {wind.x * 0.75F, -1.7F, wind.y * 0.75F});
    carry(dustDrift_, {wind.x * 0.9F, 0.0F, wind.y * 0.9F});
    if (collision_ == nullptr || flying_ || !player_) {
        return;
    }
    if (std::exchange(strikesSeen_, weather_.Strikes()) != weather_.Strikes() && placed_) {
        StrikeLightning();
    }
    // The gang's cover stays where it was built until the fight is over.
    const Quest::Stage stage = quest_.GetStage();
    if (!quest_.InFight() &&
        !(prepared_ && (stage == Quest::Stage::ReturnToMarshal || stage == Quest::Stage::Trail ||
                        stage == Quest::Stage::HighCamp))) {
        fight_.Loose().Blow(collision_->Physics(), wind, step);
    }

    const float temperature = Temperature(Now(), weather, place);
    float fire = 0.0F;
    for (const Vec3& hearth : Hearths()) {
        fire = std::max(fire, 1.0F - Smoothstep(3.0F, 11.0F, glm::distance(at, hearth)));
    }
    // The tank at the halt drips on whoever stands under it.
    const bool wet = at.y < -0.25F || glm::distance(at, FindHalt().tank) < 7.0F;
    exposure_.Step(temperature, weather.wind, fire, wet, step);
    constexpr float kLeastHealth = 45.0F; // It wears people down but does not kill them.
    if (exposure_.Strain() > 0.9F && !quest_.InFight() && vitality_.Health() > kLeastHealth) {
        vitality_.Hurt(2.5F * step);
    }
    complaint_ = std::max(0.0F, complaint_ - step);
    if (exposure_.Strain() > 0.45F && complaint_ <= 0.0F && subtitleSeconds_ <= 0.0F && !dialog_ &&
        script_.empty() && !quest_.InFight()) {
        complaint_ = 75.0F;
        Say(kYou,
            exposure_.Freezing() ? "Can't feel my hands. I need a fire, or lower ground."
                                 : "This heat is killing me. Water... I have to get to the river.",
            4.5F);
    }
    breath_ -= step;
    if (temperature < 4.0F && breath_ <= 0.0F && !fall_) {
        breath_ = 2.6F;
        const float yaw = (mounted_ ? horse_ : player_)->Current().yaw;
        const Vec3 ahead{-std::sin(yaw), 0.0F, -std::cos(yaw)};
        fight_.Sights().Breath(at + Vec3{0.0F, mounted_ ? 2.45F : 1.58F, 0.0F} + (ahead * 0.2F),
                               (ahead * 0.7F) + Vec3{wind.x * 0.1F, 0.1F, wind.y * 0.1F});
    }
}

void Game::DrawFalling(const Vec3& eye, const Vec3& daylight) {
    const Weather& weather = weather_.Current();
    const float share = SnowShare(Temperature(Now(), weather, PlaceAt(eye)));
    constexpr float kBox = 26.0F;
    constexpr float kTall = 16.0F;
    // Both are fixed in the world and wrap around the camera, so moving through them looks right.
    const auto wrap = [](float value, float center, float size) {
        const float low = center - (size * 0.5F);
        return low + (value - low) - (std::floor((value - low) / size) * size);
    };
    Random random(3);
    const auto scatter = [&](ModelPart part, float amount, const Vec3& drift, const Quat& turn,
                             float closest, const std::optional<Vec3>& glow) {
        const int count = static_cast<int>(amount);
        for (int i = 0; i < count; ++i) {
            const Vec3 start{random.Range(0.0F, kBox), random.Range(0.0F, kTall),
                             random.Range(0.0F, kBox)};
            const Vec3 at = start + drift;
            const Vec3 one{wrap(at.x, eye.x, kBox), wrap(at.y, eye.y, kTall),
                           wrap(at.z, eye.z, kBox)};
            if (glm::distance(one, eye) > closest) { // Closer ones would look like sticks.
                draws_.Add(part, {one, turn}, glow.value_or(Vec3{0.5F}), Vec3{1.0F},
                           glow.has_value());
            }
        }
    };
    const Vec2 wind = weather_.Wind() * 0.25F;
    const Quat tilt(Vec3{0.0F, 1.0F, 0.0F}, glm::normalize(Vec3{-wind.x, 13.0F, -wind.y}));
    scatter(ModelPart::RainDrop, weather.rain * 1100.0F * (1.0F - share), rainDrift_, tilt, 1.6F,
            std::nullopt);
    // Flakes let light through, so they look as bright as the sky from every side.
    const Quat along(Vec3{0.0F, 1.0F, 0.0F},
                     glm::normalize(Vec3{-wind.x * 3.0F, 1.7F, -wind.y * 3.0F}));
    scatter(ModelPart::SnowFlake, weather.rain * 4200.0F * share, snowDrift_, along, 1.8F,
            glm::min(daylight * 0.85F, Vec3{1.0F}));
}

void Game::DrawDrift(const Vec3& eye, std::vector<Puff>& puffs) const {
    const Weather& weather = weather_.Current();
    const float snow = Smoothstep(0.9F, 1.25F, weather.wind) *
                       SnowCover(weather_.SnowLine(), eye.y) * (1.0F - weather.dust);
    const float strength = std::max(weather.dust, snow);
    if (strength < 0.02F) {
        return;
    }
    constexpr float kBox = 52.0F;
    constexpr int kCount = 64;
    const Vec3 tint = snow > weather.dust ? Vec3{0.42F, 0.44F, 0.47F} : Vec3{0.40F, 0.28F, 0.17F};
    Random random(9);
    for (int i = 0; i < kCount; ++i) {
        const Vec2 start{random.Range(0.0F, kBox), random.Range(0.0F, kBox)};
        const float rise = random.Range(0.2F, 5.0F);
        const float size = random.Range(3.0F, 8.0F);
        const float haste = i % 2 == 0 ? 1.0F : 2.0F; // Not all at the same speed.
        const auto wrap = [](float value, float center) {
            const float low = center - (kBox * 0.5F);
            return value - (std::floor((value - low) / kBox) * kBox);
        };
        const float x = wrap(start.x + (dustDrift_.x * haste), eye.x);
        const float z = wrap(start.y + (dustDrift_.z * haste), eye.z);
        const float distance = std::hypot(x - eye.x, z - eye.z);
        // Fades out at the edge, where it wraps, and close by, where it would fill the view.
        const float fade = Smoothstep(3.0F, 9.0F, distance) *
                           (1.0F - Smoothstep(kBox * 0.36F, kBox * 0.5F, distance));
        if (fade > 0.02F) {
            puffs.push_back({.position = {x, field_->Height(x, z) + rise, z},
                             .size = size,
                             .traits = {random.Unit(), 0.0F, 0.0F, 0.0F},
                             .tint = PackColor(tint, 0.42F * strength * fade)});
        }
    }
}

void Game::DrawBirds() {
    if (LampLevel(hour_) > 0.6F || weather_.Current().rain > 0.4F ||
        weather_.Current().wind > 1.1F) {
        return;
    }
    const auto time = static_cast<float>(std::fmod(seconds_, 7200.0));
    for (int i = 0; i < 7; ++i) {
        const auto n = static_cast<float>(i);
        const Vec3 center =
            i < 3 ? town_.wagonPosition : Vec3{(n - 4.0F) * 260.0F, 0.0F, (n * 90.0F) - 460.0F};
        const float radius = 34.0F + (9.0F * n);
        const float angle = (time * (0.16F - (0.008F * n))) + (n * 1.9F);
        const Vec3 at{center.x + (std::cos(angle) * radius), 0.0F,
                      center.z + (std::sin(angle) * radius)};
        const float height = std::max(0.0F, field_->Height(center.x, center.z)) + 42.0F +
                             (6.0F * n) + (3.0F * std::sin((time * 0.3F) + n));
        const Quat heading = YawRotation(YawOf({-std::sin(angle), std::cos(angle)})) *
                             glm::angleAxis(-0.3F, Vec3{0.0F, 0.0F, 1.0F});
        // A few beats, then a long glide.
        const float cycle = std::fmod((time * 0.35F) + (n * 0.7F), 4.0F);
        const float beat = cycle < 1.0F ? std::sin(cycle * kPi * 6.0F) : 0.15F;
        DrawBird(draws_, {{at.x, height, at.z}, heading}, beat, 1.35F);
    }
}

void Game::AddLights(float lamps, RenderScene& scene) const {
    const auto flicker = [this](float seed) {
        const auto t = static_cast<float>(std::fmod(seconds_, 1000.0));
        return 0.86F + (0.09F * std::sin((t * 9.1F) + seed)) +
               (0.05F * std::sin((t * 23.7F) + (seed * 2.0F)));
    };
    const Vec3 fire{1.0F, 0.42F, 0.13F};
    for (const Vec3& at : Hearths()) {
        scene.lights.push_back({.position = at + Vec3{0.0F, 0.8F, 0.0F},
                                .reach = 15.0F,
                                .color = fire * (0.30F + (0.50F * lamps)) * flicker(at.x)});
    }
    if (lamps > 0.02F) {
        for (const Vec3& at : town_.lamps) {
            scene.lights.push_back({.position = at,
                                    .reach = 12.0F,
                                    .color = Vec3{0.95F, 0.55F, 0.24F} * lamps * 0.6F});
        }
    }
}

void Game::OnExtract(double alpha, RenderScene& scene) {
    const auto blend = static_cast<float>(alpha);
    if (!flying_ && player_ && horse_) {
        Vec3 focus = (mounted_ ? horse_ : player_)->At(blend).position;
        if (fall_) {
            focus = fall_->body.At(blend)[0].position - Vec3{0.0F, 0.9F, 0.0F};
        }
        follow_.Update(camera_, focus, mounted_, Aiming(), collision_->Physics(), *field_,
                       frameSeconds_);
        const float shake = fight_.Sights().Shaking();
        const auto beat = static_cast<float>(std::fmod(seconds_, 100.0)) * 47.0F;
        camera_.yaw += shake * shake * 0.035F * std::sin(beat);
        camera_.pitch += shake * shake * 0.045F * std::sin((beat * 1.31F) + 1.0F);
        if (portrait_) {
            PlacePortraitCamera(*portrait_);
        }
    }
    scene.camera = camera_;
    scene.environment =
        EvaluateEnvironment(hour_, weather_.Current(), seconds_, weather_.Wetness());
    const Vec3 flash = Vec3{0.42F, 0.46F, 0.60F} * weather_.Flash();
    scene.environment.skyZenith += flash * 0.7F;
    scene.environment.skyHorizon += flash;
    scene.environment.snowLine = weather_.SnowLine();
    view_.Extract(scene);
    if (!meshes_.identity) {
        return;
    }

    const auto fixed = [&](MeshHandle mesh, const Bounds& bounds) {
        scene.statics.push_back({.mesh = mesh,
                                 .instances = meshes_.identity,
                                 .count = 1,
                                 .bounds = bounds,
                                 .material = Material::Object});
    };
    fixed(meshes_.buildings, buildingBounds_);
    fixed(meshes_.wagon, wagonBounds_);
    fixed(meshes_.mine, mineBounds_);

    const float lamps = LampLevel(hour_);
    Instance windows;
    windows.tint = lamps > 0.05F
                       ? PackColor(Vec3{0.62F, 0.44F, 0.24F} * (0.25F + (0.45F * lamps)), 0.75F)
                       : PackColor({0.13F, 0.16F, 0.20F}, 1.0F);
    scene.dynamics.push_back({meshes_.windows, {windows}, false});

    draws_.Clear();
    DrawActors(blend);
    DrawHorses(scene);
    DrawPeople(scene);
    DrawFalling(camera_.position, scene.environment.skyHorizon);
    DrawDrift(camera_.position, scene.puffs);
    DrawBirds();
    const auto time = static_cast<float>(std::fmod(seconds_, 1000.0));
    DrawRailway(blend);
    fight_.Loose().Draw(draws_, blend);
    fight_.Sights().Draw(draws_, scene.puffs, scene.lights, blend);
    draws_.Add(ModelPart::WindmillBlades,
               {town_.windmillHub, glm::angleAxis(time * 0.9F, Vec3{0.0F, 0.0F, 1.0F})}, Vec3{0.5F},
               Vec3{1.0F});
    for (const Vec3& at : town_.lamps) {
        draws_.Add(ModelPart::Lantern, {at}, Vec3{0.5F} * (0.25F + (0.75F * lamps)), Vec3{1.0F},
                   lamps > 0.05F);
    }
    for (const Vec3& at : Hearths()) {
        const float leap = 1.0F + (0.16F * std::sin((time * 11.0F) + at.x));
        draws_.Add(ModelPart::Flame, {at, YawRotation(time * 2.0F)}, Vec3{0.5F}, {1.0F, leap, 1.0F},
                   true);
    }
    for (std::size_t i = 0; i < town_.mail.size(); ++i) {
        if (!quest_.Collected(i)) {
            const Vec3 at = town_.mail[i];
            draws_.Add(i == 0 ? ModelPart::Satchel : ModelPart::Letter,
                       {at, YawRotation(static_cast<float>(i) * 1.7F)}, Vec3{0.5F},
                       Vec3{i == 0 ? 1.15F : 1.4F});
            if (quest_.GetStage() == Quest::Stage::CollectMail) {
                scene.lights.push_back(
                    {.position = at + Vec3{0.0F, 0.7F, 0.0F},
                     .reach = 3.0F,
                     .color = Vec3{1.0F, 0.85F, 0.5F} * (1.1F + (0.7F * std::sin(time * 3.0F)))});
            }
        }
    }
    DrawHunt(time, scene);
    for (std::size_t i = 0; i < kModelParts; ++i) {
        const auto part = static_cast<ModelPart>(i);
        const std::vector<Instance>& instances = draws_.Instances(part);
        if (!instances.empty()) {
            const bool shadow = part != ModelPart::RainDrop && part != ModelPart::SnowFlake &&
                                part != ModelPart::Bolt && part != ModelPart::Flame &&
                                part != ModelPart::Lantern && part != ModelPart::Spark &&
                                part != ModelPart::HoofPrint;
            scene.dynamics.push_back({meshes_.parts[i], instances, shadow});
        }
    }
    AddLights(lamps, scene);
    if (portrait_ && lamps > 0.02F) { // At night they hold a lantern up, so to speak.
        scene.lights.push_back(
            {.position = camera_.position + Vec3{0.0F, 0.7F, 0.0F} - (camera_.Right() * 0.9F),
             .reach = 9.0F,
             .color = Vec3{0.95F, 0.72F, 0.50F} * lamps});
    }
}

bool Game::MayPose() const {
    return !flying_ && player_ && horse_ && placed_ && !quest_.InFight() && !fall_ && !dialog_ &&
           rise_ >= 1.0F && !player_->Swimming() && !horse_->Swimming();
}

bool Game::ShowPortrait(const std::optional<Portrait>& portrait) {
    if (!portrait) {
        portrait_.reset();
        return true;
    }
    if (!portrait_) {
        if (!MayPose()) {
            return false;
        }
        studio_ = FindStudio();
    }
    portrait_ = portrait;
    return true;
}

Game::Studio Game::FindStudio() const {
    Vec3 spot = PlayerPosition();
    if (mounted_) { // Beside the horse, which steps out of the picture.
        spot = field_->Ground(spot.x, spot.z);
    }
    const Vec3 chest = spot + Vec3{0.0F, 1.3F, 0.0F};
    const Vec3 toSun = EvaluateEnvironment(hour_, weather_.Current(), seconds_, 0.0F).toSun;
    const float sunny = std::atan2(toSun.x, toSun.z);
    // Light from the side shows a face best. Take the best side with nothing in the way.
    Studio best{.position = spot, .yaw = sunny + 0.7F};
    float most = -1.0F;
    for (const float side : {0.7F, -0.7F, 1.2F, -1.2F, 0.2F, 1.8F, -1.8F, 2.5F, -2.5F}) {
        const float yaw = sunny + side;
        const Vec3 back{std::sin(yaw), 0.0F, std::cos(yaw)}; // From the player to the camera.
        const auto hit =
            collision_->Physics().CastRay(chest, back, 5.5F, PhysicsWorld::RayTargets::Fixed);
        const float room = hit ? hit->distance : 5.5F;
        if (room > most + 0.5F) {
            most = room;
            best.yaw = yaw;
        }
    }
    return best;
}

void Game::PlacePortraitCamera(const Portrait& portrait) {
    const float head =
        cast_ && RealisticPeople() ? cast_->Bones(Body::Rider).RestPosition(6).y + 0.07F : 1.62F;
    const float close = Smoothstep(0.0F, 1.0F, portrait.close);
    camera_.verticalFov = glm::radians(30.0F);
    const float slope = std::tan(camera_.verticalFov * 0.5F);
    // Half of what the view shows from top to bottom, and the height in its middle.
    const float half = std::lerp((head + 0.62F) * 0.5F, 0.27F, close);
    const float middle = std::lerp((head + 0.10F) * 0.5F, head - 0.02F, close);
    const float distance = half / slope;
    camera_.yaw = studio_.yaw;
    camera_.pitch = std::lerp(-0.05F, 0.0F, close);
    camera_.position = studio_.position + Vec3{0.0F, middle, 0.0F} -
                       (camera_.Forward() * distance) - (camera_.Right() * (portrait.aside * half));
    camera_.position.y = std::max(camera_.position.y,
                                  field_->Height(camera_.position.x, camera_.position.z) + 0.25F);
}

void Game::PlaceCamera(Vec3 position, float yaw, float pitch) {
    position.y += std::max(0.0F, field_->Height(position.x, position.z));
    camera_.position = position;
    camera_.yaw = yaw;
    camera_.pitch = pitch;
}

void Game::PlacePlayer(float x, float z) {
    constexpr float kLimit = TerrainField::kHalfExtent - 50.0F;
    if (!std::isfinite(x) || !std::isfinite(z) || std::abs(x) > kLimit || std::abs(z) > kLimit ||
        !player_ || !horse_) {
        return;
    }
    PhysicsWorld& physics = collision_->Physics();
    if (fall_) {
        fall_->body.Remove(physics);
        fall_.reset();
    }
    const Vec3 up{0.0F, 0.3F, 0.0F};
    horse_->Teleport(physics,
                     {field_->Ground(x + (mounted_ ? 0.0F : 2.2F), z) + up, horse_->Current().yaw});
    player_->Teleport(physics, {field_->Ground(x, z) + up, player_->Current().yaw});
    placed_ = false;
}

std::string Game::Save() const {
    if (flying_ || !player_ || !horse_ || !placed_) {
        return {};
    }
    // A fight is not saved. The game continues from just before it.
    const bool fighting = quest_.InFight() && checkpoint_.has_value();
    return Encode({.day = day_,
                   .hour = hour_,
                   .weather = static_cast<std::uint32_t>(weather_.Preset()),
                   .stage = static_cast<std::uint32_t>(quest_.SavedStage()),
                   .mail = quest_.Mail(),
                   .fate = static_cast<std::uint32_t>(quest_.ColesFate()),
                   .letters = quest_.Letters(),
                   .tully = static_cast<std::uint32_t>(quest_.TullysFate()),
                   .vane = static_cast<std::uint32_t>(quest_.VanesFate()),
                   .mounted = fighting ? checkpoint_->mounted : mounted_,
                   .player = fighting ? checkpoint_->player : player_->Current(),
                   .horse = fighting ? checkpoint_->horse : horse_->Current()});
}

Result<void> Game::Restore(std::string_view text) {
    auto data = Decode(text);
    if (!data) {
        return std::unexpected(data.error());
    }
    if (flying_ || config_.freshStart || !player_ || !horse_) {
        return {};
    }
    if (!quest_.Restore(data->stage, data->mail, data->fate, data->letters, data->tully,
                        data->vane)) {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
                                     .subsystem = "save",
                                     .message = "the saved story does not add up",
                                     .recoverability = Recoverability::Recoverable,
                                     .resource = {},
                                     .context = {}});
    }
    PhysicsWorld& physics = collision_->Physics();
    fight_.Disperse(physics);
    prepared_ = false;
    SetRailway();
    leg_.reset();
    lit_ = {};
    checkpoint_.reset();
    script_.clear();
    const auto place = [&](Walker& walker, Motion motion) {
        // The land may have changed since the game was saved.
        const float ground = field_->Height(motion.position.x, motion.position.z);
        motion.position.y = std::max(motion.position.y, ground) + 0.05F;
        walker.Teleport(physics, motion);
    };
    place(*player_, data->player);
    place(*horse_, data->horse);
    mounted_ = data->mounted;
    day_ = data->day;
    hour_ = std::fmod(data->hour, 24.0);
    exposure_.Clear();
    weather_.Restore(data->weather);
    dialog_.reset();
    placed_ = false;
    follow_.Reset(data->player.yaw);
    return {};
}

SoundState Game::Sound() const {
    const Vec3 at = PlayerPosition();
    const Weather& weather = weather_.Current();
    const auto nearness = [&](const Vec3& source, float reach) {
        return 1.0F - Smoothstep(1.0F, reach, glm::distance(at, source));
    };
    SoundState sound;
    sound.wind = 0.15F + (0.85F * weather.wind);
    sound.rain = weather.rain * (1.0F - SnowShare(TemperatureHere()));
    sound.river = 1.0F - Smoothstep(10.0F, 110.0F, TerrainField::RiverDistance(at.x, at.z));
    sound.night = LampLevel(hour_) * (1.0F - weather.rain);
    for (const Vec3& hearth : Hearths()) {
        sound.fire = std::max(sound.fire, nearness(hearth, 16.0F));
    }
    sound.thunder = static_cast<float>(weather_.Thunderclaps());
    sound.progress = static_cast<float>(quest_.Progress());
    sound.talk = static_cast<float>(talkCount_);
    sound.whistle = static_cast<float>(whistleCount_);
    sound.shots = static_cast<float>(fight_.Shots());
    sound.gangShots = static_cast<float>(fight_.GangShots());
    sound.blasts = static_cast<float>(fight_.Loose().Blasts());
    sound.breaks = static_cast<float>(fight_.Loose().Breaks());
    sound.hurts = static_cast<float>(hurts_);
    sound.reloads = static_cast<float>(fight_.Reloads());
    // Quiet again while nobody at the mine has noticed anything.
    const bool sneaking =
        quest_.GetStage() == Quest::Stage::Assault && fight_.GetPhase() == Gunfight::Phase::Waiting;
    sound.tension = quest_.InFight() && !quest_.Deciding() && !sneaking ? 1.0F : 0.0F;
    sound.rumble = fight_.Slope().Moving() ? 1.0F : 0.0F;
    if (train_.Placed() && train_.GetState() != Train::State::Wrecked) {
        const float near = nearness(train_.On(Train::Express, Vec3{0.0F}).position, 190.0F);
        sound.train = near * train_.Speed() / Train::kSpeed;
        sound.squeal = train_.GetState() == Train::State::Braking ? near : 0.0F;
    }
    sound.horn = static_cast<float>(horns_);
    if (!flying_ && player_ && horse_) {
        sound.swimming = mounted_ ? horse_->SwimBlend() : player_->SwimBlend();
        sound.footsteps = static_cast<float>(player_->Footfalls());
        sound.hoofbeats = static_cast<float>(horse_->Footfalls());
    }
    return sound;
}

std::string Game::StatusJson() const {
    const WorldView::Status status = view_.GetStatus();
    const Creatures::Counts life = creatures_.Count();
    JsonObject json;
    json.Number("hour", hour_);
    json.Text("weather", weather_.Name());
    json.Integer("day", day_);
    json.Number("temperature", static_cast<double>(TemperatureHere()));
    json.Text("weatherTitle", weather_.Title(TemperatureHere()));
    json.Integer("weatherChanges", weatherChanges_);
    json.Number("snowLine", static_cast<double>(weather_.SnowLine()));
    json.Number("strain", static_cast<double>(exposure_.Strain()));
    json.Boolean("freezing", exposure_.Freezing());
    json.Integer("strikes", weather_.Strikes());
    json.Integer("chunksActive", status.chunks.active);
    json.Integer("chunksPending",
                 status.chunks.requested + status.chunks.loading + status.chunks.ready);
    json.Integer("grassCells", status.grass.active);
    json.Number("completeRadius", static_cast<double>(status.completeRadius));
    json.Integer("animals", life.animals);
    json.Integer("fleeing", life.fleeing);
    json.Integer("people", life.people);
    json.Boolean("flying", flying_);
    if (collision_ != nullptr) {
        json.Integer("bodies", collision_->Physics().Stats().bodies);
    }
    if (flying_ || !player_ || !horse_) {
        return json.Finish();
    }

    const Vec3 at = PlayerPosition();
    const Walker& mover = mounted_ ? *horse_ : *player_;
    json.Boolean("placed", placed_);
    json.Boolean("mayPose", MayPose());
    json.Number("x", static_cast<double>(at.x));
    json.Number("y", static_cast<double>(at.y));
    json.Number("z", static_cast<double>(at.z));
    json.Number("speed", static_cast<double>(mover.Speed()));
    json.Boolean("grounded", mover.Grounded());
    json.Boolean("swimming", mover.Swimming());
    json.Boolean("mounted", mounted_);
    json.Number("horseDistance",
                static_cast<double>(glm::distance(at, horse_->Current().position)));
    json.Integer("stage", static_cast<int>(quest_.GetStage()));
    json.Integer("mail", static_cast<int>(quest_.Mail()));
    json.Integer("progress", quest_.Progress());
    json.Text("objective", quest_.Objective());
    const float yaw = follow_.Yaw();
    json.Number("heading", Bearing({-std::sin(yaw), -std::cos(yaw)}));
    auto marker = quest_.Marker(at);
    if (quest_.GetStage() == Quest::Stage::Trail && quest_.ColesFate() != Quest::Fate::Captured &&
        Tracks() > 0.0F) {
        marker.reset(); // The tracks show the way.
    } else if (quest_.GetStage() == Quest::Stage::Ambush ||
               quest_.GetStage() == Quest::Stage::Assault) {
        marker = fight_.Site().center;
    } else if (quest_.GetStage() == Quest::Stage::Boarding ||
               (quest_.GetStage() == Quest::Stage::Roofs && !braked_ && !Aboard())) {
        marker = train_.On(Train::Tail, Vec3{0.0F}).position;
    } else if (quest_.GetStage() == Quest::Stage::Roofs && !braked_) {
        marker = train_.Lever();
    } else if (quest_.InFight()) {
        marker = fight_.Outlaws().LeaderPosition();
    }
    json.Integer("fate", static_cast<int>(quest_.ColesFate()));
    json.Integer("letters", quest_.Letters());
    json.Integer("tully", static_cast<int>(quest_.TullysFate()));
    json.Integer("vane", static_cast<int>(quest_.VanesFate()));
    json.Boolean("aboard", Aboard());
    json.Number("trainSpeed", static_cast<double>(train_.Speed()));
    json.Boolean("bridge", !blown_);
    if (quest_.GetStage() == Quest::Stage::Boarding || quest_.GetStage() == Quest::Stage::Roofs) {
        json.Number("bridgeDistance", static_cast<double>(Railway::BridgeStart() - train_.Front()));
    }
    json.Number("tracks",
                quest_.GetStage() == Quest::Stage::Trail ? static_cast<double>(Tracks()) : 0.0);
    json.Boolean("fighting", quest_.InFight());
    json.Boolean("noticed", quest_.InFight() && fight_.GetPhase() != Gunfight::Phase::Waiting);
    json.Boolean("slid", slid_);
    json.Number("health", static_cast<double>(vitality_.Health()));
    json.Boolean("armed", quest_.GetStage() != Quest::Stage::MeetMarshal);
    json.Boolean("drawn", drawn_ > 0.0F || fight_.Gun().Reloading());
    json.Boolean("aiming", Aiming());
    json.Boolean("reloading", fight_.Gun().Reloading());
    json.Boolean("down", fall_.has_value());
    json.Boolean("slow", slow_ > 0.0F);
    json.Integer("loaded", fight_.Gun().Loaded());
    json.Integer("sticks", fight_.Sticks());
    json.Integer("hits", fight_.Hits());
    json.Integer("hurts", hurts_);
    json.Integer("outlaws", fight_.Outlaws().Standing());
    // Nearest to the player: the camera swings around as it turns, and the mark would jump.
    if (const auto threat = fight_.Outlaws().Nearest(PlayerPosition());
        threat && quest_.InFight() && !quest_.Deciding()) {
        const Vec3 to = *threat - camera_.position;
        json.Number("threatBearing", Bearing({to.x, to.z}));
        json.Number("threatPitch",
                    static_cast<double>(std::atan2(to.y, std::hypot(to.x, to.z)) - camera_.pitch));
    }
    if (marker) {
        const Vec2 offset{marker->x - at.x, marker->z - at.z};
        json.Number("markerBearing", Bearing(offset));
        // On the train, what counts is how much of the line is left.
        const bool racing = quest_.GetStage() == Quest::Stage::Roofs && !braked_;
        json.Number(
            "markerDistance",
            static_cast<double>(racing ? std::max(0.0F, Railway::BridgeStart() - train_.Front())
                                       : glm::length(offset)));
    }
    std::string_view prompt;
    switch (action_) {
    case Action::Talk:
        prompt = person_ && creatures_.IsMarshal(*person_) ? "Speak with the marshal" : "Talk";
        break;
    case Action::Collect: prompt = "Pick up"; break;
    case Action::Kindle: prompt = "Light the fire"; break;
    case Action::Mount: prompt = "Mount"; break;
    case Action::Dismount: prompt = "Dismount"; break;
    case Action::Judge: prompt = "Take him to the marshal"; break;
    case Action::Leap: prompt = "Jump aboard"; break;
    case Action::Brake: prompt = "Pull the brake"; break;
    case Action::None: break;
    }
    json.Text("prompt", dialog_ ? "Continue" : prompt);
    json.Text("choice", action_ != Action::Judge                       ? ""
                        : quest_.GetStage() == Quest::Stage::Reckoning ? "Let him go"
                        : quest_.GetStage() == Quest::Stage::Brink     ? "Send him away"
                                                                       : "Leave him to the storm");
    const Line line =
        dialog_ ? dialog_->lines[dialog_->index] : (subtitleSeconds_ > 0.0F ? subtitle_ : Line{});
    json.Text("speaker", line.speaker);
    json.Text("line", line.text);
    return json.Finish();
}

} // namespace frontier
