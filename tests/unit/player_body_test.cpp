#include "shipped.h"

#include "frontier/gameplay/person.h"

#include <cmath>
#include <cstring>
#include <limits>

namespace frontier {
namespace {

using Slot = PlayerBody::Slot;
constexpr int kOutfits = 8;
constexpr int kHair = 10;

struct Box {
    Vec3 low{1e9F};
    Vec3 high{-1e9F};
};

Box Around(const SkinnedModel& model) {
    Box box;
    for (const Vertex& vertex : model.mesh.vertices) {
        box.low = glm::min(box.low, vertex.position);
        box.high = glm::max(box.high, vertex.position);
    }
    return box;
}

/// Builds from one end of every slider to the other.
std::vector<PlayerShape> ManyShapes() {
    std::vector<PlayerShape> shapes;
    for (const float sex : {0.0F, 0.5F, 1.0F}) {
        for (const float age : {0.0F, 1.0F}) {
            for (const float weight : {-1.0F, 1.0F}) {
                for (std::size_t kind = 0; kind < 3; ++kind) {
                    PlayerShape shape{.sex = sex, .age = age, .ancestry = {}};
                    shape.ancestry.at(kind) = 1.0F;
                    shape.weight = weight;
                    shape.muscle = weight * (kind == 0 ? 1.0F : -1.0F);
                    shape.height = kind == 1 ? -1.0F : 1.0F;
                    shape.face.fill(kind == 2 ? 1.0F : -1.0F);
                    shapes.push_back(shape);
                }
            }
        }
    }
    return shapes;
}

TEST(PlayerBody, FitsEveryOutfitToEveryBuild) {
    for (int outfit = 0; outfit < kOutfits; ++outfit) {
        const PlayerBody body = ShippedPlayer(outfit);
        ASSERT_TRUE(body.Complete());
        for (const PlayerShape& shape : ManyShapes()) {
            const PlayerBody::Shaped shaped = body.Shape(shape);
            const Box box = Around(shaped.model);
            EXPECT_NEAR(box.low.y, 0.0F, 0.05F) << outfit;
            EXPECT_GT(box.high.y, 1.35F) << outfit;
            EXPECT_LT(box.high.y, 2.2F) << outfit;
            EXPECT_LT(box.high.x - box.low.x, 2.2F) << outfit;
            EXPECT_LT(box.high.z - box.low.z, 1.0F) << outfit;
            EXPECT_EQ(shaped.model.mesh.vertices.size(), shaped.model.skin.size());
            for (const std::uint32_t index : shaped.model.mesh.indices) {
                ASSERT_LT(index, shaped.model.mesh.vertices.size());
            }
        }
    }
}

TEST(PlayerBody, FollowsEachChoice) {
    const PlayerBody body = ShippedPlayer();
    const auto box = [&](const PlayerShape& shape) { return Around(body.Shape(shape).model); };
    PlayerShape tall;
    tall.height = 1.0F;
    PlayerShape small;
    small.height = -1.0F;
    EXPECT_GT(box(tall).high.y, box(small).high.y + 0.2F);

    PlayerShape heavy;
    heavy.weight = 1.0F;
    PlayerShape slim;
    slim.weight = -1.0F;
    const auto waist = [&](const PlayerShape& shape) {
        float front = 0.0F;
        float back = 0.0F;
        for (const Vertex& vertex : body.Shape(shape).model.mesh.vertices) {
            const Vec3& at = vertex.position;
            if (at.y > 1.0F && at.y < 1.15F && std::abs(at.x) < 0.1F) {
                front = std::min(front, at.z);
                back = std::max(back, at.z);
            }
        }
        return back - front;
    };
    EXPECT_GT(waist(heavy), waist(slim) + 0.05F);

    // The skeleton grows with the body, or clothes would tear at the joints.
    EXPECT_GT(body.Shape(tall).skeleton.RestPosition(6).y,
              body.Shape(small).skeleton.RestPosition(6).y + 0.15F);
}

TEST(PlayerBody, ChangesTheFaceWithEverySlider) {
    const PlayerBody body = ShippedPlayer();
    const SkinnedModel usual = body.Shape({}).model;
    for (std::size_t feature = 0; feature < PlayerShape::kFeatures; ++feature) {
        PlayerShape shape;
        shape.face.at(feature) = 1.0F;
        const SkinnedModel changed = body.Shape(shape).model;
        float most = 0.0F;
        for (std::size_t i = 0; i < usual.mesh.vertices.size(); ++i) {
            const Vec3& from = usual.mesh.vertices[i].position;
            const float moved = glm::distance(from, changed.mesh.vertices[i].position);
            most = std::max(most, moved);
            if (from.y < 1.3F) {
                EXPECT_LT(moved, 0.001F) << feature; // Only the head changes.
            }
        }
        EXPECT_GT(most, 0.002F) << feature;
        EXPECT_LT(most, 0.02F) << feature;
    }
}

TEST(PlayerBody, KeepsHairUnderAHat) {
    for (int i = 0; i < kHair; ++i) {
        PlayerBody body = ShippedPlayer();
        const std::string name = "player/hair" + std::to_string(i) + ".bin";
        const std::size_t bald = body.Shape({}).model.mesh.indices.size();
        ASSERT_TRUE(body.Wear(Slot::Hair, ShippedBytes(name)).has_value()) << i;
        const std::size_t open = body.Shape({}).model.mesh.indices.size();
        EXPECT_GT(open, bald) << i;
        ASSERT_TRUE(body.Wear(Slot::Hat, ShippedBytes("player/hat0.bin")).has_value());
        const PlayerBody::Shaped covered = body.Shape({});
        body.TakeOff(Slot::Hair);
        const std::size_t hat = body.Shape({}).model.mesh.indices.size();
        EXPECT_LT(covered.model.mesh.indices.size(), open - bald + hat) << i;
        // Nothing sticks out of the crown.
        EXPECT_NEAR(Around(covered.model).high.y, Around(body.Shape({}).model).high.y, 1e-4F) << i;
    }
}

TEST(PlayerBody, MakesHarmlessShapesFromAnyNumbers) {
    const float broken = std::numeric_limits<float>::quiet_NaN();
    const std::vector<float> numbers(15, broken);
    const PlayerShape fromBroken = PlayerShape::From(numbers);
    const PlayerShape fromNothing = PlayerShape::From({});
    const PlayerShape fromHuge = PlayerShape::From(std::vector<float>(40, 1e30F));
    const PlayerShape fromZeros = PlayerShape::From(std::vector<float>(15, 0.0F));
    for (const PlayerShape& shape : {fromBroken, fromNothing, fromHuge, fromZeros}) {
        EXPECT_NEAR(shape.ancestry[0] + shape.ancestry[1] + shape.ancestry[2], 1.0F, 1e-5F);
        EXPECT_TRUE(shape.sex >= 0.0F && shape.sex <= 1.0F);
        EXPECT_TRUE(shape.age >= 0.0F && shape.age <= 1.0F);
        EXPECT_LE(std::abs(shape.weight), 1.0F);
    }
}

TEST(PlayerBody, RejectsDamagedFiles) {
    const std::vector<std::byte> shape = ShippedBytes("player/shape.bin");
    const std::vector<std::byte> hair = ShippedBytes("player/hair1.bin");
    ASSERT_GT(shape.size(), 1000U);
    ASSERT_GT(hair.size(), 1000U);
    PlayerBody body = ShippedPlayer();
    for (const std::size_t size : {std::size_t{0}, std::size_t{10}, std::size_t{400}}) {
        EXPECT_FALSE(PlayerBody::Parse(std::span(shape).first(size)).has_value());
        EXPECT_FALSE(body.Wear(Slot::Hair, std::span(hair).first(size)).has_value());
    }
    EXPECT_FALSE(PlayerBody::Parse(std::span(shape).first(shape.size() - 1)).has_value());
    EXPECT_FALSE(body.Wear(Slot::Hair, std::span(hair).first(hair.size() - 1)).has_value());
    EXPECT_FALSE(body.Wear(Slot::Hat, hair).has_value()); // Only hair can lie under a hat.
    const auto with = [](std::vector<std::byte> bytes, std::size_t offset, std::uint32_t value) {
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
        return bytes;
    };
    for (const std::size_t word : {0U, 4U, 8U, 12U, 16U, 20U}) {
        EXPECT_FALSE(PlayerBody::Parse(with(shape, word, 0xFFFFFFFEU)).has_value()) << word;
        EXPECT_FALSE(body.Wear(Slot::Hair, with(hair, word, 0xFFFFFFFFU)).has_value()) << word;
    }
    EXPECT_TRUE(body.Complete()); // What was worn stays on.
}

} // namespace
} // namespace frontier
