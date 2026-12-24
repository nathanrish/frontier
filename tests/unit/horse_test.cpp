#include "frontier/gameplay/horse.h"
#include "frontier/gameplay/terrain_field.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

namespace frontier {
namespace {

constexpr float kTau = 6.2831853F;
constexpr std::size_t kFirstLeg = 8;

/// The horse that ships with the game.
std::vector<std::byte> ShippedFile() {
    std::ifstream file(FRONTIER_ASSETS "/models/horse.bin", std::ios::binary);
    const std::vector<char> text{std::istreambuf_iterator<char>(file), {}};
    std::vector<std::byte> bytes(text.size());
    std::ranges::transform(text, bytes.begin(), [](char c) { return static_cast<std::byte>(c); });
    return bytes;
}

const HorseBody& Shipped() {
    static const Result<HorseBody> horse = HorseBody::Parse(ShippedFile());
    EXPECT_TRUE(horse.has_value());
    return horse.value();
}

Vec3 Move(const JointMatrix& matrix, const Vec3& point) {
    const Vec4 p(point, 1.0F);
    return {glm::dot(matrix[0], p), glm::dot(matrix[1], p), glm::dot(matrix[2], p)};
}

std::vector<JointMatrix> Joints(const AnimalMotion& motion) {
    std::vector<JointMatrix> joints;
    Shipped().Animate(motion, joints);
    return joints;
}

/// The front of a hoof on the ground.
Vec3 Tip(const std::vector<JointMatrix>& joints, std::size_t leg) {
    const std::size_t hoof = kFirstLeg + (leg * 5) + 4;
    Vec3 at = Shipped().Bones().RestPosition(static_cast<int>(hoof));
    at.y = 0.0F;
    at.z -= 0.059F;
    return Move(joints[hoof], at);
}

std::vector<Vec3> Bent(const std::vector<JointMatrix>& joints, std::size_t level) {
    const SkinnedModel& model = Shipped().ModelOf(level);
    std::vector<Vec3> places;
    for (std::size_t i = 0; i < model.skin.size(); ++i) {
        const SkinVertex& skin = model.skin[i];
        Vec3 place{0.0F};
        for (std::size_t j = 0; j < 4; ++j) {
            place += Move(joints[skin.joints[j]], model.mesh.vertices[i].position) *
                     (static_cast<float>(skin.weights[j]) / 255.0F);
        }
        places.push_back(place);
    }
    return places;
}

TEST(HorseBody, StandsOnItsFourHooves) {
    const auto places = Bent(Joints({}), 0);
    const auto [low, high] = std::ranges::minmax(places, {}, &Vec3::y);
    EXPECT_NEAR(low.y, 0.0F, 0.02F);
    EXPECT_NEAR(high.y, 2.25F, 0.1F);
    const auto joints = Joints({});
    for (std::size_t leg = 0; leg < 4; ++leg) {
        EXPECT_NEAR(Tip(joints, leg).y, 0.0F, 0.01F);
    }
    EXPECT_LT(Shipped().ModelOf(1).mesh.indices.size() * 3,
              Shipped().ModelOf(0).mesh.indices.size());
}

TEST(HorseBody, PlantedHoovesMoveWithTheGround) {
    for (const float speed : {1.4F, 1.8F, 3.5F, 6.0F, 9.0F, 13.5F}) {
        constexpr int kSteps = 60;
        const float length = HorseBody::StrideLength(speed);
        float worstSlip = 0.0F;
        float worstHeight = 0.0F;
        std::array<int, 4> carried{};
        for (int i = 0; i < kSteps; ++i) {
            const AnimalMotion now{.phase = kTau * static_cast<float>(i) / kSteps, .speed = speed};
            AnimalMotion next = now;
            next.phase += kTau / kSteps;
            const auto a = Joints(now);
            const auto b = Joints(next);
            for (std::size_t leg = 0; leg < 4; ++leg) {
                const auto which = static_cast<HorseBody::Leg>(leg);
                const Vec3 tip = Tip(a, leg);
                EXPECT_GT(tip.y, -0.02F) << speed;
                if (HorseBody::Planted(which, now) && HorseBody::Planted(which, next)) {
                    ++carried[leg];
                    worstHeight = std::max(worstHeight, std::abs(tip.y));
                    worstSlip =
                        std::max(worstSlip, std::abs(Tip(b, leg).z - tip.z - (length / kSteps)));
                }
            }
        }
        EXPECT_LT(worstSlip, 0.02F) << speed;
        EXPECT_LT(worstHeight, 0.04F) << speed;
        for (const int steps : carried) {
            EXPECT_GT(steps, 5) << speed;
        }
    }
}

TEST(HorseBody, PlantsItsHoovesOnSlopes) {
    for (const float degrees : {-30.0F, -15.0F, 15.0F, 30.0F}) {
        // Uphill ahead, and a little higher on the right.
        const float rise = std::tan(glm::radians(degrees));
        const auto ground = [&](const Vec3& at) { return (-at.z * rise) + (0.15F * at.x); };
        for (const float speed : {0.0F, 1.6F, 5.0F, 12.0F}) {
            float worst = 0.0F;
            for (int i = 0; i < 40; ++i) {
                AnimalMotion motion{.phase = kTau * static_cast<float>(i) / 40.0F, .speed = speed};
                motion.footing = Shipped().FootingOn(motion, ground);
                const auto joints = Joints(motion);
                for (std::size_t leg = 0; leg < 4; ++leg) {
                    if (HorseBody::Planted(static_cast<HorseBody::Leg>(leg), motion)) {
                        const Vec3 tip = Tip(joints, leg);
                        worst = std::max(worst, std::abs(tip.y - ground(tip)));
                    }
                }
            }
            EXPECT_LT(worst, 0.05F) << degrees << " degrees at " << speed;
        }
    }
}

TEST(HorseBody, PlantsItsHoovesOnTheRealGround) {
    const TerrainField field;
    int hills = 0;
    for (int i = 0; i < 4000; ++i) {
        const auto n = static_cast<float>(i);
        const float x = 1200.0F * std::sin(n * 1.7F);
        const float z = 1200.0F * std::sin(n * 2.9F);
        const float steep = glm::degrees(std::acos(field.Normal(x, z).y));
        if (field.Height(x, z) < 1.0F || steep < 8.0F || steep > 28.0F) {
            continue;
        }
        ++hills;
        const Vec3 root = field.Ground(x, z);
        const Quat turn = YawRotation(n);
        const auto ground = [&](const Vec3& at) {
            const Vec3 place = root + (turn * at);
            return field.Height(place.x, place.z) - root.y;
        };
        AnimalMotion motion{.phase = n, .speed = std::fmod(n, 13.0F)};
        motion.footing = Shipped().FootingOn(motion, ground);
        const auto joints = Joints(motion);
        for (std::size_t leg = 0; leg < 4; ++leg) {
            const Vec3 tip = Tip(joints, leg);
            if (HorseBody::Planted(static_cast<HorseBody::Leg>(leg), motion)) {
                EXPECT_NEAR(tip.y, ground(tip), 0.06F) << x << ", " << z << ", " << steep;
            }
        }
    }
    EXPECT_GT(hills, 100);
}

TEST(HorseBody, MovesWithoutJumps) {
    // Through every gait while speeding up, no corner may leap between two frames.
    AnimalMotion motion;
    auto last = Bent(Joints(motion), 1);
    constexpr float kFrame = 1.0F / 60.0F;
    for (int i = 0; i < 300; ++i) {
        motion.speed = std::min(motion.speed + (5.0F * kFrame), 13.5F);
        motion.phase += motion.speed * kFrame / HorseBody::StrideLength(motion.speed) * kTau;
        motion.seconds += kFrame;
        const auto places = Bent(Joints(motion), 1);
        float most = 0.0F;
        for (std::size_t j = 0; j < places.size(); ++j) {
            most = std::max(most, glm::distance(places[j], last[j]));
        }
        // A hoof swings forward at about three times the speed of the horse.
        EXPECT_LT(most, 0.09F + (motion.speed * kFrame * 3.0F)) << motion.speed;
        last = places;
    }
}

TEST(HorseBody, GrazesAtTheGround) {
    const auto places = Bent(Joints({.grazing = 1.0F}), 0);
    // The muzzle is ahead of the front hooves.
    float muzzle = 10.0F;
    for (const Vec3& place : places) {
        if (place.z < -0.75F) {
            muzzle = std::min(muzzle, place.y);
        }
    }
    EXPECT_LT(muzzle, 0.22F);
    EXPECT_GT(muzzle, -0.03F);
}

TEST(HorseBody, KeepsTheRiderOnTheSaddle) {
    for (const float speed : {0.0F, 1.6F, 5.0F, 12.0F}) {
        for (int i = 0; i < 8; ++i) {
            const AnimalMotion motion{.phase = static_cast<float>(i) * 0.785F, .speed = speed};
            const Vec3 rest{0.0F, 1.67F, -0.09F};
            const Vec3 saddle = Move(Joints(motion)[0], rest);
            EXPECT_LT(glm::distance(HorseBody::Seat(motion).position, saddle), 0.13F);
        }
    }
}

TEST(HorseBody, FollowsTheLimbsOfAFall) {
    const HorseLimbs standing = PoseHorse({}, {});
    std::vector<JointMatrix> joints;
    Shipped().Animate(standing, joints);
    for (std::size_t leg = 0; leg < 4; ++leg) {
        EXPECT_NEAR(Tip(joints, leg).y, 0.0F, 0.12F);
    }
    const Pose side{{0.0F, 0.3F, 0.0F}, glm::angleAxis(1.5708F, Vec3{0.0F, 0.0F, 1.0F})};
    HorseLimbs lying = standing;
    for (Pose& limb : lying) {
        limb = side * limb;
    }
    joints.clear();
    Shipped().Animate(lying, joints);
    for (const Vec3& place : Bent(joints, 1)) {
        EXPECT_LT(std::abs(place.y - 0.3F), 0.65F);
    }
}

TEST(HorseBody, RejectsDamagedFiles) {
    const std::vector<std::byte> good = ShippedFile();
    ASSERT_GT(good.size(), 1000U);
    const auto accepts = [](std::span<const std::byte> file) {
        return HorseBody::Parse(file).has_value();
    };
    for (const std::size_t size :
         {std::size_t{0}, std::size_t{12}, std::size_t{300}, good.size() / 2, good.size() - 1}) {
        EXPECT_FALSE(accepts(std::span(good).first(size))) << size;
    }
    const auto with = [&](std::size_t offset, std::uint32_t value) {
        std::vector<std::byte> changed = good;
        std::memcpy(changed.data() + offset, &value, sizeof(value));
        return changed;
    };
    EXPECT_FALSE(accepts(with(4, 27)));               // One joint too few.
    EXPECT_FALSE(accepts(with(8, 6)));                // Six bodies, as in the file of people.
    EXPECT_FALSE(accepts(with(good.size() - 4, 1U))); // A clip that is not there.
}

} // namespace
} // namespace frontier
