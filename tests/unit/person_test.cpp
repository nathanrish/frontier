#include "frontier/gameplay/person.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

namespace frontier {
namespace {

/// The people that ship with the game.
std::vector<std::byte> ShippedFile() {
    std::ifstream file(FRONTIER_ASSETS "/models/people.bin", std::ios::binary);
    const std::vector<char> text{std::istreambuf_iterator<char>(file), {}};
    std::vector<std::byte> bytes(text.size());
    std::ranges::transform(text, bytes.begin(), [](char c) { return static_cast<std::byte>(c); });
    return bytes;
}

const Cast& Shipped() {
    static const Result<Cast> cast = Cast::Parse(ShippedFile());
    EXPECT_TRUE(cast.has_value());
    return cast.value();
}

Vec3 Move(const JointMatrix& matrix, const Vec3& point) {
    const Vec4 p(point, 1.0F);
    return {glm::dot(matrix[0], p), glm::dot(matrix[1], p), glm::dot(matrix[2], p)};
}

/// The lowest, highest and widest reach of a body in a pose.
struct Extent {
    float bottom{1e9F};
    float top{-1e9F};
    float reach{0.0F};
};

Extent Pose(Body body, const HumanMotion& motion) {
    std::vector<JointMatrix> joints;
    Shipped().Animate(body, motion, joints);
    const Cast::Model& model = Shipped().ModelOf(body, 1);
    Extent extent;
    for (std::size_t i = 0; i < model.skin.size(); ++i) {
        const SkinVertex& skin = model.skin[i];
        Vec3 place{0.0F};
        for (std::size_t j = 0; j < 4; ++j) {
            place += Move(joints[skin.joints[j]], model.mesh.vertices[i].position) *
                     (static_cast<float>(skin.weights[j]) / 255.0F);
        }
        extent.bottom = std::min(extent.bottom, place.y);
        extent.top = std::max(extent.top, place.y);
        extent.reach = std::max({extent.reach, std::abs(place.x), std::abs(place.z)});
    }
    return extent;
}

TEST(Cast, ShipsSixPeopleInTwoLevelsOfDetail) {
    for (std::size_t i = 0; i < kBodies; ++i) {
        const auto body = static_cast<Body>(i);
        const Cast::Model& full = Shipped().ModelOf(body, 0);
        const Cast::Model& light = Shipped().ModelOf(body, 1);
        EXPECT_GT(full.mesh.indices.size(), 3U * 8000U);
        EXPECT_LT(light.mesh.indices.size() * 3, full.mesh.indices.size());
        EXPECT_EQ(full.mesh.vertices.size(), full.skin.size());
        for (const SkinVertex& skin : full.skin) {
            ASSERT_EQ(skin.weights[0] + skin.weights[1] + skin.weights[2] + skin.weights[3], 255);
        }
    }
}

TEST(Cast, KeepsFeetOnTheGroundThroughAWholeStep) {
    for (std::size_t i = 0; i < kBodies; ++i) {
        for (int step = 0; step < 8; ++step) {
            const float phase = static_cast<float>(step) * 0.785F;
            for (const float stride : {0.0F, 1.0F}) {
                const Extent extent = Pose(static_cast<Body>(i),
                                           {.phase = phase, .stride = stride, .seconds = phase});
                EXPECT_NEAR(extent.bottom, 0.0F, 0.07F) << i << " at " << phase;
                EXPECT_GT(extent.top, 1.5F);
                EXPECT_LT(extent.top, 2.15F);
                EXPECT_LT(extent.reach, 1.1F);
            }
        }
    }
}

TEST(Cast, StaysWholeInEveryMovementAndBlend) {
    for (const float stride : {0.0F, 0.5F, 1.5F, 2.0F, 5.0F}) {
        for (const float other : {0.0F, 0.5F, 1.0F}) {
            for (const bool riding : {false, true}) {
                const Extent extent = Pose(Body::Rider, {.phase = 40.0F,
                                                         .stride = stride,
                                                         .airborne = other,
                                                         .swimming = 1.0F - other,
                                                         .talking = other,
                                                         .seconds = 1234.5F,
                                                         .riding = riding});
                EXPECT_TRUE(std::isfinite(extent.bottom) && std::isfinite(extent.top));
                EXPECT_LT(extent.reach, 2.2F);
                EXPECT_GT(extent.top - extent.bottom, 0.3F);
                EXPECT_LT(extent.top - extent.bottom, 2.3F);
            }
        }
    }
}

TEST(Cast, RejectsDamagedFiles) {
    const std::vector<std::byte> good = ShippedFile();
    ASSERT_GT(good.size(), 1000U);
    const auto accepts = [](std::span<const std::byte> file) {
        return Cast::Parse(file).has_value();
    };
    EXPECT_FALSE(accepts({}));
    for (const std::size_t size :
         {std::size_t{3}, std::size_t{12}, std::size_t{200}, good.size() / 2, good.size() - 1}) {
        EXPECT_FALSE(accepts(std::span(good).first(size))) << size;
    }
    std::vector<std::byte> bytes = good;
    bytes.push_back(std::byte{0});
    EXPECT_FALSE(accepts(bytes));

    // Header words: magic, joints, people, then the parents. The first mesh follows the places.
    const auto with = [&](std::size_t offset, std::uint32_t value) {
        std::vector<std::byte> changed = good;
        std::memcpy(changed.data() + offset, &value, sizeof(value));
        return changed;
    };
    std::uint32_t joints = 0;
    std::memcpy(&joints, good.data() + 4, sizeof(joints));
    const std::size_t mesh = 12 + (joints * 4) + (joints * 12);
    EXPECT_FALSE(accepts(with(0, 1)));
    EXPECT_FALSE(accepts(with(4, 0xFFFFFFFFU)));
    EXPECT_FALSE(accepts(with(8, 7)));
    EXPECT_FALSE(accepts(with(16, 5)));                  // A parent that comes later.
    EXPECT_FALSE(accepts(with(mesh, 0xFFFFFFFFU)));      // Far more corners than there are.
    EXPECT_FALSE(accepts(with(mesh + 4, 4)));            // Not whole triangles.
    EXPECT_FALSE(accepts(with(mesh + 8 + 20, 0xFFFFU))); // A joint that does not exist.
}

} // namespace
} // namespace frontier
