#include "frontier/gameplay/gang.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace frontier {

namespace {

constexpr Vec3 kChest{0.0F, 1.30F, 0.0F};

Vec2 Flat(const Vec3& v) {
    return {v.x, v.z};
}

float Approach(float value, float target, float maxStep) {
    return value + std::clamp(target - value, -maxStep, maxStep);
}

HumanLook OutlawLook(std::uint64_t seed) {
    HumanLook look = RandomLook(seed);
    look.hasSkirt = false;
    look.hasHat = true;
    look.hasVest = true;
    look.vest = {0.060F, 0.050F, 0.045F};
    look.trousers = {0.090F, 0.080F, 0.075F};
    look.body = Body::Drover;
    look.dye = Vec3{0.30F, 0.28F, 0.27F} + (Vec3{0.05F} * static_cast<float>(seed % 3U));
    return look;
}

HumanLook TullyLook() {
    HumanLook look = OutlawLook(9);
    look.shirt = {0.055F, 0.075F, 0.060F};
    look.hat = {0.160F, 0.110F, 0.060F};
    look.hair = {0.330F, 0.130F, 0.045F};
    look.dye = {0.30F, 0.42F, 0.34F};
    look.height = 1.06F;
    return look;
}

HumanLook VaneLook() {
    HumanLook look = OutlawLook(6);
    look.shirt = {0.420F, 0.400F, 0.360F};
    look.vest = {0.120F, 0.060F, 0.070F};
    look.trousers = {0.060F, 0.060F, 0.070F};
    look.hat = {0.060F, 0.055F, 0.055F};
    look.hair = {0.420F, 0.400F, 0.370F};
    look.dye = {0.42F, 0.30F, 0.33F};
    look.height = 1.0F;
    return look;
}

HumanLook RuthLook() {
    HumanLook look = RandomLook(4);
    look.body = Body::Homesteader;
    look.hasSkirt = true;
    look.hasVest = look.hasHat = false;
    look.shirt = look.trousers = {0.130F, 0.180F, 0.260F};
    look.hair = {0.200F, 0.180F, 0.160F};
    look.dye = {0.46F, 0.52F, 0.62F};
    look.height = 0.97F;
    return look;
}

HumanLook ColeLook() {
    HumanLook look = OutlawLook(4);
    look.shirt = {0.300F, 0.040F, 0.035F};
    look.hat = {0.030F, 0.028F, 0.028F};
    look.hair = {0.320F, 0.300F, 0.280F};
    look.dye = {0.55F, 0.20F, 0.18F};
    look.height = 1.04F;
    return look;
}

HumanLook LeaderLook(Chief chief) {
    switch (chief) {
    case Chief::Tully: return TullyLook();
    case Chief::Vane: return VaneLook();
    case Chief::Cole: break;
    }
    return ColeLook();
}

} // namespace

FightSite BuildAmbush(const TerrainField& field) {
    FightSite site;
    const float x = TerrainField::RiverCenter(TerrainField::kFordZ) - 36.0F;
    const float z = TerrainField::kFordZ;
    site.center = field.Ground(x, z);
    const auto place = [&](ThingKind kind, float dx, float dz, float lift, float yaw) {
        const BodyTransform at{field.Ground(x + dx, z + dz) + Vec3{0.0F, lift, 0.0F},
                               YawRotation(yaw)};
        site.things.push_back({.kind = kind, .current = at, .previous = at});
    };
    const auto beam = [&](const Vec3& at, const Vec3& size, const Quat& rotation,
                          std::uint32_t structure, float shade) {
        const BodyTransform start{at, rotation};
        site.things.push_back({.kind = ThingKind::Beam,
                               .current = start,
                               .previous = start,
                               .size = size,
                               .tint = Vec3{0.230F, 0.160F, 0.100F} * shade,
                               .structure = structure});
    };
    // Crates with a plank on top hide a crouching man and let a standing one shoot.
    for (const float dz : {-9.0F, 0.5F, 9.0F}) {
        for (const float side : {-0.85F, 0.0F, 0.85F}) {
            place(ThingKind::Crate, 0.0F, dz + side, 0.43F, side * 0.1F);
        }
        const Vec3 top = field.Ground(x, z + dz) + Vec3{0.0F, 1.02F, 0.0F};
        beam(top, {0.34F, 0.18F, 2.5F}, Quat{1.0F, 0.0F, 0.0F, 0.0F}, 0, 1.0F);
        site.gunmen.push_back(field.Ground(x - 1.25F, z + dz) + Vec3{0.0F, 0.05F, 0.0F});
    }
    place(ThingKind::Powder, -0.6F, -6.4F, 0.48F, 0.3F);
    place(ThingKind::Powder, 0.2F, -5.6F, 0.48F, 1.3F);
    place(ThingKind::Powder, -0.4F, 5.6F, 0.48F, 0.9F);
    place(ThingKind::Powder, -8.6F, -13.6F, 0.48F, 0.1F); // At the foot of the tower.
    place(ThingKind::Powder, -7.8F, -14.3F, 0.48F, 2.0F);
    for (const Vec2& at : {Vec2{0.4F, -4.0F}, Vec2{-0.5F, 3.6F}, Vec2{0.3F, 6.8F},
                           Vec2{-11.0F, -10.0F}, Vec2{-10.2F, -10.3F}}) {
        place(ThingKind::Barrel, at.x, at.y, 0.48F, at.x);
    }

    // The tower: four legs, a floor, a rail on each side and a roof.
    const Vec3 foot = field.Ground(x - 9.0F, z - 15.0F);
    constexpr float kFloor = 4.4F;
    for (const float sx : {-1.0F, 1.0F}) {
        for (const float sz : {-1.0F, 1.0F}) {
            const Vec3 ground = field.Ground(foot.x + (sx * 1.15F), foot.z + (sz * 1.15F));
            const float top = foot.y + kFloor + 2.5F;
            const float bottom = ground.y - 0.2F;
            beam({ground.x, (top + bottom) * 0.5F, ground.z}, {0.18F, top - bottom, 0.18F},
                 Quat{1.0F, 0.0F, 0.0F, 0.0F}, FightSite::kTower, 0.8F);
        }
        beam(foot + Vec3{sx * 1.25F, kFloor + 0.85F, 0.0F}, {0.07F, 0.14F, 2.5F},
             Quat{1.0F, 0.0F, 0.0F, 0.0F}, FightSite::kTower, 1.1F);
        beam(foot + Vec3{0.0F, kFloor + 0.85F, sx * 1.25F}, {2.5F, 0.14F, 0.07F},
             Quat{1.0F, 0.0F, 0.0F, 0.0F}, FightSite::kTower, 1.1F);
        // Braces, which make it look built rather than balanced.
        beam(foot + Vec3{0.0F, kFloor * 0.5F, sx * 1.27F}, {0.09F, 4.4F, 0.06F},
             glm::angleAxis(0.52F * sx, Vec3{0.0F, 0.0F, 1.0F}), FightSite::kTower, 0.9F);
    }
    for (int i = 0; i < 5; ++i) {
        const float across = (static_cast<float>(i) - 2.0F) * 0.51F;
        beam(foot + Vec3{across, kFloor, 0.0F}, {0.50F, 0.10F, 2.6F}, Quat{1.0F, 0.0F, 0.0F, 0.0F},
             FightSite::kTower, 1.0F + (0.08F * static_cast<float>(i % 2)));
    }
    beam(foot + Vec3{0.0F, kFloor + 2.55F, 0.0F}, {3.1F, 0.10F, 3.1F},
         glm::angleAxis(0.10F, Vec3{0.0F, 0.0F, 1.0F}), FightSite::kTower, 0.6F);
    site.lookout = foot + Vec3{0.2F, kFloor + 0.08F, 0.0F};

    const auto lifted = [&](float px, float pz) {
        return field.Ground(px, pz) + Vec3{0.0F, 0.1F, 0.0F};
    };
    // Two riders on the near bank close the way back.
    site.riders = {lifted(x + 92.0F, z - 58.0F), lifted(x + 96.0F, z + 56.0F)};
    site.leader = lifted(x - 13.0F, z + 4.0F);
    for (const Vec2& at :
         {Vec2{-60.0F, 2.0F}, Vec2{-95.0F, 40.0F}, Vec2{-100.0F, 110.0F}, Vec2{-85.0F, 190.0F},
          Vec2{-110.0F, 280.0F}, Vec2{-150.0F, 380.0F}, Vec2{-190.0F, 480.0F}}) {
        site.escape.push_back(field.Ground(x + at.x, z + at.y));
    }
    return site;
}

FightSite BuildCampSite(const TerrainField& field, const HighCamp& camp, const CampCrew& crew) {
    FightSite site;
    site.chief = Chief::Tully;
    site.center = camp.center;
    const auto lifted = [&](float x, float z, float lift = 0.1F) {
        return field.Ground(x, z) + Vec3{0.0F, lift, 0.0F};
    };
    const auto place = [&](ThingKind kind, const Vec3& at, float yaw, std::uint32_t structure = 0) {
        const BodyTransform start{at, YawRotation(yaw)};
        site.things.push_back(
            {.kind = kind, .current = start, .previous = start, .structure = structure});
    };
    const auto beam = [&](const Vec3& at, const Vec3& size, std::uint32_t structure, float shade) {
        const BodyTransform start{at};
        site.things.push_back({.kind = ThingKind::Beam,
                               .current = start,
                               .previous = start,
                               .size = size,
                               .tint = Vec3{0.230F, 0.160F, 0.100F} * shade,
                               .structure = structure});
    };
    // Barricades that look down the valley, with the slope at their shoulder.
    std::vector<Vec2> covers{{-1840.0F, 12.0F}, {-1840.0F, 22.0F}, {-1841.0F, 32.0F}};
    if (crew.avengers) {
        covers.insert(covers.end(), {{-1846.0F, 3.0F}, {-1848.0F, 40.0F}});
    }
    for (const Vec2& at : covers) {
        for (const float side : {-0.85F, 0.0F, 0.85F}) {
            place(ThingKind::Crate, lifted(at.x, at.y + side, 0.43F), side * 0.1F);
        }
        beam(lifted(at.x, at.y, 1.02F), {0.34F, 0.18F, 2.5F}, 0, 1.0F);
        site.gunmen.push_back(lifted(at.x - 1.25F, at.y, 0.05F));
    }
    for (const Vec2& at : {Vec2{-1852.5F, 24.5F}, Vec2{-1851.0F, 26.0F}, Vec2{-1845.0F, -7.0F}}) {
        place(ThingKind::Barrel, lifted(at.x, at.y, 0.48F), at.x);
    }

    // The powder store: a shelf on legs, out in the open, where a spark can hurt nobody. Or so
    // the miners thought.
    constexpr std::uint32_t kStore = FightSite::kPowderStore;
    const Vec3 foot = camp.powder;
    constexpr float kFloor = 1.1F;
    for (const float sx : {-1.0F, 1.0F}) {
        for (const float sz : {-1.0F, 1.0F}) {
            const Vec3 ground = field.Ground(foot.x + (sx * 1.35F), foot.z + (sz * 1.35F));
            const float top = foot.y + kFloor + 1.95F;
            const float bottom = std::min(ground.y, foot.y) - 0.3F;
            beam({ground.x, (top + bottom) * 0.5F, ground.z}, {0.16F, top - bottom, 0.16F}, kStore,
                 0.8F);
        }
    }
    for (int i = 0; i < 6; ++i) {
        const float across = (static_cast<float>(i) - 2.5F) * 0.50F;
        beam(foot + Vec3{across, kFloor, 0.0F}, {0.48F, 0.10F, 3.0F}, kStore,
             1.0F + (0.08F * static_cast<float>(i % 2)));
    }
    beam(foot + Vec3{0.0F, kFloor + 2.0F, 0.0F}, {3.4F, 0.10F, 3.4F}, kStore, 0.6F);
    for (const Vec2& at : {Vec2{-0.8F, -0.7F}, Vec2{0.0F, -0.8F}, Vec2{0.8F, -0.6F},
                           Vec2{-0.7F, 0.3F}, Vec2{0.5F, 0.4F}}) {
        place(ThingKind::Powder, foot + Vec3{at.x, kFloor + 0.51F, at.y}, at.x, kStore);
    }
    const Vec2 downhill = glm::normalize(Vec2{-54.0F, -78.0F});
    site.slope = SnowSlope{.top = {-1796.0F, 100.0F},
                           .direction = downhill,
                           .length = 118.0F,
                           .halfWidth = 17.0F,
                           .weakest = foot + Vec3{0.0F, 1.0F, 0.0F},
                           .reach = 28.0F,
                           .lowest = camp.center.y + 1.5F};

    if (crew.horses) {
        site.riders = {lifted(-1868.0F, 4.0F)};
    }
    site.leader = lifted(-1862.0F, 16.0F);
    // Back down the trail, past whoever came up it.
    for (const Vec2& at : {Vec2{-1820.0F, 14.0F}, Vec2{-1764.0F, 12.0F}, Vec2{-1716.0F, -24.0F},
                           Vec2{-1680.0F, -72.0F}, Vec2{-1674.0F, -168.0F}, Vec2{-1602.0F, -246.0F},
                           Vec2{-1506.0F, -258.0F}}) {
        site.escape.push_back(field.Ground(at.x, at.y));
    }
    site.ruth = camp.sister;
    if (crew.cole) {
        site.cole = camp.brother;
    }
    return site;
}

FightSite BuildTrainSite(const TerrainField& field, const Train& train, const TrainCrew& crew) {
    FightSite site;
    site.chief = Chief::Vane;
    site.center = train.On(Train::Tail, Vec3{0.0F}).position;
    const auto on = [&train](Train::Car car, float x, float height, float z) {
        return train.On(car, {x, height + 0.05F, z}).position;
    };
    constexpr float kDeck = Train::kDeck;
    constexpr float kRoof = Train::kRoof;
    site.gunmen = {on(Train::Boxcar, 0.0F, kRoof, 1.5F), on(Train::Flat, -0.7F, kDeck, 0.6F),
                   on(Train::Express, 0.3F, kRoof, 3.0F)};
    if (!crew.warned) {
        site.gunmen.push_back(on(Train::Tail, 0.6F, kDeck, -1.4F));
        site.gunmen.push_back(on(Train::Express, -0.5F, kRoof, -3.0F));
    }
    if (crew.tully) {
        site.tully = on(Train::Flat, 0.8F, kDeck, 3.0F);
    }
    site.leader = on(Train::Engine, 0.2F, kDeck, 2.3F);
    // Loose freight, some of which should not travel with passengers.
    const auto place = [&](ThingKind kind, Train::Car car, float x, float z) {
        const Pose at = train.On(car, {x, kDeck + 0.48F, z});
        const BodyTransform start{at.position, at.rotation};
        site.things.push_back({.kind = kind, .current = start, .previous = start});
    };
    place(ThingKind::Powder, Train::Flat, 0.2F, -1.6F);
    place(ThingKind::Powder, Train::Flat, 0.9F, -1.2F);
    place(ThingKind::Crate, Train::Flat, -0.8F, 1.9F);
    place(ThingKind::Crate, Train::Flat, 0.9F, 1.6F);
    place(ThingKind::Barrel, Train::Tail, -0.9F, -1.2F);
    place(ThingKind::Crate, Train::Tail, 0.7F, -0.4F);
    if (crew.cole) {
        site.cole =
            field.Ground(site.center.x - 60.0F, site.center.z - 12.0F) + Vec3{0.0F, 0.1F, 0.0F};
    }
    return site;
}

Result<Gang::Outlaw*> Gang::Add(PhysicsWorld& physics, Role role, const Vec3& at, bool mounted) {
    Outlaw outlaw;
    outlaw.role = role;
    switch (role) {
    case Role::Leader: outlaw.look = LeaderLook(chief_); break;
    case Role::Tully: outlaw.look = TullyLook(); break;
    case Role::Cole: outlaw.look = ColeLook(); break;
    case Role::Ruth: outlaw.look = RuthLook(); break;
    default: outlaw.look = OutlawLook(outlaws_.size() + 20U); break;
    }
    outlaw.coat = std::array{Vec3{0.050F, 0.042F, 0.040F}, Vec3{0.330F, 0.300F, 0.270F},
                             Vec3{0.260F, 0.120F, 0.050F}}[outlaws_.size() % 3U];
    outlaw.mounted = mounted;
    outlaw.turn = outlaws_.size() % 2U == 0U ? 1.0F : -1.0F;
    outlaw.timer = random_.Range(0.2F, 1.8F);
    const Motion start{at, YawOf({1.0F, 0.0F})};
    auto walker = Walker::Create(physics, HumanTuning(), start);
    if (!walker) {
        return std::unexpected(walker.error());
    }
    outlaw.walker = std::make_unique<Walker>(*walker);
    if (mounted) {
        auto horse = Walker::Create(physics, HorseTuning(), start);
        if (!horse) {
            outlaw.walker->Remove(physics);
            return std::unexpected(horse.error());
        }
        outlaw.horse = std::make_unique<Walker>(*horse);
    }
    outlaws_.push_back(std::move(outlaw));
    return &outlaws_.back();
}

Result<void> Gang::Spawn(PhysicsWorld& physics, const FightSite& site) {
    Clear(physics);
    chief_ = site.chief;
    escape_ = site.escape;
    const auto add = [&](Role role, const Vec3& at, bool mounted) -> Result<void> {
        const auto added = Add(physics, role, at, mounted);
        return added ? Result<void>{} : std::unexpected(added.error());
    };
    if (auto done = add(Role::Leader, site.leader, chief_ != Chief::Vane); !done) {
        return done;
    }
    for (const Vec3& at : site.gunmen) {
        if (auto done = add(Role::Gunman, at, false); !done) {
            return done;
        }
    }
    if (site.tully) {
        if (auto done = add(Role::Tully, *site.tully, false); !done) {
            return done;
        }
    }
    if (site.lookout) {
        if (auto done = add(Role::Lookout, *site.lookout, false); !done) {
            return done;
        }
    }
    for (const Vec3& at : site.riders) {
        if (auto done = add(Role::Rider, at, true); !done) {
            return done;
        }
    }
    for (const auto& [role, at] : {std::pair{Role::Ruth, site.ruth}, {Role::Cole, site.cole}}) {
        if (!at) {
            continue;
        }
        const auto added = Add(physics, role, *at, true);
        if (!added) {
            return std::unexpected(added.error());
        }
        Outlaw& person = **added;
        person.mood = Mood::Idle;
        if (role == Role::Ruth) { // Her horse stands beside her.
            person.mounted = false;
            person.horse->Teleport(
                physics, {field_->Ground(at->x + 2.6F, at->z + 0.8F) + Vec3{0.0F, 0.1F, 0.0F},
                          std::numbers::pi_v<float>});
        }
    }
    return {};
}

Result<void> Gang::SpawnParty(PhysicsWorld& physics, const Party& party, const Vec3& near) {
    Clear(physics);
    chief_ = party.captive.value_or(Chief::Cole);
    float aside = 3.0F;
    for (const auto& [role, comes] : {std::pair{Role::Leader, party.captive.has_value()},
                                      {Role::Ruth, party.ruth},
                                      {Role::Cole, party.cole}}) {
        if (!comes) {
            continue;
        }
        const Vec3 at = field_->Ground(near.x + 5.0F, near.z + aside) + Vec3{0.0F, 0.1F, 0.0F};
        aside -= 3.0F;
        const auto added = Add(physics, role, at, true);
        if (!added) {
            return std::unexpected(added.error());
        }
        (*added)->mood = Mood::Captive;
    }
    return {};
}

void Gang::Clear(PhysicsWorld& physics) {
    for (const Outlaw& outlaw : outlaws_) {
        outlaw.walker->Remove(physics);
        if (outlaw.horse) {
            outlaw.horse->Remove(physics);
        }
        if (outlaw.body) {
            outlaw.body->Remove(physics);
        }
        if (outlaw.horseBody) {
            outlaw.horseBody->Remove(physics);
        }
    }
    outlaws_.clear();
    shots_.clear();
    leaderDead_ = false;
}

void Gang::Attack() {
    for (Outlaw& outlaw : outlaws_) {
        if (outlaw.mood == Mood::Waiting) {
            outlaw.mood = Mood::Fighting;
        }
    }
}

std::optional<Vec3> Gang::Waiting(Friend who) const {
    const Role role = who == Friend::Ruth ? Role::Ruth : Role::Cole;
    const auto found = std::ranges::find(outlaws_, role, &Outlaw::role);
    return found == outlaws_.end() || found->mood != Mood::Idle ? std::nullopt
                                                                : std::optional(PositionOf(*found));
}

void Gang::Join(PhysicsWorld& physics, Friend who) {
    const Role role = who == Friend::Ruth ? Role::Ruth : Role::Cole;
    const auto found = std::ranges::find(outlaws_, role, &Outlaw::role);
    if (found == outlaws_.end() || found->mood != Mood::Idle) {
        return;
    }
    found->mood = Mood::Captive;
    if (!found->mounted) {
        found->riseFrom = LimbsOf(*found, 1.0F, 0.0F);
        found->rise = 0.0F;
        found->horse->Teleport(physics, found->walker->Current());
        found->mounted = true;
    }
}

Vec3 Gang::PositionOf(const Outlaw& outlaw) {
    if (outlaw.body) {
        return outlaw.body->Position();
    }
    return outlaw.mounted ? outlaw.horse->Current().position : outlaw.walker->Current().position;
}

AnimalMotion Gang::Gait(const Outlaw& outlaw, float alpha, float seconds) {
    return {.phase = outlaw.horse->PhaseAt(alpha),
            .stride = outlaw.horse->Stride() * 1.5F,
            .seconds = seconds,
            .saddled = true,
            .speed = outlaw.horse->Speed()};
}

HumanMotion Gang::MotionOf(const Outlaw& outlaw, float alpha, float seconds) {
    const bool kneeling = outlaw.mood == Mood::Beaten;
    HumanMotion motion{.seconds = seconds + (outlaw.turn * 5.0F),
                       .riding = outlaw.mounted,
                       .aim = outlaw.aim,
                       .aimPitch = outlaw.aimPitch,
                       .aimYaw = outlaw.aimYaw,
                       .recoil = outlaw.recoil,
                       .crouch = outlaw.crouch,
                       .flinch = outlaw.flinch,
                       .surrender = kneeling ? 1.0F : 0.0F,
                       .armed = outlaw.mood < Mood::Down || outlaw.aim > 0.0F};
    if (!outlaw.mounted) {
        motion.phase = outlaw.walker->PhaseAt(alpha);
        motion.stride = outlaw.walker->Stride();
    }
    return motion;
}

HorseLimbs Gang::HorseLimbsOf(const Outlaw& outlaw, float alpha, float seconds) {
    if (outlaw.horseBody) {
        return outlaw.horseBody->At(alpha);
    }
    const Motion at = outlaw.horse->At(alpha);
    const HorseLimbs limbs =
        PoseHorse({at.position, YawRotation(at.yaw)}, Gait(outlaw, alpha, seconds));
    return outlaw.horseRiseFrom && outlaw.rise < 1.0F
               ? MixLimbs(*outlaw.horseRiseFrom, limbs, Smoothstep(0.0F, 1.0F, outlaw.rise))
               : limbs;
}

HumanDraw Gang::DrawnOf(const Outlaw& outlaw, float alpha, float seconds) const {
    const Motion at = (outlaw.mounted ? outlaw.horse : outlaw.walker)->At(alpha);
    HumanDraw person{.root = {at.position, YawRotation(at.yaw)},
                     .look = outlaw.look,
                     .motion = MotionOf(outlaw, alpha, seconds)};
    if (outlaw.mounted) {
        person.root = person.root * shape_.seat(Gait(outlaw, alpha, seconds));
    }
    return person;
}

HumanLimbs Gang::LimbsOf(const Outlaw& outlaw, float alpha, float seconds) const {
    if (outlaw.body) {
        return outlaw.body->At(alpha);
    }
    const HumanDraw person = DrawnOf(outlaw, alpha, seconds);
    const HumanLimbs limbs = PoseHuman(person.root, person.look, person.motion);
    return outlaw.riseFrom && outlaw.rise < 1.0F
               ? MixLimbs(*outlaw.riseFrom, limbs, Smoothstep(0.0F, 1.0F, outlaw.rise))
               : limbs;
}

void Gang::Drop(Outlaw& outlaw, const Vec3& velocity, PhysicsWorld& physics) {
    if (outlaw.body) {
        return;
    }
    const HumanLimbs limbs = LimbsOf(outlaw, 1.0F, 0.0F);
    outlaw.body =
        HumanTumble::Start(physics, limbs, HumanParts(limbs, outlaw.look.height, velocity));
    outlaw.mood = Mood::Down;
    outlaw.mounted = false;
    outlaw.down = 0.0F;
    outlaw.riseFrom.reset();
    ++falls_;
}

void Gang::DropHorse(Outlaw& outlaw, const Vec3& extra, PhysicsWorld& physics) {
    if (!outlaw.horse || outlaw.horseBody) {
        return;
    }
    const Vec3 speed = outlaw.horse->Velocity();
    if (outlaw.mounted) {
        // Over the neck, which is where a falling horse sends its rider.
        Drop(outlaw, (speed * 1.15F) + extra + Vec3{0.0F, 4.5F, 0.0F}, physics);
    }
    const HorseLimbs limbs = HorseLimbsOf(outlaw, 1.0F, 0.0F);
    outlaw.horseBody = HorseTumble::Start(
        physics, limbs, HorseParts(limbs, speed + (extra * 0.6F) + Vec3{0.0F, 1.0F, 0.0F}));
    outlaw.horseHealth = 0.0F;
    ++falls_;
}

void Gang::StandUp(Outlaw& outlaw, PhysicsWorld& physics) {
    if (!outlaw.body) {
        return;
    }
    outlaw.riseFrom = outlaw.body->At(1.0F);
    outlaw.rise = 0.0F;
    const Vec3 at = outlaw.body->Position();
    const Vec3 ground = field_->Ground(at.x, at.z);
    outlaw.walker->Teleport(physics, {{at.x, std::max(ground.y, at.y - 0.4F) + 0.05F, at.z},
                                      outlaw.walker->Current().yaw});
    outlaw.body->Remove(physics);
    outlaw.body.reset();
}

void Gang::Release(PhysicsWorld& physics, bool captive) {
    for (Outlaw& outlaw : outlaws_) {
        if (outlaw.role != Role::Leader || outlaw.mood != Mood::Beaten) {
            continue;
        }
        outlaw.riseFrom = LimbsOf(outlaw, 1.0F, 0.0F);
        if (outlaw.horseBody) {
            outlaw.horseRiseFrom = outlaw.horseBody->At(1.0F);
            outlaw.horseBody->Remove(physics);
            outlaw.horseBody.reset();
        }
        Motion man = outlaw.walker->Current();
        if (!outlaw.horse) {
            // There were horses on the train. His is led out beside it.
            man.position = field_->Ground(man.position.x - 7.0F, man.position.z + 2.0F) +
                           Vec3{0.0F, 0.1F, 0.0F};
            auto horse = Walker::Create(physics, HorseTuning(), man);
            if (!horse) {
                outlaw.mood = Mood::Down;
                continue;
            }
            outlaw.horse = std::make_unique<Walker>(*horse);
            outlaw.riseFrom.reset();
        }
        outlaw.horse->Teleport(physics, man);
        outlaw.rise = 0.0F;
        outlaw.mounted = true;
        outlaw.mood = captive ? Mood::Captive : Mood::Leaving;
    }
}

Vec2 Gang::Steer(const Vec3& from, const Vec2& toGoal, const PhysicsWorld& physics) const {
    const float length = glm::length(toGoal);
    if (length < 0.01F) {
        return Vec2{0.0F};
    }
    const float straight = std::atan2(toGoal.y, toGoal.x);
    constexpr float kLook = 9.0F;
    for (const float turn : {0.0F, 0.45F, -0.45F, 0.95F, -0.95F, 1.5F, -1.5F}) {
        const Vec2 heading{std::cos(straight + turn), std::sin(straight + turn)};
        const Vec3 ahead =
            field_->Ground(from.x + (heading.x * kLook), from.z + (heading.y * kLook));
        const float rise = ahead.y - from.y;
        const bool passable = ahead.y > -1.0F && std::abs(rise) < kLook * 0.75F;
        const Vec3 direction = glm::normalize(Vec3{heading.x, rise / kLook, heading.y});
        if (passable &&
            !physics.CastRay(from + Vec3{0.0F, 1.1F, 0.0F}, direction, kLook).has_value()) {
            return heading;
        }
    }
    return toGoal / length;
}

void Gang::FireAt(Outlaw& outlaw, const Target& target, const PhysicsWorld& physics) {
    const Vec3 muzzle = shape_.muzzle(DrawnOf(outlaw, 1.0F, 0.0F));
    const float distance = glm::distance(muzzle, target.chest);
    const float speed = glm::length(target.velocity - target.carried);
    // Distance and movement both spoil the aim, so riding hard is a defence.
    const float chance = std::clamp(0.46F - (distance * 0.0036F) - (speed * 0.022F) -
                                        (outlaw.mounted ? 0.10F : 0.0F),
                                    0.05F, 0.42F);
    const bool good = random_.Unit() < chance;
    Vec3 goal = target.chest;
    if (!good) {
        const float side = random_.Unit() < 0.5F ? -1.0F : 1.0F;
        const Vec3 toTarget = glm::normalize(target.chest - muzzle);
        const Vec3 aside = glm::normalize(glm::cross(toTarget, Vec3{0.0F, 1.0F, 0.0F}));
        goal += (aside * side * random_.Range(0.6F, 1.6F)) +
                Vec3{0.0F, random_.Range(-0.8F, 0.7F), 0.0F};
    }
    GangShot shot{.muzzle = muzzle, .direction = glm::normalize(goal - muzzle)};
    const float reach = good ? glm::distance(goal, muzzle) : 160.0F;
    if (const auto wall = physics.CastRay(muzzle, shot.direction, reach)) {
        shot.end = wall->position;
        shot.body = wall->body;
    } else {
        shot.end = muzzle + (shot.direction * reach);
        shot.hit = good;
    }
    shots_.push_back(shot);
    outlaw.recoil = 1.0F;
    quiet_ = random_.Range(0.45F, 0.95F);
}

void Gang::StepFighter(Outlaw& outlaw, const Target& target, PhysicsWorld& physics, float seconds) {
    const Motion& self = (outlaw.mounted ? outlaw.horse : outlaw.walker)->Current();
    const Vec3 eye =
        self.position + kChest + (outlaw.mounted ? Vec3{0.0F, 0.85F, 0.0F} : Vec3{0.0F});
    const Vec3 offset = target.chest - eye;
    const float distance = glm::length(offset);
    const float bearing = YawOf(Flat(offset));
    const bool engaged =
        outlaw.mood == Mood::Fighting && target.standing && distance < target.sight;
    outlaw.aimPitch = std::atan2(offset.y, glm::length(Flat(offset)));
    const float turned = std::remainder(bearing - self.yaw, 2.0F * std::numbers::pi_v<float>);
    outlaw.aimYaw = outlaw.mounted ? std::clamp(turned, -2.0F, 2.0F) : 0.0F;

    outlaw.timer -= seconds;
    const bool hides = outlaw.role == Role::Gunman || outlaw.role == Role::Tully;
    if (outlaw.timer <= 0.0F) {
        if (!engaged) {
            outlaw.peeking = false;
            outlaw.timer = 0.4F;
        } else if (!outlaw.peeking) {
            outlaw.peeking = true;
            outlaw.burst = 1 + static_cast<int>(random_.Next() % 3U);
            outlaw.timer = random_.Range(0.65F, 1.0F); // Time to see it coming.
        } else if (outlaw.burst > 0) {
            const bool facing = !outlaw.mounted || std::abs(turned) < 2.0F;
            if (quiet_ <= 0.0F && outlaw.aim > 0.9F && facing) {
                FireAt(outlaw, target, physics);
                --outlaw.burst;
                outlaw.timer = random_.Range(0.45F, 0.80F);
            }
        } else {
            outlaw.peeking = false;
            outlaw.timer = hides ? random_.Range(1.3F, 3.0F) : random_.Range(0.9F, 2.2F);
        }
    }
    const bool fights = outlaw.mood == Mood::Fighting;
    outlaw.aim = Approach(outlaw.aim, outlaw.peeking ? 1.0F : 0.0F, 4.0F * seconds);
    outlaw.crouch =
        Approach(outlaw.crouch, hides && fights && !outlaw.peeking ? 1.0F : 0.0F, 4.0F * seconds);
    if (!outlaw.mounted) {
        MoveIntent intent;
        intent.facing = outlaw.mood == Mood::Waiting && target.hidden ? self.yaw : bearing;
        outlaw.walker->Step(physics, intent, {}, seconds);
    }
}

void Gang::StepRide(Outlaw& outlaw, const Target& target, PhysicsWorld& physics, float seconds) {
    const Vec3 position = outlaw.horse->Current().position;
    const Vec2 toTarget = Flat(target.position) - Flat(position);
    const float distance = glm::length(toTarget);
    Vec2 goal{0.0F};
    float pace = 0.0F; ///< Share of a full gallop.
    if (outlaw.mood == Mood::Idle) {
        // Waits.
    } else if (!outlaw.mounted) {
        // Riderless: away from the noise, then stand.
        goal = -toTarget;
        pace = distance < 70.0F ? 0.75F : 0.0F;
    } else if (outlaw.mood == Mood::Fighting && outlaw.role == Role::Rider) {
        // Round and round the target, closing in or backing off to keep the range.
        const Vec2 around{-toTarget.y * outlaw.turn, toTarget.x * outlaw.turn};
        const float range = std::clamp((distance - 25.0F) / 12.0F, -1.0F, 1.0F);
        goal = around + (toTarget * range * 1.4F);
        pace = distance > 45.0F ? 0.95F : 0.48F;
    } else if (outlaw.mood == Mood::Running) {
        outlaw.running += seconds;
        if (outlaw.waypoint < escape_.size()) {
            goal = Flat(escape_[outlaw.waypoint]) - Flat(position);
            if (glm::length(goal) < 14.0F) {
                ++outlaw.waypoint;
            }
        }
        // He can always be caught by someone who rides hard, and never quite gets away.
        pace = distance < 30.0F ? 0.86F : std::max(0.45F, 0.86F - ((distance - 30.0F) * 0.008F));
        if (outlaw.waypoint >= escape_.size() || outlaw.running > 55.0F) {
            DropHorse(outlaw, Vec3{0.0F}, physics); // The horse has no more to give.
            return;
        }
    } else if (outlaw.mood == Mood::Captive) {
        goal = toTarget;
        pace = distance > 30.0F ? 1.0F : distance > 14.0F ? 0.7F : distance > 7.0F ? 0.22F : 0.0F;
        if (distance > 90.0F) {
            const Vec2 back = Flat(target.position) - (toTarget / distance * 45.0F);
            const Vec3 spot = field_->Ground(back.x, back.y);
            if (spot.y > -0.8F) {
                outlaw.horse->Teleport(physics, {spot + Vec3{0.0F, 0.1F, 0.0F}, YawOf(toTarget)});
            }
        }
    } else if (outlaw.mood == Mood::Leaving) {
        // East, as Cole was told. From the train there is only the way back.
        goal = chief_ == Chief::Vane ? Vec2{-0.7F, -1.0F} : Vec2{1.0F, -0.35F};
        pace = 0.75F;
    }
    MoveIntent intent;
    if (pace > 0.0F && outlaw.rise >= 1.0F) {
        intent.direction = Steer(position, goal, physics) * pace;
        intent.run = true;
    }
    std::vector<Obstacle> obstacles;
    for (const Outlaw& other : outlaws_) {
        if (&other != &outlaw && other.horse && !other.horseBody) {
            obstacles.push_back({other.horse->Current().position, 0.9F});
        }
    }
    outlaw.horse->Step(physics, intent, obstacles, seconds);
}

void Gang::StepFriend(Outlaw& outlaw, PhysicsWorld& physics, float seconds) {
    constexpr float kReach = 60.0F;
    const Motion self = outlaw.horse->Current();
    const Vec3 eye = self.position + kChest + Vec3{0.0F, 0.85F, 0.0F};
    std::optional<std::size_t> nearest;
    Vec3 goal{0.0F};
    for (std::size_t i = 0; i < outlaws_.size(); ++i) {
        const Outlaw& other = outlaws_[i];
        if (other.mood != Mood::Fighting || other.crouch > 0.6F) {
            continue;
        }
        const Vec3 chest =
            LimbsOf(other, 1.0F, 0.0F)[static_cast<std::size_t>(HumanLimb::Chest)].position;
        if (glm::distance(chest, eye) < (nearest ? glm::distance(goal, eye) : kReach)) {
            nearest = i;
            goal = chest;
        }
    }
    outlaw.timer -= seconds;
    outlaw.aim = Approach(outlaw.aim, nearest ? 1.0F : 0.0F, 3.0F * seconds);
    if (!nearest) {
        return;
    }
    const Vec3 offset = goal - eye;
    const float turned =
        std::remainder(YawOf(Flat(offset)) - self.yaw, 2.0F * std::numbers::pi_v<float>);
    outlaw.aimYaw = std::clamp(turned, -2.0F, 2.0F);
    outlaw.aimPitch = std::atan2(offset.y, glm::length(Flat(offset)));
    if (outlaw.timer > 0.0F || outlaw.aim < 0.9F || std::abs(turned) > 2.0F) {
        return;
    }
    outlaw.timer = random_.Range(1.6F, 3.2F);
    outlaw.recoil = 1.0F;
    const Vec3 muzzle = shape_.muzzle(DrawnOf(outlaw, 1.0F, 0.0F));
    GangShot shot{
        .muzzle = muzzle, .end = goal, .direction = glm::normalize(goal - muzzle), .hit = false};
    if (const auto wall =
            physics.CastRay(muzzle, shot.direction, glm::distance(goal, muzzle) - 0.3F)) {
        shot.end = wall->position;
        shot.body = wall->body;
    } else if (random_.Unit() < 0.45F) {
        Shoot({*nearest, false, {.limb = static_cast<std::size_t>(HumanLimb::Chest)}},
              shot.direction, physics);
    }
    shots_.push_back(shot);
}

void Gang::StepDown(Outlaw& outlaw, PhysicsWorld& physics, float seconds) {
    if (!outlaw.body) {
        return;
    }
    outlaw.down += seconds;
    outlaw.body->Step(physics);
    const bool settled = outlaw.down > 2.2F && outlaw.body->Speed(physics) < 1.2F;
    if (outlaw.role == Role::Leader && !leaderDead_ && (settled || outlaw.down > 6.0F)) {
        StandUp(outlaw, physics);
        outlaw.mood = Mood::Beaten;
        outlaw.aim = outlaw.crouch = 0.0F;
    }
}

void Gang::Step(const Target& target, const Wreckage& wreckage, PhysicsWorld& physics,
                const Ready& ready, float seconds) {
    shots_.clear();
    quiet_ -= seconds;
    const bool othersDone = Standing() <= 1;
    for (Outlaw& outlaw : outlaws_) {
        outlaw.recoil = std::max(0.0F, outlaw.recoil - (5.0F * seconds));
        outlaw.flinch = std::max(0.0F, outlaw.flinch - (3.0F * seconds));
        outlaw.rise = std::min(1.0F, outlaw.rise + (1.25F * seconds));
        if (outlaw.horseBody) {
            outlaw.horseBody->Step(physics);
        } else if (outlaw.horse) {
            if (ready(outlaw.horse->Current().position)) {
                StepRide(outlaw, target, physics, seconds);
            } else {
                outlaw.horse->Hold();
            }
        }
        if (outlaw.body) {
            StepDown(outlaw, physics, seconds);
            continue;
        }
        if (outlaw.role == Role::Leader && outlaw.mood == Mood::Fighting &&
            (othersDone || outlaw.health <= 45.0F)) {
            if (outlaw.horse) {
                outlaw.mood = Mood::Running;
                outlaw.health = 80.0F; // Two good hits, or one very good one.
            } else {
                outlaw.mood = Mood::Beaten; // Nowhere to go.
                outlaw.peeking = false;
                outlaw.aim = outlaw.crouch = 0.0F;
            }
        }
        if (outlaw.role == Role::Lookout && outlaw.mood <= Mood::Fighting &&
            ready(outlaw.walker->Current().position) && !wreckage.Stands(FightSite::kTower)) {
            outlaw.health = 0.0F;
            Drop(outlaw, {random_.Range(-1.5F, 1.5F), 1.0F, random_.Range(-1.5F, 1.5F)}, physics);
            continue;
        }
        if (!outlaw.mounted && !ready(outlaw.walker->Current().position)) {
            outlaw.walker->Hold();
        } else if (outlaw.mood <= Mood::Fighting) {
            StepFighter(outlaw, target, physics, seconds);
        } else if (outlaw.role == Role::Cole && outlaw.mounted) {
            if (ready(outlaw.horse->Current().position)) {
                StepFriend(outlaw, physics, seconds);
            }
        } else {
            outlaw.aim = Approach(outlaw.aim, 0.0F, 4.0F * seconds);
            if (!outlaw.mounted) {
                outlaw.walker->Step(physics, {}, {}, seconds);
            }
        }
    }
    // Whoever was let go is out of the story once he is out of sight.
    std::erase_if(outlaws_, [&](const Outlaw& outlaw) {
        const bool gone = outlaw.mood == Mood::Leaving &&
                          glm::distance(PositionOf(outlaw), target.position) > 125.0F;
        if (gone) {
            outlaw.walker->Remove(physics);
            outlaw.horse->Remove(physics);
        }
        return gone;
    });
}

std::optional<Gang::Hit> Gang::Trace(const Ray& ray, float slack) const {
    std::optional<Hit> nearest;
    // The farther the target, the more a near miss counts. Hitting a rider with a mouse is hard.
    const auto forgiving = [&](const Vec3& at) {
        return slack + std::min(0.35F, 0.010F * glm::distance(at, ray.origin));
    };
    const auto consider = [&](std::size_t outlaw, bool horse, const std::optional<LimbHit>& hit) {
        if (hit && (!nearest || hit->distance < nearest->where.distance)) {
            nearest = Hit{outlaw, horse, *hit};
        }
    };
    for (std::size_t i = 0; i < outlaws_.size(); ++i) {
        const Outlaw& outlaw = outlaws_[i];
        if (Settled(outlaw)) {
            continue;
        }
        consider(i, false,
                 HitHuman(LimbsOf(outlaw, 1.0F, 0.0F), ray, forgiving(PositionOf(outlaw))));
        if (outlaw.horse) {
            consider(i, true, HitHorse(HorseLimbsOf(outlaw, 1.0F, 0.0F), ray, slack));
        }
    }
    return nearest;
}

void Gang::Shoot(const Hit& hit, const Vec3& direction, PhysicsWorld& physics) {
    Outlaw& outlaw = outlaws_[hit.outlaw];
    if (hit.horse) {
        if (outlaw.horseBody) {
            outlaw.horseBody->Push(physics, hit.where.limb, direction * 120.0F);
            return;
        }
        outlaw.horseHealth -= outlaw.mood == Mood::Running ? 50.0F : 40.0F;
        if (outlaw.horseHealth <= 0.0F &&
            (outlaw.role != Role::Leader || outlaw.mood == Mood::Running)) {
            DropHorse(outlaw, direction * 1.5F, physics);
        }
        return;
    }
    const auto push = [&] {
        if (outlaw.body) {
            outlaw.body->Push(physics, hit.where.limb, direction * 38.0F);
        }
    };
    if (outlaw.role == Role::Leader) {
        switch (outlaw.mood) {
        case Mood::Beaten: // A man on his knees. The player chose this.
            leaderDead_ = true;
            Drop(outlaw, outlaw.walker->Velocity() + (direction * 2.0F), physics);
            break;
        case Mood::Running:
            outlaw.flinch = 1.0F;
            outlaw.health -= BulletDamage(static_cast<HumanLimb>(hit.where.limb));
            if (outlaw.health > 0.0F) {
                break;
            }
            Drop(outlaw,
                 (outlaw.horse->Velocity() * 1.05F) + (direction * 3.0F) + Vec3{0.0F, 3.0F, 0.0F},
                 physics);
            break;
        case Mood::Down: break;
        default:
            outlaw.flinch = 1.0F;
            outlaw.health = std::max(
                20.0F, outlaw.health - BulletDamage(static_cast<HumanLimb>(hit.where.limb)));
            break;
        }
        push();
        return;
    }
    if (outlaw.body) {
        push();
        return;
    }
    outlaw.health -= BulletDamage(static_cast<HumanLimb>(hit.where.limb));
    outlaw.flinch = 1.0F;
    outlaw.timer = std::max(outlaw.timer, 0.45F); // A hit spoils the next shot.
    if (outlaw.health <= 0.0F) {
        const Vec3 carried = (outlaw.mounted ? outlaw.horse : outlaw.walker)->Velocity();
        Drop(outlaw, carried + (direction * 2.6F) + Vec3{0.0F, 1.2F, 0.0F}, physics);
        push();
    }
}

void Gang::Blast(const Explosion& explosion, PhysicsWorld& physics) {
    for (Outlaw& outlaw : outlaws_) {
        if (Settled(outlaw)) {
            continue;
        }
        const auto thrown = [&](const Vec3& at) {
            const Vec3 offset = at - explosion.center;
            const float distance = glm::length(offset);
            const float strength = 1.0F - (distance / (explosion.reach * 0.85F));
            if (strength <= 0.0F) {
                return Vec3{0.0F};
            }
            const Vec3 away = offset / std::max(distance, 0.3F);
            return ((away * 9.0F) + Vec3{0.0F, 7.5F, 0.0F}) * (0.45F + strength);
        };
        if (outlaw.horse && !outlaw.horseBody) {
            const Vec3 throwHorse = thrown(outlaw.horse->Current().position);
            if (glm::length(throwHorse) > 0.0F) {
                DropHorse(outlaw, throwHorse * 0.8F, physics);
            }
        }
        if (!outlaw.body) {
            const Vec3 throwMan = thrown(PositionOf(outlaw) + Vec3{0.0F, 0.9F, 0.0F});
            if (glm::length(throwMan) > 0.0F) {
                outlaw.health = 0.0F;
                Drop(outlaw, throwMan + (outlaw.mounted ? Vec3{0.0F} : outlaw.walker->Velocity()),
                     physics);
            }
        }
    }
}

void Gang::Sweep(const std::function<Vec3(const Vec3&)>& push, PhysicsWorld& physics) {
    for (Outlaw& outlaw : outlaws_) {
        if (Settled(outlaw) || outlaw.mood == Mood::Beaten) {
            continue;
        }
        if (outlaw.horse && !outlaw.horseBody) {
            const Vec3 carried = push(outlaw.horse->Current().position);
            if (glm::length(carried) > 0.0F) {
                DropHorse(outlaw, carried, physics);
            }
        }
        const Vec3 carried = push(PositionOf(outlaw));
        if (glm::length(carried) > 0.0F && !outlaw.body) {
            outlaw.health = 0.0F;
            Drop(outlaw, carried, physics);
        }
    }
}

void Gang::Trample(const Vec3& position, const Vec3& velocity, PhysicsWorld& physics) {
    if (glm::length(velocity) < 6.0F) {
        return;
    }
    const Vec2 nose = Flat(position) + (glm::normalize(Flat(velocity)) * 0.8F);
    for (Outlaw& outlaw : outlaws_) {
        const Vec3 at = PositionOf(outlaw);
        if (outlaw.mounted || outlaw.body || outlaw.mood > Mood::Fighting ||
            glm::distance(Flat(at), nose) > 1.25F || std::abs(at.y - position.y) > 1.8F) {
            continue;
        }
        outlaw.health = 0.0F;
        Drop(outlaw, (velocity * 1.1F) + Vec3{0.0F, 4.0F, 0.0F}, physics);
    }
}

std::size_t Gang::Standing() const {
    return static_cast<std::size_t>(std::ranges::count_if(
        outlaws_, [](const Outlaw& outlaw) { return outlaw.mood < Mood::Down; }));
}

std::optional<Vec3> Gang::Nearest(const Vec3& from, bool withLeader) const {
    std::optional<Vec3> nearest;
    for (const Outlaw& outlaw : outlaws_) {
        if (outlaw.mood >= Mood::Down || outlaw.crouch > 0.6F ||
            (outlaw.role == Role::Leader && !withLeader)) {
            continue;
        }
        const Vec3 chest =
            LimbsOf(outlaw, 1.0F, 0.0F)[static_cast<std::size_t>(HumanLimb::Chest)].position;
        if (!nearest || glm::distance(chest, from) < glm::distance(*nearest, from)) {
            nearest = chest;
        }
    }
    return nearest;
}

std::optional<Gang::Mood> Gang::LeaderMood() const {
    const auto leader = std::ranges::find(outlaws_, Role::Leader, &Outlaw::role);
    return leader == outlaws_.end() ? std::nullopt : std::optional(leader->mood);
}

Vec3 Gang::LeaderPosition() const {
    const auto leader = std::ranges::find(outlaws_, Role::Leader, &Outlaw::role);
    return leader == outlaws_.end() ? Vec3{0.0F} : PositionOf(*leader);
}

void Gang::CollectObstacles(const Vec3& near, std::vector<Obstacle>& out) const {
    for (const Outlaw& outlaw : outlaws_) {
        if (!outlaw.body && !outlaw.mounted && glm::distance(PositionOf(outlaw), near) < 6.0F) {
            out.push_back({PositionOf(outlaw), 0.35F});
        }
        if (outlaw.horse && !outlaw.horseBody &&
            glm::distance(outlaw.horse->Current().position, near) < 8.0F) {
            out.push_back({outlaw.horse->Current().position, 0.75F});
        }
    }
}

void Gang::Draw(std::vector<HumanDraw>& people, std::vector<HorseDraw>& horses, float alpha,
                float seconds) const {
    for (const Outlaw& outlaw : outlaws_) {
        const bool mixing = outlaw.rise < 1.0F;
        HumanDraw person = DrawnOf(outlaw, alpha, seconds);
        if (outlaw.horse) {
            const Motion ridden = outlaw.horse->At(alpha);
            HorseDraw horse{.root = {ridden.position, YawRotation(ridden.yaw)},
                            .coat = outlaw.coat,
                            .motion = Gait(outlaw, alpha, seconds)};
            if (outlaw.horseBody || (mixing && outlaw.horseRiseFrom)) {
                horse.limbs = HorseLimbsOf(outlaw, alpha, seconds);
                horse.root.position = (*horse.limbs)[0].position;
            }
            horses.push_back(horse);
        }
        if (outlaw.body || (mixing && outlaw.riseFrom)) {
            person.limbs = LimbsOf(outlaw, alpha, seconds);
            person.root.position = (*person.limbs)[0].position;
        }
        people.push_back(person);
    }
}

} // namespace frontier
