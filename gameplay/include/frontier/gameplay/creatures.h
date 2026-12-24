#pragma once

#include "frontier/ecs/entity_world.h"
#include "frontier/gameplay/figure.h"
#include "frontier/gameplay/player.h"
#include "frontier/gameplay/rigs.h"
#include "frontier/gameplay/settlement.h"

#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace frontier {

/// Where the player is and how alarming they are.
struct Presence {
    Vec3 position{0.0F};
    float noise{0.0F};       ///< 0 standing still, 1 on foot, 2 galloping.
    bool foulWeather{false}; ///< Bad enough for people to go indoors.
};

enum class AnimalKind : std::uint8_t { Stag, Doe, Rabbit };

/// Component: a wild animal that grazes, wanders and runs away.
struct Animal {
    AnimalKind kind{AnimalKind::Doe};
    std::uint64_t cell{0};
    Vec2 home{0.0F};
    Vec2 goal{0.0F};
    float speed{0.0F};
    float phase{0.0F};
    float previousPhase{0.0F};
    float grazing{0.0F};
    float timer{0.0F}; ///< Until the next decision.
    float alarm{0.0F}; ///< Seconds of fleeing left.
    float size{1.0F};
    Random random{0};
};

/// Component: one of the people in town.
struct Person {
    HumanLook look;
    Vec2 goal{0.0F};
    std::size_t door{0};
    float speed{0.0F};
    float phase{0.0F};
    float previousPhase{0.0F};
    float timer{0.0F};
    float talk{0.0F}; ///< Seconds of conversation left.
    float bedtime{21.0F};
    float restlessness{0.5F};
    std::size_t nextLine{0};
    bool marshal{false};
    bool indoors{false};
    bool leaving{false}; ///< On the way to the door to go inside.
    Random random{0};
};

/// Component: placement at the last two steps.
struct Placement {
    Motion current;
    Motion previous;
};

/// Everything alive except the player and the horse. Advances at the fixed step.
class Creatures {
public:
    Creatures(std::shared_ptr<const TerrainField> field, const Settlement& settlement);

    void Step(const Presence& player, double hour, const PhysicsWorld& physics, float stepSeconds);
    /// Adds animals to the list, and the people outdoors to `people`.
    void Draw(DrawList& list, std::vector<HumanDraw>& people, const Vec3& eye, float alpha,
              float seconds) const;

    /// The nearest person within reach of a position, if any.
    [[nodiscard]] std::optional<Entity> PersonNear(const Vec3& position, float reach) const;
    [[nodiscard]] bool IsMarshal(Entity entity) const;
    [[nodiscard]] Vec3 PositionOf(Entity entity) const;
    /// Turns the person to the listener and returns something to say. Now and then that is the
    /// remark, when there is one.
    std::string_view Greet(Entity entity, const Vec3& listener, double hour,
                           std::string_view remark);
    void Hold(Entity entity, const Vec3& listener, float seconds);
    /// Visible people near a position, as obstacles.
    void CollectObstacles(const Vec3& near, std::vector<Obstacle>& out) const;

    struct Counts {
        std::size_t animals{0};
        std::size_t people{0}; ///< Out of doors.
        std::size_t fleeing{0};
    };
    [[nodiscard]] Counts Count() const;

private:
    void SpawnAround(const Vec3& center);
    void SpawnCell(int x, int z, std::uint64_t key);
    void StepAnimal(Animal& animal, Placement& placement, const Presence& player,
                    const PhysicsWorld& physics, float step);
    void StepPerson(Person& person, Placement& placement, const Presence& player, double hour,
                    float step);
    [[nodiscard]] bool Habitable(float x, float z) const;

    std::shared_ptr<const TerrainField> field_;
    std::vector<Vec3> doors_;
    mutable EntityWorld world_; ///< Mutable only because views over it are not const.
    std::unordered_map<std::uint64_t, std::vector<Entity>> cells_;
    Vec2 lastSpawnCenter_{1.0e9F};
};

} // namespace frontier
