#include "frontier/gameplay/scatter.h"
#include "frontier/gameplay/sky.h"
#include "frontier/gameplay/terrain_chunk.h"
#include "frontier/gameplay/terrain_field.h"
#include "frontier/world/cell_streamer.h"

#include <gtest/gtest.h>

#include <cmath>
#include <string>

namespace frontier {
namespace {

using Streamer = CellStreamer<std::string, int>;

class StreamerTest : public testing::Test {
protected:
    Result<void> Update(Vec2 focus, float radius = 15.0F) {
        return streamer.Update(
            focus, radius, jobs,
            [this](CellCoord, std::string& payload) -> Result<int> {
                if (failNext) {
                    failNext = false;
                    return std::unexpected(Error{});
                }
                EXPECT_FALSE(payload.empty());
                ++live;
                return live;
            },
            [this](int&) { --live; });
    }

    JobSystem jobs{0}; // Runs every build at once, so each step is predictable.
    Streamer streamer{{.cellSize = 10.0F,
                       .keepMargin = 10.0F,
                       .maxLoading = 3,
                       .maxActivationsPerUpdate = 2,
                       .minCell = {-5, -5},
                       .maxCell = {5, 5}},
                      [](CellCoord c) { return std::to_string(c.x) + "," + std::to_string(c.z); }};
    int live{0};
    bool failNext{false};
};

TEST_F(StreamerTest, LoadsNearestFirstWithinItsLimits) {
    ASSERT_TRUE(Update({5.0F, 5.0F}).has_value());
    EXPECT_EQ(streamer.State({0, 0}), CellState::Loading);
    EXPECT_EQ(streamer.Counts().loading, 3U);
    EXPECT_FLOAT_EQ(streamer.CompleteRadius(), 0.0F);
    ASSERT_TRUE(Update({5.0F, 5.0F}).has_value());
    EXPECT_EQ(streamer.State({0, 0}), CellState::Active);
    EXPECT_EQ(streamer.Counts().active, 2U);
    for (int i = 0; i < 20; ++i) {
        ASSERT_TRUE(Update({5.0F, 5.0F}).has_value());
    }
    EXPECT_EQ(streamer.Counts().active, static_cast<std::size_t>(live));
    EXPECT_FLOAT_EQ(streamer.CompleteRadius(), 15.0F);
}

TEST_F(StreamerTest, KeepsCellsAcrossSmallMovesAndReleasesFarOnes) {
    for (int i = 0; i < 20; ++i) {
        ASSERT_TRUE(Update({5.0F, 5.0F}).has_value());
    }
    ASSERT_TRUE(Update({27.0F, 5.0F}).has_value());
    EXPECT_EQ(streamer.State({0, 0}), CellState::Inactive);
    ASSERT_TRUE(Update({5.0F, 5.0F}).has_value());
    EXPECT_EQ(streamer.State({0, 0}), CellState::Active);
    for (int i = 0; i < 40; ++i) {
        ASSERT_TRUE(Update({500.0F, 500.0F}).has_value());
    }
    EXPECT_EQ(live, 0);
    EXPECT_EQ(streamer.State({0, 0}), CellState::Unloaded);
}

TEST_F(StreamerTest, RetriesAfterAFailedActivationAndClears) {
    failNext = true;
    ASSERT_TRUE(Update({5.0F, 5.0F}).has_value());
    EXPECT_FALSE(Update({5.0F, 5.0F}).has_value());
    for (int i = 0; i < 20; ++i) {
        ASSERT_TRUE(Update({5.0F, 5.0F}).has_value());
    }
    EXPECT_FLOAT_EQ(streamer.CompleteRadius(), 15.0F);
    streamer.Clear([this](int&) { --live; });
    EXPECT_EQ(live, 0);
}

TEST(TerrainField, HasTheAuthoredLandmarks) {
    const TerrainField field;
    EXPECT_NEAR(field.Height(0.0F, 0.0F), TerrainField::kTownHeight, 0.01F);
    EXPECT_NEAR(field.Height(60.0F, 40.0F), TerrainField::kTownHeight, 0.01F);
    // The river is deep, except at the ford.
    EXPECT_LT(field.Height(TerrainField::RiverCenter(400.0F), 400.0F), -2.0F);
    const float ford =
        field.Height(TerrainField::RiverCenter(TerrainField::kFordZ), TerrainField::kFordZ);
    EXPECT_LT(ford, 0.0F);
    EXPECT_GT(ford, -0.6F);
    EXPECT_GT(field.Height(1950.0F, 0.0F), 60.0F);
    EXPECT_GT(field.Height(980.0F, -420.0F), 80.0F);
}

TEST(TerrainField, RoadStaysWalkable) {
    const TerrainField field;
    const auto road = TerrainField::Road();
    for (std::size_t i = 0; i + 1 < road.size(); ++i) {
        const float length = glm::distance(road[i], road[i + 1]);
        for (float at = 0.0F; at < length; at += 4.0F) {
            const Vec2 here = glm::mix(road[i], road[i + 1], at / length);
            const Vec2 there = glm::mix(road[i], road[i + 1], (at + 2.0F) / length);
            const float grade =
                std::abs(field.Height(there.x, there.y) - field.Height(here.x, here.y)) / 2.0F;
            EXPECT_LT(grade, 0.6F) << "near " << here.x << ", " << here.y;
            EXPECT_GT(field.Height(here.x, here.y), -0.7F) << "near " << here.x << ", " << here.y;
        }
    }
}

TEST(TerrainChunk, NeighboursShareEdgesAndIndicesAreValid) {
    const TerrainField field;
    const MeshData left = terrain_chunk::BuildMesh(field, {0, 0});
    const MeshData right = terrain_chunk::BuildMesh(field, {1, 0});
    constexpr std::size_t kSide = terrain_chunk::kQuads + 1;
    for (std::size_t z = 0; z < kSide; ++z) {
        const Vertex& a = left.vertices.at((z * kSide) + kSide - 1);
        const Vertex& b = right.vertices.at(z * kSide);
        EXPECT_EQ(a.position, b.position);
        EXPECT_EQ(a.normal, b.normal);
    }
    std::size_t previous = left.vertices.size() * 100;
    for (const auto& list : terrain_chunk::IndexLists()) {
        EXPECT_LT(list.size(), previous);
        previous = list.size();
        EXPECT_LT(*std::ranges::max_element(list), left.vertices.size());
        const Vec3 a = left.vertices[list[0]].position;
        const Vec3 b = left.vertices[list[1]].position;
        const Vec3 c = left.vertices[list[2]].position;
        EXPECT_GT(glm::cross(b - a, c - a).y, 0.0F);
    }
}

TEST(Scatter, IsRepeatableAndAvoidsRoadsWaterAndTown) {
    const TerrainField field;
    std::size_t total = 0;
    for (int z = -4; z < 4; ++z) {
        for (int x = -4; x < 6; ++x) {
            const ScatteredProps props = ScatterProps(field, {x, z});
            const ScatteredProps again = ScatterProps(field, {x, z});
            for (std::size_t kind = 0; kind < kPropKinds; ++kind) {
                ASSERT_EQ(props[kind].size(), again[kind].size());
                total += props[kind].size();
                for (const PropPlacement& prop : props[kind]) {
                    const Vec3& p = prop.position;
                    EXPECT_GT(TerrainField::RoadDistance(p.x, p.z), 4.9F);
                    EXPECT_GT(std::hypot(p.x, p.z), 149.0F);
                    EXPECT_NEAR(p.y, field.Height(p.x, p.z), 0.01F);
                }
            }
        }
    }
    EXPECT_GT(total, 1000U);
    EXPECT_FALSE(ScatterGrass(field, {-12, 8}).empty());
}

TEST(Sky, StaysFiniteAndBrighterByDay) {
    for (const WeatherPreset& preset : WeatherPresets()) {
        for (double hour = 0.0; hour < 24.0; hour += 0.25) {
            const Environment env = EvaluateEnvironment(hour, preset.weather, 10.0, 0.0F);
            EXPECT_NEAR(glm::length(env.toSun), 1.0F, 1e-4F);
            EXPECT_GE(env.toSun.y, -0.03F) << preset.name << " " << hour;
            EXPECT_GE(env.sunColor.r, 0.0F);
        }
    }
    const Weather clear;
    EXPECT_GT(EvaluateEnvironment(12.0, clear, 0.0, 0.0F).sunColor.g,
              EvaluateEnvironment(0.0, clear, 0.0, 0.0F).sunColor.g * 5.0F);
}

} // namespace
} // namespace frontier
