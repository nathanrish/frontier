#include "frontier/gameplay/gunplay.h"
#include "frontier/gameplay/tumble.h"
#include "frontier/gameplay/wreckage.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <vector>

namespace frontier {
namespace {

constexpr float kStep = 1.0F / 60.0F;

/// Flat ground from the origin to 64 m, with its surface at height 0.
class ActionTest : public testing::Test {
protected:
    void SetUp() override {
        auto created = PhysicsWorld::Create();
        ASSERT_TRUE(created.has_value());
        physics = std::move(*created);
        const std::vector<float> heights(std::size_t{65} * 65, 0.0F);
        const auto ground = PhysicsWorld::BuildGeometry(
            HeightFieldDesc{.origin = {}, .spacing = 1.0F, .side = 65, .heights = heights}, {});
        ASSERT_TRUE(ground.has_value());
        ASSERT_TRUE(physics->AddStatic(*ground).has_value());
    }
    void Run(float seconds) {
        for (int i = 0; i < static_cast<int>(seconds / kStep); ++i) {
            wreckage.Step(*physics, [](const Vec3&) { return true; }, effects, kStep);
            effects.Step(kStep);
            physics->Step(kStep);
        }
    }
    void Place(ThingKind kind, const Vec3& at) {
        wreckage.Add({.kind = kind, .current = {at}, .previous = {at}});
    }
    std::ptrdiff_t Count(ThingKind kind) const {
        return std::ranges::count(wreckage.Things(), kind, &Thing::kind);
    }

    std::unique_ptr<PhysicsWorld> physics;
    Wreckage wreckage;
    Effects effects;
};

TEST_F(ActionTest, PowderSetsOffItsNeighboursAndBreaksCrates) {
    Place(ThingKind::Powder, {30.0F, 0.45F, 30.0F});
    Place(ThingKind::Powder, {33.0F, 0.45F, 30.0F});
    Place(ThingKind::Crate, {31.0F, 0.40F, 31.5F});
    Place(ThingKind::Crate, {55.0F, 0.40F, 55.0F});
    Run(0.5F);
    EXPECT_EQ(wreckage.Blasts(), 0U);
    const auto hit = physics->CastRay({20.0F, 0.5F, 30.0F}, {1.0F, 0.0F, 0.0F}, 30.0F);
    ASSERT_TRUE(hit.has_value());
    ASSERT_TRUE(wreckage.Shoot(*physics, hit->body, hit->position, {1.0F, 0.0F, 0.0F}, effects));
    Run(1.0F);
    EXPECT_EQ(wreckage.Blasts(), 2U);
    EXPECT_EQ(Count(ThingKind::Powder), 0);
    EXPECT_EQ(Count(ThingKind::Crate), 1);
    EXPECT_GT(Count(ThingKind::Splinter), 5);
    Run(20.0F);
    EXPECT_EQ(Count(ThingKind::Splinter), 0); // Cleaned up.
    EXPECT_EQ(physics->Stats().bodies, 2U);
    EXPECT_EQ(effects.Count(), 0U);
}

TEST_F(ActionTest, StructuresStandUntilBlownUp) {
    for (const float x : {28.0F, 32.0F}) {
        const BodyTransform at{{x, 2.0F, 30.0F}};
        wreckage.Add({.kind = ThingKind::Beam,
                      .current = at,
                      .previous = at,
                      .size = {0.2F, 4.0F, 0.2F},
                      .structure = 7});
    }
    Run(1.0F);
    EXPECT_TRUE(wreckage.Stands(7));
    EXPECT_FLOAT_EQ(wreckage.Things()[0].current.position.y, 2.0F);
    wreckage.Throw({30.0F, 1.0F, 27.0F}, {0.0F, 2.0F, 2.0F});
    Run(2.0F);
    const Vec3 stick = wreckage.Things().back().current.position;
    EXPECT_LT(glm::distance(stick, {30.0F, 0.0F, 30.0F}), 5.0F) << stick.x << " " << stick.z;
    Run(4.0F);
    EXPECT_FALSE(wreckage.Stands(7));
    EXPECT_EQ(wreckage.Blasts(), 1U);
    for (const Thing& thing : wreckage.Things()) {
        EXPECT_LT(thing.current.position.y, 1.0F);
    }
}

TEST_F(ActionTest, PeopleAndHorsesFallWhole) {
    const Pose root{{30.0F, 0.0F, 30.0F}, YawRotation(0.7F)};
    const HumanLimbs person = PoseHuman(root, {}, {.phase = 1.0F, .stride = 2.0F});
    const auto rider = HumanTumble::Start(*physics, person,
                                          HumanParts(person, 1.0F, {9.0F, 5.0F, 0.0F}));
    const HorseLimbs standing = PoseHorse({{36.0F, 0.0F, 36.0F}}, {.phase = 2.0F, .stride = 3.0F});
    const auto horse = HorseTumble::Start(*physics, standing, HorseParts(standing, {8.0F, 1.0F, 0.0F}));
    ASSERT_TRUE(rider.has_value());
    ASSERT_TRUE(horse.has_value());
    HumanTumble fallen = *rider;
    HorseTumble down = *horse;
    physics->Blast({29.0F, 0.0F, 30.0F}, 9.0F, 17.0F);
    for (int i = 0; i < 360; ++i) {
        physics->Step(kStep);
        fallen.Step(*physics);
        down.Step(*physics);
        const HumanLimbs limbs = fallen.At(1.0F);
        // Knees and elbows stay where the bones end.
        ASSERT_NEAR(glm::distance(limbs[5].position, limbs[6].position), 0.43F, 0.12F) << i;
        ASSERT_NEAR(glm::distance(limbs[3].position, limbs[4].position), 0.29F, 0.12F) << i;
        ASSERT_LT(glm::length(limbs[0].position - Vec3{30.0F, 0.0F, 30.0F}), 40.0F);
    }
    EXPECT_LT(fallen.Position().y, 0.45F);
    EXPECT_GT(fallen.Position().y, 0.0F);
    EXPECT_LT(fallen.Speed(*physics), 0.5F);
    EXPECT_LT(down.Position().y, 0.8F);
    EXPECT_GT(down.Position().y, 0.1F);
    fallen.Remove(*physics);
    down.Remove(*physics);
    EXPECT_EQ(physics->Stats().bodies, 1U);
}

TEST(Gunplay, BulletsFindTheLimbTheyCross) {
    const HumanLimbs limbs = PoseHuman({}, {}, {}); // Faces -Z, so its right is +X.
    const auto shoot = [&](float x, float y) {
        return HitHuman(limbs, {{x, y, -10.0F}, {0.0F, 0.0F, 1.0F}}, 0.0F);
    };
    const auto head = shoot(0.0F, 1.68F);
    ASSERT_TRUE(head.has_value());
    EXPECT_EQ(static_cast<HumanLimb>(head->limb), HumanLimb::Head);
    EXPECT_NEAR(head->distance, 9.87F, 0.1F);
    EXPECT_EQ(static_cast<HumanLimb>(shoot(0.0F, 1.25F)->limb), HumanLimb::Chest);
    EXPECT_EQ(static_cast<HumanLimb>(shoot(0.10F, 0.2F)->limb), HumanLimb::RightShin);
    EXPECT_FALSE(shoot(1.0F, 1.2F).has_value());
    EXPECT_FALSE(HitHuman(limbs, {{0.0F, 1.2F, -10.0F}, {0.0F, 0.0F, -1.0F}}, 0.0F).has_value());
    // Someone crouching is lower.
    const HumanLimbs low = PoseHuman({}, {}, {.crouch = 1.0F});
    EXPECT_LT(low[2].position.y, limbs[2].position.y - 0.3F);
}

TEST(Gunplay, RevolverHoldsSixAndHealthReturns) {
    Revolver revolver;
    int shots = 0;
    for (int i = 0; i < 60 * 3; ++i) {
        shots += revolver.Fire() ? 1 : 0;
        revolver.Step(kStep);
    }
    EXPECT_EQ(shots, 6);
    EXPECT_TRUE(revolver.Reloading());
    for (int i = 0; i < 60; ++i) {
        revolver.Step(kStep);
    }
    EXPECT_EQ(revolver.Loaded(), 6);

    Vitality vitality;
    vitality.Hurt(60.0F);
    vitality.Step(3.0F);
    EXPECT_FLOAT_EQ(vitality.Health(), 40.0F);
    for (int i = 0; i < 60 * 10; ++i) {
        vitality.Step(kStep);
    }
    EXPECT_FLOAT_EQ(vitality.Health(), 100.0F);
    vitality.Hurt(500.0F);
    vitality.Step(60.0F);
    EXPECT_FALSE(vitality.Alive());
}

} // namespace
} // namespace frontier
