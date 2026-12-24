#include "frontier/core/clock.h"
#include "frontier/core/config.h"
#include "frontier/core/handle.h"
#include "frontier/core/log.h"
#include "frontier/core/memory.h"
#include "frontier/core/telemetry.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace frontier {
namespace {

TEST(FrameClock, FirstTickIsZeroThenMeasures) {
    FrameClock clock;
    EXPECT_DOUBLE_EQ(clock.Tick(100.0), 0.0);
    EXPECT_NEAR(clock.Tick(100.016), 0.016, 1e-9);
}

TEST(FrameClock, ClampsLongGapsAndIgnoresBackwardsTime) {
    FrameClock clock(0.1);
    clock.Tick(0.0);
    EXPECT_DOUBLE_EQ(clock.Tick(60.0), 0.1);
    EXPECT_DOUBLE_EQ(clock.RawDelta(), 60.0);
    EXPECT_DOUBLE_EQ(clock.Tick(59.0), 0.0);
}

TEST(FrameClock, ResetForgetsHiddenTime) {
    FrameClock clock;
    clock.Tick(0.0);
    clock.Reset();
    EXPECT_DOUBLE_EQ(clock.Tick(500.0), 0.0);
}

TEST(FixedStepClock, AccumulatesAcrossFrames) {
    FixedStepClock clock(0.01, 100);
    EXPECT_EQ(clock.Advance(0.025), 2U);
    EXPECT_NEAR(clock.Alpha(), 0.5, 1e-9);
    EXPECT_EQ(clock.Advance(0.006), 1U);
    EXPECT_EQ(clock.TotalSteps(), 3U);
}

TEST(FixedStepClock, DropsBacklogBeyondLimit) {
    FixedStepClock clock(0.01, 4);
    EXPECT_EQ(clock.Advance(1.0), 4U);
    EXPECT_LT(clock.Alpha(), 1.0);
    EXPECT_EQ(clock.Advance(0.0), 0U);
}

TEST(HandlePool, DetectsStaleHandlesAfterReuse) {
    struct Tag;
    HandlePool<std::string, Tag> pool;
    const auto first = pool.Insert("first");
    ASSERT_NE(pool.Get(first), nullptr);
    EXPECT_TRUE(pool.Remove(first));
    EXPECT_FALSE(pool.Remove(first));
    const auto second = pool.Insert("second");
    EXPECT_EQ(second.index, first.index);
    EXPECT_NE(second, first);
    EXPECT_EQ(pool.Get(first), nullptr);
    EXPECT_EQ(*pool.Get(second), "second");
    EXPECT_EQ(pool.Get({}), nullptr);
    EXPECT_EQ(pool.Get({99, 1}), nullptr);
}

TEST(SystemAllocator, TracksUseAndHighWater) {
    SystemAllocator allocator;
    void* a = allocator.Allocate(100, 64);
    void* b = allocator.Allocate(50, 8);
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(a) % 64, 0U);
    allocator.Deallocate(a, 100);
    EXPECT_EQ(allocator.Stats().bytesInUse, 50U);
    EXPECT_EQ(allocator.Stats().highWaterBytes, 150U);
    allocator.Deallocate(b, 50);
    EXPECT_EQ(allocator.Stats().liveAllocations, 0U);
    EXPECT_EQ(allocator.Allocate(0, 8), nullptr);
    EXPECT_EQ(allocator.Allocate(8, 3), nullptr);
}

TEST(LinearAllocator, AlignsExhaustsAndRewinds) {
    SystemAllocator parent;
    {
        LinearAllocator linear(parent, 256);
        ASSERT_NE(linear.Allocate(3, 1), nullptr);
        void* aligned = linear.Allocate(16, 32);
        ASSERT_NE(aligned, nullptr);
        EXPECT_EQ(reinterpret_cast<std::uintptr_t>(aligned) % 32, 0U);
        const auto marker = linear.GetMarker();
        void* scoped = linear.Allocate(64, 8);
        linear.Rewind(marker);
        EXPECT_EQ(linear.Allocate(64, 8), scoped);
        EXPECT_EQ(linear.Allocate(512, 8), nullptr);
        linear.Reset();
        EXPECT_EQ(linear.Stats().bytesInUse, 0U);
        EXPECT_NE(linear.Allocate(256, 1), nullptr);
    }
    EXPECT_EQ(parent.Stats().bytesInUse, 0U);
}

TEST(PoolAllocator, ReusesBlocksAndReportsExhaustion) {
    SystemAllocator parent;
    {
        PoolAllocator pool(parent, 24, 2);
        void* a = pool.Allocate(24, 8);
        void* b = pool.Allocate(8, 8);
        ASSERT_NE(a, nullptr);
        ASSERT_NE(b, nullptr);
        EXPECT_EQ(pool.Allocate(8, 8), nullptr);
        pool.Deallocate(a, 24);
        EXPECT_EQ(pool.Allocate(24, 8), a);
        EXPECT_EQ(pool.Allocate(4096, 8), nullptr);
        pool.Deallocate(a, 24);
        pool.Deallocate(b, 8);
    }
    EXPECT_EQ(parent.Stats().liveAllocations, 0U);
}

TEST(Logger, FiltersAndFormatsFields) {
    Logger logger(LogLevel::Info);
    std::vector<std::string> lines;
    logger.AddSink([&](const LogRecord& record) { lines.push_back(Format(record)); });
    logger.Write(LogLevel::Debug, "core", "hidden");
    logger.Write(LogLevel::Warn, "gpu", "slow frame", {{"ms", 21}, {"cause", "shader compile"}});
    ASSERT_EQ(lines.size(), 1U);
    EXPECT_EQ(lines[0], "[warn] [gpu] slow frame ms=21 cause=\"shader compile\"");
}

TEST(Config, ParsesKnownKeys) {
    const std::array<std::string_view, 4> args{"log=debug", "--workers=2", "fixed-hz=30",
                                               "frames=10"};
    const auto config = ParseConfig(args);
    ASSERT_TRUE(config.has_value());
    EXPECT_EQ(config->logLevel, LogLevel::Debug);
    EXPECT_EQ(config->workers, 2U);
    EXPECT_DOUBLE_EQ(config->fixedHz, 30.0);
    EXPECT_EQ(config->maxFrames, 10U);
    const auto world =
        ParseConfig(std::array<std::string_view, 3>{"quality=low", "hour=21.5", "weather=rain"});
    ASSERT_TRUE(world.has_value());
    EXPECT_EQ(world->quality, "low");
    EXPECT_EQ(world->weather, "rain");
    EXPECT_DOUBLE_EQ(world->startHour, 21.5);
}

TEST(Config, RejectsBadInputWithStructuredError) {
    for (const std::string_view bad :
         {"workers", "workers=-1", "workers=two", "workers=1.5", "fixed-hz=0", "max-delta=nan",
          "log=loud", "colour=red", "frames=", "quality=best", "hour=24", "fresh=2", "figures=2"}) {
        const auto config = ParseConfig(std::array{bad});
        ASSERT_FALSE(config.has_value()) << bad;
        EXPECT_EQ(config.error().code, ErrorCode::InvalidArgument);
        EXPECT_EQ(config.error().resource, bad);
    }
}

TEST(SampleWindow, ComputesNearestRankOverRecentSamples) {
    SampleWindow window;
    EXPECT_DOUBLE_EQ(window.Compute().p99, 0.0);
    for (int i = 100; i >= 1; --i) {
        window.Add(i);
    }
    EXPECT_DOUBLE_EQ(window.Compute().p50, 50.0);
    EXPECT_DOUBLE_EQ(window.Compute().p95, 95.0);
    EXPECT_DOUBLE_EQ(window.Compute().p99, 99.0);
    for (std::size_t i = 0; i < SampleWindow::kCapacity; ++i) {
        window.Add(7.0);
    }
    EXPECT_DOUBLE_EQ(window.Compute().p99, 7.0);
}

} // namespace
} // namespace frontier
