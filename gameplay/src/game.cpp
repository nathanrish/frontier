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
      view_(field_), creatures_(field_, town_), weather_(config.weather), quest_(town_),
      look_(PlayerLook()), hour_(config.startHour) {
    if (config.figures) {
        figure_.emplace();
    }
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
        loose_.push_back({ModelPart::Crate, start, start, {}});
    }
    for (const Vec3& at : town_.barrels) {
        const BodyTransform start{at};
        loose_.push_back({ModelPart::Barrel, start, start, {}});
    }
}

const Vec3& Game::PlayerPosition() const {
    if (flying_ || !player_ || !horse_) {
        return camera_.position;
    }
    return mounted_ ? horse_->Current().position : player_->Current().position;
}

void Game::OnFrame(const InputState& input, double deltaSeconds) {
    input_ = input;
    frameSeconds_ = static_cast<float>(deltaSeconds);
    if (flying_) {
        UpdateFlyCamera(camera_, input, frameSeconds_,
                        field_->Height(camera_.position.x, camera_.position.z));
        return;
    }
    const float keys =
        (input.IsDown(Key::Left) ? 1.0F : 0.0F) - (input.IsDown(Key::Right) ? 1.0F : 0.0F);
    follow_.Turn((keys * 1.9F * frameSeconds_) - (input.pointerDeltaX * kLookRadiansPerPixel),
                 -input.pointerDeltaY * kLookRadiansPerPixel);
    follow_.Zoom(input.wheelDelta);
    // Kept until a fixed step uses them, because a frame may run none.
    jumpQueued_ = jumpQueued_ || input.WasPressed(Key::Space);
    interactQueued_ = interactQueued_ || input.WasPressed(Key::E);
    whistleQueued_ = whistleQueued_ || input.WasPressed(Key::H);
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
    return {.direction = direction, .run = input_.IsDown(Key::Shift), .jump = jumpQueued_};
}

void Game::Say(std::string_view speaker, std::string_view text, float seconds) {
    subtitle_ = {speaker, text};
    subtitleSeconds_ = seconds;
    ++talkCount_;
}

void Game::UpdateAction() {
    action_ = Action::None;
    person_.reset();
    if (dialog_) {
        return;
    }
    if (mounted_) {
        action_ = horse_->Speed() < 3.0F ? Action::Dismount : Action::None;
        return;
    }
    const Vec3 position = player_->Current().position;
    if (quest_.MailNear(position, kPickupReach)) {
        action_ = Action::Collect;
        return;
    }
    person_ = creatures_.PersonNear(position, kTalkReach);
    const float toHorse = glm::distance(position, horse_->Current().position);
    const float toPerson =
        person_ ? glm::distance(position, creatures_.PositionOf(*person_)) : kTalkReach;
    if (person_ && toPerson < toHorse) {
        action_ = Action::Talk;
    } else if (toHorse < kMountReach) {
        action_ = Action::Mount;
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
            Say("Townsperson",
                creatures_.Greet(*person_, position, hour_, weather_.Current().rain > 0.3F), 5.0F);
        }
        break;
    case Action::Collect:
        if (const auto item = quest_.MailNear(position, kPickupReach)) {
            quest_.Collect(*item);
        }
        break;
    case Action::Mount: Mount(); break;
    case Action::Dismount: Dismount(); break;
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
    if (mounted_) {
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
    const MoveIntent intent = Intent();
    PhysicsWorld& physics = collision_->Physics();
    if (mounted_) {
        horse_->Step(physics, intent, {}, step);
        player_->Teleport(physics, horse_->Current());
        return;
    }
    std::vector<Obstacle> obstacles;
    creatures_.CollectObstacles(player_->Current().position, obstacles);
    // Two circles stand in for the horse's long body.
    const Motion& horse = horse_->Current();
    const Vec3 along = YawRotation(horse.yaw) * Vec3{0.0F, 0.0F, -0.55F};
    obstacles.push_back({horse.position + along, 0.42F});
    obstacles.push_back({horse.position - along, 0.42F});
    player_->Step(physics, intent, obstacles, step);
}

void Game::StepHorse(float step) {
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
    if (horseCalled_ > 0.0F && distance > 2.8F) {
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

void Game::StepLoose() {
    PhysicsWorld& physics = collision_->Physics();
    for (Loose& item : loose_) {
        item.previous = item.current;
        const bool supported = collision_->Ready(item.current.position);
        if (item.body) {
            if (const auto moved = physics.Transform(item.body)) {
                item.current = *moved;
            }
            if (!supported) {
                physics.Remove(item.body);
                item.body = {};
            }
        } else if (supported) {
            const bool crate = item.part == ModelPart::Crate;
            const ShapeDesc shape =
                crate ? ShapeDesc{BoxShape{Vec3{0.40F}}} : ShapeDesc{CylinderShape{0.32F, 0.45F}};
            if (const auto body = physics.AddDynamic({.shape = shape,
                                                      .position = item.current.position,
                                                      .rotation = item.current.rotation,
                                                      .mass = crate ? 22.0F : 26.0F})) {
                item.body = *body;
            }
        }
    }
}

void Game::OnFixedUpdate(double stepSeconds, JobSystem& jobs) {
    const auto step = static_cast<float>(stepSeconds);
    seconds_ += stepSeconds;
    if (config_.dayMinutes > 0.0) {
        hour_ = std::fmod(hour_ + (stepSeconds * 24.0 / (config_.dayMinutes * 60.0)), 24.0);
    }
    weather_.Step(step);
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

    subtitleSeconds_ = std::max(0.0F, subtitleSeconds_ - step);
    if (collision_->Ready(PlayerPosition())) {
        placed_ = true;
        UpdateAction();
        if (std::exchange(interactQueued_, false)) {
            Interact();
        }
        if (std::exchange(whistleQueued_, false)) {
            Whistle();
        }
        StepPlayer(step);
        jumpQueued_ = false;
        quest_.Step(PlayerPosition());
    } else {
        player_->Hold();
        if (mounted_) {
            horse_->Hold();
        }
    }
    StepHorse(step);
    StepLoose();
    if (dialog_) {
        if (const auto listener = creatures_.PersonNear(PlayerPosition(), kTalkReach * 1.5F)) {
            creatures_.Hold(*listener, PlayerPosition(), 1.0F);
        }
    }
    const float noise =
        mounted_ ? std::min(horse_->Stride(), 2.0F) : std::min(player_->Speed() / 4.0F, 1.2F);
    creatures_.Step({PlayerPosition(), noise}, hour_, collision_->Physics(), step);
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
    if (cast_) {
        for (std::size_t body = 0; body < kBodies; ++body) {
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
    const Motion horse = horse_->At(alpha);
    const Pose horsePose{horse.position, YawRotation(horse.yaw)};
    HorseDraw ride{.root = horsePose,
                   .coat = kHorseCoat,
                   .motion = {.phase = horse_->PhaseAt(alpha),
                              .stride = horse_->Stride() * 1.5F,
                              .grazing = horseGrazing_,
                              .seconds = seconds,
                              .saddled = true,
                              .speed = horse_->Speed()}};
    Settle(ride);
    const Pose seat =
        RealisticHorse() != nullptr ? HorseBody::Seat(ride.motion) : SaddleSeat(ride.motion);
    horses_.push_back(ride);
    if (mounted_) {
        people_.push_back({horsePose * seat, look_, {.seconds = seconds, .riding = true}});
    } else {
        const Motion player = player_->At(alpha);
        people_.push_back({{player.position, YawRotation(player.yaw)},
                           look_,
                           {.phase = player_->PhaseAt(alpha),
                            .stride = player_->Stride(),
                            .airborne = player_->Airborne(),
                            .swimming = player_->SwimBlend(),
                            .seconds = seconds}});
    }
}

void Game::DrawPeople(RenderScene& scene) {
    if (!figure_ && cast_ && meshes_.people.back().back()) {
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

void Game::DrawCast(const Cast& cast, RenderScene& scene) {
    constexpr float kNear = 22.0F;
    std::array<std::array<SkinnedBatch, Cast::kLevels>, kBodies> batches;
    for (const HumanDraw& person : people_) {
        const auto body = static_cast<std::size_t>(person.look.body);
        const float height = person.look.height;
        const Pose root = person.limbs ? Pose{person.limbs->front().position} : person.root;
        const bool far = glm::distance(root.position, camera_.position) > kNear;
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

void Game::DrawRain(const Vec3& eye) {
    const Weather& weather = weather_.Current();
    const int count = static_cast<int>(weather.rain * 1100.0F);
    constexpr float kBox = 26.0F;
    constexpr float kTall = 16.0F;
    const auto time = static_cast<float>(std::fmod(seconds_, 600.0));
    const Vec3 fall{weather.wind * 3.0F, -13.0F, weather.wind * 1.4F};
    const Quat tilt(Vec3{0.0F, 1.0F, 0.0F}, glm::normalize(-fall)); // Rotates one onto the other.
    // Drops are fixed in the world and wrap around the camera, so moving through them looks right.
    const auto wrap = [](float value, float center, float size) {
        const float low = center - (size * 0.5F);
        return low + (value - low) - (std::floor((value - low) / size) * size);
    };
    Random random(3);
    for (int i = 0; i < count; ++i) {
        const Vec3 start{random.Range(0.0F, kBox), random.Range(0.0F, kTall),
                         random.Range(0.0F, kBox)};
        const Vec3 at = start + (fall * time);
        const Vec3 drop{wrap(at.x, eye.x, kBox), wrap(at.y, eye.y, kTall), wrap(at.z, eye.z, kBox)};
        if (glm::distance(drop, eye) > 1.6F) { // Closer ones would look like sticks.
            draws_.Add(ModelPart::RainDrop, {drop, tilt});
        }
    }
}

void Game::DrawBirds() {
    if (LampLevel(hour_) > 0.6F || weather_.Current().rain > 0.4F) {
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
    for (const Vec3& at : {town_.townFire, town_.wagonFire}) {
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
        const Motion focus = mounted_ ? horse_->At(blend) : player_->At(blend);
        follow_.Update(camera_, focus.position, mounted_, false, collision_->Physics(), *field_,
                       frameSeconds_);
    }
    scene.camera = camera_;
    scene.environment =
        EvaluateEnvironment(hour_, weather_.Current(), seconds_, weather_.Wetness());
    const Vec3 flash = Vec3{0.42F, 0.46F, 0.60F} * weather_.Flash();
    scene.environment.skyZenith += flash * 0.7F;
    scene.environment.skyHorizon += flash;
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
    DrawRain(camera_.position);
    DrawBirds();
    const auto time = static_cast<float>(std::fmod(seconds_, 1000.0));
    for (const Loose& item : loose_) {
        draws_.Add(item.part, {glm::mix(item.previous.position, item.current.position, blend),
                               glm::slerp(item.previous.rotation, item.current.rotation, blend)});
    }
    draws_.Add(ModelPart::WindmillBlades,
               {town_.windmillHub, glm::angleAxis(time * 0.9F, Vec3{0.0F, 0.0F, 1.0F})}, Vec3{0.5F},
               Vec3{1.0F});
    for (const Vec3& at : town_.lamps) {
        draws_.Add(ModelPart::Lantern, {at}, Vec3{0.5F} * (0.25F + (0.75F * lamps)), Vec3{1.0F},
                   lamps > 0.05F);
    }
    for (const Vec3& at : {town_.townFire, town_.wagonFire}) {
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
    for (std::size_t i = 0; i < kModelParts; ++i) {
        const auto part = static_cast<ModelPart>(i);
        const std::vector<Instance>& instances = draws_.Instances(part);
        if (!instances.empty()) {
            const bool shadow = part != ModelPart::RainDrop && part != ModelPart::Flame &&
                                part != ModelPart::Lantern;
            scene.dynamics.push_back({meshes_.parts[i], instances, shadow});
        }
    }
    AddLights(lamps, scene);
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
    return Encode({.hour = hour_,
                   .weather = static_cast<std::uint32_t>(weather_.Preset()),
                   .stage = static_cast<std::uint32_t>(quest_.GetStage()),
                   .mail = quest_.Mail(),
                   .mounted = mounted_,
                   .player = player_->Current(),
                   .horse = horse_->Current()});
}

Result<void> Game::Restore(std::string_view text) {
    auto data = Decode(text);
    if (!data) {
        return std::unexpected(data.error());
    }
    if (flying_ || config_.freshStart || !player_ || !horse_) {
        return {};
    }
    if (!quest_.Restore(data->stage, data->mail)) {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
                                     .subsystem = "save",
                                     .message = "the saved story does not add up",
                                     .recoverability = Recoverability::Recoverable,
                                     .resource = {},
                                     .context = {}});
    }
    PhysicsWorld& physics = collision_->Physics();
    const auto place = [&](Walker& walker, Motion motion) {
        // The land may have changed since the game was saved.
        const float ground = field_->Height(motion.position.x, motion.position.z);
        motion.position.y = std::max(motion.position.y, ground) + 0.05F;
        walker.Teleport(physics, motion);
    };
    place(*player_, data->player);
    place(*horse_, data->horse);
    mounted_ = data->mounted;
    hour_ = std::fmod(data->hour, 24.0);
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
    sound.rain = weather.rain;
    sound.river = 1.0F - Smoothstep(10.0F, 110.0F, TerrainField::RiverDistance(at.x, at.z));
    sound.night = LampLevel(hour_) * (1.0F - weather.rain);
    sound.fire = std::max(nearness(town_.townFire, 16.0F), nearness(town_.wagonFire, 16.0F));
    sound.thunder = static_cast<float>(weather_.Thunderclaps());
    sound.progress = static_cast<float>(quest_.Progress());
    sound.talk = static_cast<float>(talkCount_);
    sound.whistle = static_cast<float>(whistleCount_);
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
    if (const auto marker = quest_.Marker(at)) {
        const Vec2 offset{marker->x - at.x, marker->z - at.z};
        json.Number("markerBearing", Bearing(offset));
        json.Number("markerDistance", static_cast<double>(glm::length(offset)));
    }
    std::string_view prompt;
    switch (action_) {
    case Action::Talk:
        prompt = person_ && creatures_.IsMarshal(*person_) ? "Speak with the marshal" : "Talk";
        break;
    case Action::Collect: prompt = "Pick up"; break;
    case Action::Mount: prompt = "Mount"; break;
    case Action::Dismount: prompt = "Dismount"; break;
    case Action::None: break;
    }
    json.Text("prompt", dialog_ ? "Continue" : prompt);
    const Line line =
        dialog_ ? dialog_->lines[dialog_->index] : (subtitleSeconds_ > 0.0F ? subtitle_ : Line{});
    json.Text("speaker", line.speaker);
    json.Text("line", line.text);
    return json.Finish();
}

} // namespace frontier
