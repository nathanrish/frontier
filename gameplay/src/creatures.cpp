#include "frontier/gameplay/creatures.h"

#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace frontier {

namespace {

constexpr float kTau = 2.0F * std::numbers::pi_v<float>;
constexpr float kCell = 170.0F;
constexpr float kSpawnRadius = 330.0F;
constexpr float kDespawnRadius = 460.0F;
constexpr float kDrawDistance = 340.0F;
constexpr int kPeople = 13;

Vec2 Flat(const Vec3& v) {
    return {v.x, v.z};
}

struct AnimalTraits {
    float walk;
    float run;
    float sight;
    float strideLength;
};

AnimalTraits TraitsOf(AnimalKind kind) {
    return kind == AnimalKind::Rabbit ? AnimalTraits{1.1F, 7.0F, 13.0F, 1.1F}
                                      : AnimalTraits{1.3F, 11.0F, 30.0F, 2.1F};
}

} // namespace

Creatures::Creatures(std::shared_ptr<const TerrainField> field, const Settlement& settlement)
    : field_(std::move(field)), doors_(settlement.doors) {
    for (int i = 0; i < kPeople; ++i) {
        const auto seed = static_cast<std::uint64_t>(i) + 101U;
        Person person;
        person.random = Random(seed);
        person.look = RandomLook(seed);
        person.door = static_cast<std::size_t>(i) % doors_.size();
        person.bedtime = person.random.Range(19.8F, 23.0F);
        person.restlessness = person.random.Unit();
        person.nextLine = static_cast<std::size_t>(i);
        const Vec3 start{person.random.Range(-70.0F, 45.0F), TerrainField::kTownHeight,
                         person.random.Range(-5.5F, 5.5F)};
        person.goal = Flat(start);
        person.timer = person.random.Range(0.0F, 6.0F);
        const Entity entity = world_.Create();
        const Motion motion{start, person.random.Range(-3.0F, 3.0F)};
        world_.Set(entity, Placement{motion, motion});
        world_.Set(entity, person);
    }
    Person marshal;
    marshal.marshal = true;
    marshal.random = Random(7);
    marshal.look = {.skin = {0.300F, 0.165F, 0.100F},
                    .hair = {0.170F, 0.160F, 0.155F},
                    .hat = {0.055F, 0.045F, 0.040F},
                    .shirt = {0.520F, 0.490F, 0.430F},
                    .vest = {0.060F, 0.050F, 0.065F},
                    .trousers = {0.080F, 0.075F, 0.080F},
                    .body = Body::Marshal,
                    .dye = Vec3{1.0F}};
    const Entity entity = world_.Create();
    const Motion motion{settlement.marshal, settlement.marshalYaw};
    world_.Set(entity, Placement{motion, motion});
    world_.Set(entity, marshal);
}

bool Creatures::Habitable(float x, float z) const {
    if ((x * x) + (z * z) < 165.0F * 165.0F) {
        return false; // The town belongs to people.
    }
    const float height = field_->Height(x, z);
    return height > 1.3F && height < 200.0F && field_->Normal(x, z, 2.0F).y > 0.80F;
}

void Creatures::SpawnCell(int x, int z, std::uint64_t key) {
    std::vector<Entity>& entities = cells_[key];
    Random random(key * 0x9E3779B97F4A7C15ULL + 5U);
    const Vec2 center{(static_cast<float>(x) + random.Range(0.25F, 0.75F)) * kCell,
                      (static_cast<float>(z) + random.Range(0.25F, 0.75F)) * kCell};
    const float aridity = field_->Aridity(center.x, center.y);
    const float roll = random.Unit();
    const bool herd = roll < 0.42F * (1.0F - aridity);
    const bool rabbits = !herd && roll < 0.75F;
    if (!herd && !rabbits) {
        return;
    }
    const int count =
        herd ? 3 + static_cast<int>(random.Next() % 4U) : 1 + static_cast<int>(random.Next() % 3U);
    for (int i = 0; i < count; ++i) {
        const float angle = random.Range(0.0F, kTau);
        const float reach = random.Range(2.0F, 13.0F);
        const Vec2 at = center + (Vec2{std::cos(angle), std::sin(angle)} * reach);
        if (!Habitable(at.x, at.y)) {
            continue;
        }
        Animal animal;
        animal.kind = rabbits ? AnimalKind::Rabbit : (i == 0 ? AnimalKind::Stag : AnimalKind::Doe);
        animal.cell = key;
        animal.home = center;
        animal.goal = at;
        animal.size = random.Range(0.88F, 1.10F);
        animal.timer = random.Range(0.0F, 5.0F);
        animal.random = Random(random.Next());
        const Motion motion{field_->Ground(at.x, at.y), random.Range(-3.0F, 3.0F)};
        const Entity entity = world_.Create();
        world_.Set(entity, Placement{motion, motion});
        world_.Set(entity, animal);
        entities.push_back(entity);
    }
}

void Creatures::SpawnAround(const Vec3& center) {
    const Vec2 middle = Flat(center);
    if (glm::distance(middle, lastSpawnCenter_) < 20.0F) {
        return;
    }
    lastSpawnCenter_ = middle;
    const auto cellCenter = [](int x, int z) {
        return Vec2{(static_cast<float>(x) + 0.5F) * kCell, (static_cast<float>(z) + 0.5F) * kCell};
    };
    std::erase_if(cells_, [&](const auto& item) {
        const auto x = static_cast<std::int32_t>(static_cast<std::uint32_t>(item.first >> 32U));
        const auto z = static_cast<std::int32_t>(static_cast<std::uint32_t>(item.first));
        if (glm::distance(cellCenter(x, z), middle) < kDespawnRadius) {
            return false;
        }
        for (const Entity entity : item.second) {
            world_.Destroy(entity);
        }
        return true;
    });
    const int reach = static_cast<int>(std::ceil(kSpawnRadius / kCell));
    const int cx = static_cast<int>(std::floor(middle.x / kCell));
    const int cz = static_cast<int>(std::floor(middle.y / kCell));
    for (int z = cz - reach; z <= cz + reach; ++z) {
        for (int x = cx - reach; x <= cx + reach; ++x) {
            const std::uint64_t key =
                (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32U) |
                static_cast<std::uint32_t>(z);
            if (glm::distance(cellCenter(x, z), middle) < kSpawnRadius && !cells_.contains(key)) {
                SpawnCell(x, z, key);
            }
        }
    }
}

void Creatures::StepAnimal(Animal& animal, Placement& placement, const Presence& player,
                           const PhysicsWorld& physics, float step) {
    placement.previous = placement.current;
    animal.previousPhase = animal.phase;
    Motion& self = placement.current;
    const AnimalTraits traits = TraitsOf(animal.kind);
    const Vec2 position = Flat(self.position);
    const Vec2 away = position - Flat(player.position);
    const float distance = glm::length(away);

    const float sight = traits.sight * (0.45F + (0.45F * player.noise));
    if (distance < sight && animal.alarm < 2.0F) {
        animal.alarm = animal.random.Range(4.0F, 7.0F);
        const float swerve = animal.random.Range(-0.5F, 0.5F);
        const float angle = std::atan2(away.y, away.x) + swerve;
        animal.goal = position + (Vec2{std::cos(angle), std::sin(angle)} * 80.0F);
    }
    animal.alarm = std::max(0.0F, animal.alarm - step);
    animal.timer -= step;
    const bool fleeing = animal.alarm > 0.0F;
    if (!fleeing && animal.timer <= 0.0F) {
        animal.timer = animal.random.Range(4.0F, 14.0F);
        const float angle = animal.random.Range(0.0F, kTau);
        const float reach = animal.random.Range(2.0F, 16.0F);
        const Vec2 goal = animal.home + (Vec2{std::cos(angle), std::sin(angle)} * reach);
        animal.goal = animal.random.Unit() < 0.55F && Habitable(goal.x, goal.y) ? goal : position;
    }

    const Vec2 toGoal = animal.goal - position;
    const float remaining = glm::length(toGoal);
    float wanted = 0.0F;
    if (remaining > 1.0F) {
        wanted = fleeing ? traits.run : (remaining > 40.0F ? traits.walk * 2.2F : traits.walk);
        self.yaw = TurnTowards(self.yaw, YawOf(toGoal), (fleeing ? 5.0F : 2.2F) * step);
    }
    animal.speed += (wanted - animal.speed) * std::min(1.0F, 3.0F * step);
    if (animal.speed > 0.05F) {
        const Vec2 heading{-std::sin(self.yaw), -std::cos(self.yaw)};
        const Vec2 next = position + (heading * animal.speed * step);
        const Vec2 ahead = position + (heading * std::max(1.5F, animal.speed * 0.4F));
        const bool blocked =
            !Habitable(ahead.x, ahead.y) ||
            (distance < 110.0F &&
             physics
                 .CastRay(self.position + Vec3{0.0F, 0.6F, 0.0F}, {heading.x, 0.15F, heading.y},
                          std::max(1.5F, animal.speed * 0.4F))
                 .has_value());
        if (blocked) {
            // Veer off, always to the same side for this animal, so it does not dither.
            const float side = animal.size > 1.0F ? 1.0F : -1.0F;
            const float angle = std::atan2(heading.y, heading.x) + (side * 1.2F);
            animal.goal = position + (Vec2{std::cos(angle), std::sin(angle)} * 30.0F);
            self.yaw += side * -4.0F * step;
            animal.speed *= 1.0F - std::min(1.0F, 4.0F * step);
        } else {
            self.position = field_->Ground(next.x, next.y);
        }
        const float stride = traits.strideLength * (1.0F + (animal.speed * 0.09F));
        animal.phase += animal.speed * step / stride * kTau;
    }
    const bool graze = animal.speed < 0.25F && !fleeing && distance > sight * 1.4F &&
                       std::fmod(animal.timer, 7.0F) > 1.8F;
    animal.grazing += ((graze ? 1.0F : 0.0F) - animal.grazing) * std::min(1.0F, 2.5F * step);
}

void Creatures::StepPerson(Person& person, Placement& placement, const Presence& player,
                           double hour, float step) {
    placement.previous = placement.current;
    person.previousPhase = person.phase;
    Motion& self = placement.current;
    const Vec2 position = Flat(self.position);
    const Vec2 toPlayer = Flat(player.position) - position;
    const float distance = glm::length(toPlayer);
    person.talk = std::max(0.0F, person.talk - step);
    if (person.marshal) {
        // Always on duty, and looks at whoever comes close.
        const float target = distance < 7.0F ? YawOf(toPlayer) : std::numbers::pi_v<float> + 0.25F;
        self.yaw = TurnTowards(self.yaw, target, 3.0F * step);
        return;
    }
    const auto now = static_cast<float>(hour);
    const bool night =
        player.foulWeather || now > person.bedtime || now < 6.0F + person.restlessness;
    const Vec3 door = doors_[person.door];
    if (person.indoors) {
        if (!night) {
            person.indoors = false;
            person.leaving = false;
            self.position = door;
            placement.previous = self;
            person.goal = {door.x, door.z > 0.0F ? 6.0F : -6.0F};
        }
        return;
    }
    const float kStreet = 5.8F;
    person.timer -= step;
    const Vec2 toGoal = person.goal - position;
    const float remaining = glm::length(toGoal);
    if (person.talk > 0.0F) {
        person.speed *= 1.0F - std::min(1.0F, 8.0F * step);
        self.yaw = TurnTowards(self.yaw, YawOf(toPlayer), 5.0F * step);
        return;
    }
    if (remaining < 0.4F) {
        if (person.leaving && std::abs(position.y) > 8.0F) {
            person.indoors = true;
            return;
        }
        if (night && std::abs(door.z) < 14.0F) {
            // First along the street to the door, then straight in, so nobody crosses a porch.
            const bool there = std::abs(position.x - door.x) < 0.8F;
            person.leaving = there;
            person.goal = there ? Flat(door) : Vec2{door.x, door.z > 0.0F ? kStreet : -kStreet};
        } else if (person.timer <= 0.0F) {
            person.timer = person.random.Range(3.0F, 16.0F) * (1.4F - person.restlessness);
            person.goal = {
                std::clamp(position.x + person.random.Range(-32.0F, 32.0F), -68.0F, 47.0F),
                person.random.Range(-kStreet, kStreet)};
            if (std::abs(position.y) > kStreet + 0.3F) {
                person.goal.x = position.x; // Straight out of the doorway first.
            }
        }
    }
    float wanted = remaining > 0.4F ? 1.15F + (0.45F * person.restlessness) : 0.0F;
    if (distance < 1.3F && glm::dot(toPlayer, toGoal) > 0.0F) {
        wanted = 0.0F; // Never walk through the player.
    }
    person.speed += (wanted - person.speed) * std::min(1.0F, 6.0F * step);
    if (person.speed > 0.03F && remaining > 0.05F) {
        const Vec2 heading = toGoal / remaining;
        self.yaw = TurnTowards(self.yaw, YawOf(heading), 6.0F * step);
        const Vec2 next = position + (heading * std::min(person.speed * step, remaining));
        const float rise = Smoothstep(10.0F, 10.5F, std::abs(next.y)) * 0.24F;
        self.position = {next.x, TerrainField::kTownHeight + rise, next.y};
        person.phase += person.speed * step / 1.5F * kTau;
    }
}

void Creatures::Step(const Presence& player, double hour, const PhysicsWorld& physics,
                     float stepSeconds) {
    SpawnAround(player.position);
    world_.Each<Animal, Placement>([&](Entity, Animal& animal, Placement& placement) {
        StepAnimal(animal, placement, player, physics, stepSeconds);
    });
    world_.Each<Person, Placement>([&](Entity, Person& person, Placement& placement) {
        StepPerson(person, placement, player, hour, stepSeconds);
    });
}

void Creatures::Draw(DrawList& list, std::vector<HumanDraw>& people, const Vec3& eye, float alpha,
                     float seconds) const {
    constexpr Vec3 kCoat{0.270F, 0.170F, 0.095F};
    world_.Each<Animal, Placement>([&](Entity entity, Animal& animal, Placement& placement) {
        const Motion motion = Blend(placement.previous, placement.current, alpha);
        const float distance = glm::distance(motion.position, eye);
        const bool rabbit = animal.kind == AnimalKind::Rabbit;
        if (distance > (rabbit ? 90.0F : kDrawDistance)) {
            return;
        }
        const Pose root{motion.position, YawRotation(motion.yaw)};
        const float phase = std::lerp(animal.previousPhase, animal.phase, alpha);
        if (rabbit) {
            const float hop =
                std::abs(std::sin(phase * 0.5F)) * std::min(animal.speed * 0.10F, 0.4F);
            list.Add(ModelPart::Rabbit, root * Pose{{0.0F, hop, 0.0F}}, Vec3{0.5F},
                     Vec3{animal.size});
            return;
        }
        const AnimalTraits traits = TraitsOf(animal.kind);
        const float stride =
            animal.speed <= traits.walk
                ? animal.speed / traits.walk
                : 1.0F + (2.0F * (animal.speed - traits.walk) / (traits.run - traits.walk));
        const float offset = static_cast<float>(static_cast<std::uint32_t>(entity.id) % 31U);
        DrawAnimal(list, root, animal.kind == AnimalKind::Stag ? Species::Stag : Species::Doe,
                   kCoat * animal.size,
                   {.phase = phase,
                    .stride = stride,
                    .grazing = animal.grazing,
                    .seconds = seconds + offset});
    });
    world_.Each<Person, Placement>([&](Entity entity, Person& person, Placement& placement) {
        const Motion motion = Blend(placement.previous, placement.current, alpha);
        if (person.indoors || glm::distance(motion.position, eye) > kDrawDistance) {
            return;
        }
        const float offset = static_cast<float>(static_cast<std::uint32_t>(entity.id) % 31U);
        people.push_back({{motion.position, YawRotation(motion.yaw)},
                          person.look,
                          {.phase = std::lerp(person.previousPhase, person.phase, alpha),
                           .stride = person.speed / 1.6F,
                           .talking = std::min(person.talk, 1.0F),
                           .seconds = seconds + offset}});
    });
}

std::optional<Entity> Creatures::PersonNear(const Vec3& position, float reach) const {
    std::optional<Entity> nearest;
    float best = reach;
    world_.Each<Person, Placement>([&](Entity entity, Person& person, Placement& placement) {
        const float distance = glm::distance(placement.current.position, position);
        if (!person.indoors && distance < best) {
            best = distance;
            nearest = entity;
        }
    });
    return nearest;
}

bool Creatures::IsMarshal(Entity entity) const {
    const Person* person = std::as_const(world_).Find<Person>(entity);
    return person != nullptr && person->marshal;
}

Vec3 Creatures::PositionOf(Entity entity) const {
    const Placement* placement = std::as_const(world_).Find<Placement>(entity);
    return placement == nullptr ? Vec3{0.0F} : placement->current.position;
}

void Creatures::Hold(Entity entity, const Vec3& listener, float seconds) {
    Person* person = world_.Find<Person>(entity);
    Placement* placement = world_.Find<Placement>(entity);
    if (person == nullptr || placement == nullptr) {
        return;
    }
    person->talk = seconds;
    const Vec2 direction = Flat(listener) - Flat(placement->current.position);
    placement->current.yaw = TurnTowards(placement->current.yaw, YawOf(direction), 0.3F);
}

std::string_view Creatures::Greet(Entity entity, const Vec3& listener, double hour,
                                  std::string_view remark) {
    static constexpr std::array<std::string_view, 12> kLines{
        "Mail wagon never made it in. Third week running with no letters.",
        "Mind the river if the bed drops away. The ford by the road is the safe way over.",
        "That horse of yours has more sense than most folk here. Whistle and it comes.",
        "Deer have been thick in the west woods. Skittish, though. Go slow.",
        "East of the river it's all red rock and dust. Carry water.",
        "Marshal Crane is outside the office, same as every day. Looking for a willing rider.",
        "My sister writes every month. I'd give a lot to see that letter.",
        "Windmill's been turning like mad. Weather's on its way, you watch.",
        "Nothing to buy, nothing to sell. Not till the wagon comes.",
        "You rode in from the west? Long way. Get some rest by the fire.",
        "Saw smoke out past the mesas last night. Someone's camped at the end of the road.",
        "Quiet town. I like it quiet."};
    Hold(entity, listener, 4.5F);
    Person* person = world_.Find<Person>(entity);
    if (person == nullptr) {
        return {};
    }
    const std::size_t turn = person->nextLine++;
    if (!remark.empty() && turn % 3U == 0U) {
        return remark;
    }
    if (hour > 19.5 && turn % 3U == 1U) {
        return "Getting late. Lamps are lit, and I ought to be indoors.";
    }
    return kLines[(turn * 5U) % kLines.size()];
}

void Creatures::CollectObstacles(const Vec3& near, std::vector<Obstacle>& out) const {
    world_.Each<Person, Placement>([&](Entity, Person& person, Placement& placement) {
        if (!person.indoors && glm::distance(placement.current.position, near) < 6.0F) {
            out.push_back({placement.current.position, 0.35F});
        }
    });
}

Creatures::Counts Creatures::Count() const {
    Counts counts;
    world_.Each<Animal>([&](Entity, Animal& animal) {
        ++counts.animals;
        counts.fleeing += animal.alarm > 0.0F ? 1U : 0U;
    });
    world_.Each<Person>([&](Entity, Person& person) { counts.people += person.indoors ? 0U : 1U; });
    return counts;
}

} // namespace frontier
