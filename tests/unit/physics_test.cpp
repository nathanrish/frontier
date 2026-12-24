#include "frontier/ecs/entity_world.h"
#include "frontier/physics/physics_world.h"

#include <gtest/gtest.h>

#include <array>
#include <thread>
#include <vector>

namespace frontier {
namespace {

constexpr float kStep = 1.0F / 60.0F;

class PhysicsTest : public testing::Test {
protected:
    void SetUp() override {
        auto created = PhysicsWorld::Create();
        ASSERT_TRUE(created.has_value());
        world = std::move(*created);
    }

    /// 64 m of ground from the origin, one sample per metre, with height x * slope.
    void AddGround(float slope, std::span<const PlacedShape> shapes = {}) {
        std::vector<float> heights;
        for (int z = 0; z < 65; ++z) {
            for (int x = 0; x < 65; ++x) {
                heights.push_back(static_cast<float>(x) * slope);
            }
        }
        const auto geometry = PhysicsWorld::BuildGeometry(
            HeightFieldDesc{.origin = {}, .spacing = 1.0F, .side = 65, .heights = heights}, shapes);
        ASSERT_TRUE(geometry.has_value());
        const auto body = world->AddStatic(*geometry);
        ASSERT_TRUE(body.has_value());
        ground = *body;
    }

    CharacterState Walk(CharacterHandle character, const Vec3& velocity, int steps) {
        CharacterState state;
        for (int i = 0; i < steps; ++i) {
            state = world->Move(character, {.velocity = velocity}, kStep);
        }
        return state;
    }

    std::unique_ptr<PhysicsWorld> world;
    BodyHandle ground;
};

TEST_F(PhysicsTest, HeightFieldMatchesItsSamplesToTheEdge) {
    AddGround(0.25F);
    for (const float x : {0.5F, 10.25F, 32.0F, 63.9F}) {
        const auto hit = world->CastRay({x, 50.0F, x}, {0.0F, -1.0F, 0.0F}, 100.0F);
        ASSERT_TRUE(hit.has_value()) << x;
        EXPECT_NEAR(hit->position.y, x * 0.25F, 0.01F);
        EXPECT_EQ(hit->body, ground);
        EXPECT_LT(hit->normal.x, 0.0F);
    }
    EXPECT_FALSE(world->CastRay({80.0F, 50.0F, 5.0F}, {0.0F, -1.0F, 0.0F}, 100.0F).has_value());
}

TEST_F(PhysicsTest, ARayCanIgnoreLooseBodies) {
    AddGround(0.0F);
    const auto crate =
        world->AddDynamic({.shape = BoxShape{Vec3{0.4F}}, .position = {20.0F, 4.0F, 20.0F}});
    ASSERT_TRUE(crate.has_value());
    const Vec3 above{20.0F, 10.0F, 20.0F};
    const Vec3 down{0.0F, -1.0F, 0.0F};
    const auto any = world->CastRay(above, down, 50.0F);
    ASSERT_TRUE(any.has_value());
    EXPECT_EQ(any->body, *crate);
    const auto fixed = world->CastRay(above, down, 50.0F, PhysicsWorld::RayTargets::Fixed);
    ASSERT_TRUE(fixed.has_value());
    EXPECT_EQ(fixed->body, ground);
}

TEST_F(PhysicsTest, DynamicBodyFallsAndRests) {
    AddGround(0.0F);
    const auto crate =
        world->AddDynamic({.shape = BoxShape{Vec3{0.4F}}, .position = {20.0F, 4.0F, 20.0F}});
    ASSERT_TRUE(crate.has_value());
    for (int i = 0; i < 180; ++i) {
        world->Step(kStep);
    }
    const auto resting = world->Transform(*crate);
    ASSERT_TRUE(resting.has_value());
    EXPECT_NEAR(resting->position.y, 0.4F, 0.03F);
    EXPECT_EQ(world->Stats().bodies, 2U);
    world->Remove(*crate);
    EXPECT_FALSE(world->Transform(*crate).has_value());
    EXPECT_EQ(world->Stats().bodies, 1U);
}

TEST_F(PhysicsTest, BlastThrowsLooseBodiesButNotFixedOnes) {
    AddGround(0.0F);
    const auto add = [&](float x, bool fixed) {
        const auto body = world->AddDynamic({.shape = BoxShape{Vec3{0.4F}},
                                             .position = {x, 0.4F, 20.0F},
                                             .mass = 20.0F,
                                             .fixed = fixed});
        return body ? *body : BodyHandle{};
    };
    const BodyHandle near = add(22.0F, false);
    const BodyHandle far = add(40.0F, false);
    const BodyHandle fixed = add(18.0F, true);
    for (int i = 0; i < 120; ++i) {
        world->Step(kStep); // Long enough to fall asleep.
    }
    world->Blast({20.0F, 0.2F, 20.0F}, 9.0F, 16.0F);
    EXPECT_GT(world->Velocity(near).x, 3.0F);
    EXPECT_GT(world->Velocity(near).y, 3.0F);
    EXPECT_LT(glm::length(world->Velocity(far)), 0.01F);
    for (int i = 0; i < 60; ++i) {
        world->Step(kStep);
    }
    EXPECT_FLOAT_EQ(world->Transform(fixed)->position.x, 18.0F);
}

TEST_F(PhysicsTest, RagdollStaysInOnePieceWhenThrown) {
    AddGround(0.0F);
    constexpr float kLink = 0.4F;
    std::vector<RagdollPart> parts;
    for (int i = 0; i < 4; ++i) {
        parts.push_back({.parent = i - 1,
                         .shape = CapsuleShape{0.08F, 0.10F},
                         .joint = {20.0F, 4.0F - (static_cast<float>(i) * kLink), 20.0F},
                         .center = {0.0F, -kLink * 0.5F, 0.0F},
                         .velocity = {4.0F, 0.0F, 0.0F}});
    }
    const auto ragdoll = world->AddRagdoll(parts);
    ASSERT_TRUE(ragdoll.has_value());
    world->Blast({19.0F, 2.0F, 20.0F}, 9.0F, 20.0F);
    for (int i = 0; i < 300; ++i) {
        world->Step(kStep);
        const auto limbs = world->Limbs(*ragdoll);
        ASSERT_EQ(limbs.size(), 4U);
        for (std::size_t j = 1; j < limbs.size(); ++j) {
            ASSERT_NEAR(glm::distance(limbs[j].position, limbs[j - 1].position), kLink, 0.12F);
        }
    }
    EXPECT_GT(world->Limbs(*ragdoll)[0].position.x, 21.0F);
    EXPECT_LT(world->Limbs(*ragdoll)[0].position.y, 1.0F);
    EXPECT_FALSE(world->PartOf(*ragdoll, 9));
    world->Remove(*ragdoll);
    EXPECT_TRUE(world->Limbs(*ragdoll).empty());
    EXPECT_EQ(world->Stats().bodies, 1U);
    parts[1].parent = 3;
    EXPECT_FALSE(world->AddRagdoll(parts).has_value());
}

TEST_F(PhysicsTest, CharacterWalksJumpsAndIsStoppedByWalls) {
    const std::array walls{PlacedShape{BoxShape{{0.5F, 2.0F, 5.0F}}, {30.0F, 2.0F, 20.0F}}};
    AddGround(0.0F, walls);
    const auto character = world->AddCharacter({}, {20.0F, 0.5F, 20.0F});
    ASSERT_TRUE(character.has_value());
    CharacterState state = Walk(*character, {}, 60);
    EXPECT_TRUE(state.grounded);
    EXPECT_NEAR(state.position.y, 0.0F, 0.05F);

    state = Walk(*character, {3.0F, 0.0F, 0.0F}, 60);
    EXPECT_NEAR(state.position.x, 23.0F, 0.1F);

    state = world->Move(*character, {.velocity = {0.0F, 6.0F, 0.0F}, .jump = true}, kStep);
    float highest = 0.0F;
    for (int i = 0; i < 90; ++i) {
        state = world->Move(*character, {}, kStep);
        highest = std::max(highest, state.position.y);
    }
    EXPECT_GT(highest, 0.8F);
    EXPECT_LT(highest, 1.2F);
    EXPECT_TRUE(state.grounded);

    state = Walk(*character, {5.0F, 0.0F, 0.0F}, 240);
    EXPECT_NEAR(state.position.x, 29.5F - 0.32F, 0.08F);
}

TEST_F(PhysicsTest, CharacterClimbsGentleSlopesOnly) {
    AddGround(0.5F);
    auto character = world->AddCharacter({}, {10.0F, 5.1F, 20.0F});
    ASSERT_TRUE(character.has_value());
    EXPECT_GT(Walk(*character, {3.0F, 0.0F, 0.0F}, 120).position.x, 14.0F);
    world->Remove(ground);
    AddGround(3.0F);
    world->Teleport(*character, {10.0F, 30.1F, 20.0F});
    EXPECT_LT(Walk(*character, {3.0F, 0.0F, 0.0F}, 120).position.x, 11.0F);
}

TEST_F(PhysicsTest, CharacterPushesLightThings) {
    AddGround(0.0F);
    const auto crate = world->AddDynamic(
        {.shape = BoxShape{Vec3{0.4F}}, .position = {22.0F, 0.4F, 20.0F}, .mass = 12.0F});
    const auto character = world->AddCharacter({}, {20.0F, 0.0F, 20.0F});
    ASSERT_TRUE(crate.has_value() && character.has_value());
    for (int i = 0; i < 120; ++i) {
        world->Move(*character, {.velocity = {3.0F, 0.0F, 0.0F}}, kStep);
        world->Step(kStep);
    }
    EXPECT_GT(world->Transform(*crate)->position.x, 22.5F);
}

TEST_F(PhysicsTest, RejectsBadInputAndIgnoresDeadHandles) {
    EXPECT_FALSE(PhysicsWorld::BuildGeometry(std::nullopt, {}).has_value());
    EXPECT_FALSE(PhysicsWorld::BuildGeometry(HeightFieldDesc{.side = 9}, {}).has_value());
    EXPECT_FALSE(world->AddStatic({}).has_value());
    EXPECT_FALSE(world->AddCharacter({.radius = 1.0F, .height = 1.0F}, {}).has_value());
    world->Remove(BodyHandle{});
    world->AddImpulse(BodyHandle{3, 9}, {});
    EXPECT_FALSE(world->Move(CharacterHandle{}, {}, kStep).grounded);
}

TEST_F(PhysicsTest, GeometryBuildsOnOtherThreads) {
    std::vector<StaticGeometry> built(4);
    {
        std::vector<std::jthread> threads;
        for (StaticGeometry& target : built) {
            threads.emplace_back([&target] {
                const std::vector<float> heights(65UZ * 65UZ, 1.0F);
                const std::array posts{PlacedShape{CylinderShape{0.3F, 2.0F}, {5.0F, 2.0F, 5.0F}}};
                target = *PhysicsWorld::BuildGeometry(
                    HeightFieldDesc{.spacing = 2.0F, .side = 65, .heights = heights}, posts);
            });
        }
    }
    for (const StaticGeometry& geometry : built) {
        EXPECT_TRUE(world->AddStatic(geometry).has_value());
    }
}

TEST(EntityWorld, CreatesFindsVisitsAndDestroys) {
    struct Position {
        int x;
    };
    struct Tag {
        int value;
    };
    EntityWorld world;
    const Entity a = world.Create();
    const Entity b = world.Create();
    world.Set(a, Position{1});
    world.Set(b, Position{2});
    world.Set(b, Tag{7});
    int sum = 0;
    world.Each<Position>([&](Entity, Position& p) { sum += p.x; });
    EXPECT_EQ(sum, 3);
    world.Each<Position, Tag>([&](Entity entity, Position& p, Tag& tag) {
        EXPECT_EQ(entity, b);
        p.x = tag.value;
    });
    EXPECT_EQ(world.Find<Position>(b)->x, 7);
    EXPECT_EQ(world.Find<Tag>(a), nullptr);
    world.Destroy(b);
    EXPECT_FALSE(world.Alive(b));
    EXPECT_EQ(world.Find<Position>(b), nullptr);
    EXPECT_FALSE(world.Alive(Entity{}));
    EXPECT_EQ(world.Count(), 1U);
}

} // namespace
} // namespace frontier
