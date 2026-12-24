#include "frontier/graphics/null_device.h"
#include "frontier/runtime/engine.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>

namespace frontier {
namespace {

class FakePlatform final : public IPlatform {
public:
    std::string_view Name() const noexcept override { return "fake"; }
    Result<void> Initialize() override {
        if (failInitialize) {
            return std::unexpected(Error{.code = ErrorCode::PlatformFailure,
                                         .subsystem = "fake",
                                         .message = "no platform",
                                         .recoverability = Recoverability::Fatal,
                                         .resource = {},
                                         .context = {}});
        }
        return {};
    }
    void Shutdown() noexcept override { ++shutdowns; }
    double NowSeconds() const noexcept override { return now; }
    SurfaceExtent GetSurfaceExtent() const noexcept override { return extent; }
    InputState SampleInput() noexcept override { return input; }
    PlatformMemory Memory() const noexcept override { return {}; }

    double now{1.0};
    SurfaceExtent extent{640, 360};
    InputState input;
    bool failInitialize{false};
    int shutdowns{0};
};

/// Records what the engine asks of it.
class FakeApplication final : public IApplication {
public:
    void OnStart() override { ++starts; }
    void OnFrame(const InputState& input, double) override { keyHeld = input.IsDown(Key::W); }
    void OnFixedUpdate(double, JobSystem&) override { ++steps; }
    void OnExtract(double alpha, RenderScene&) override { lastAlpha = alpha; }
    void OnShutdown() noexcept override { ++shutdowns; }
    Result<void> OnGraphicsReady(Renderer&) override {
        ++graphicsReady;
        return {};
    }
    void OnGraphicsLost() noexcept override { ++graphicsLost; }

    int starts{0};
    int shutdowns{0};
    int graphicsReady{0};
    int graphicsLost{0};
    std::uint64_t steps{0};
    double lastAlpha{0.0};
    bool keyHeld{false};
};

class EngineTest : public testing::Test {
protected:
    std::unique_ptr<Engine> Make(RuntimeConfig config = {}) {
        config.workers = 2;
        return std::make_unique<Engine>(config, platform, application, logger, [this] {
            auto created = std::make_unique<rhi::NullDevice>(initialState);
            device = created.get();
            ++devicesCreated;
            return created;
        });
    }
    void Run(Engine& engine, int frames, double delta = 1.0 / 60.0) {
        for (int i = 0; i < frames; ++i) {
            platform.now += delta;
            engine.Tick();
        }
    }

    FakePlatform platform;
    FakeApplication application;
    Logger logger{LogLevel::Off};
    rhi::NullDevice* device{nullptr};
    rhi::DeviceState initialState{rhi::DeviceState::Ready};
    int devicesCreated{0};
};

TEST_F(EngineTest, RunsAndShutsDownCleanly) {
    const auto engine = Make();
    EXPECT_FALSE(engine->Tick());
    ASSERT_TRUE(engine->Start().has_value());
    EXPECT_FALSE(engine->Start().has_value());
    Run(*engine, 61);
    EXPECT_EQ(engine->State(), EngineState::Running);
    EXPECT_NEAR(static_cast<double>(engine->Snapshot().fixedSteps), 60.0, 1.0);
    EXPECT_EQ(device->FramesPresented(), 61U);
    engine->Shutdown();
    engine->Shutdown();
    EXPECT_EQ(engine->State(), EngineState::Stopped);
    EXPECT_EQ(platform.shutdowns, 1);
}

TEST_F(EngineTest, WaitsForPendingDevice) {
    initialState = rhi::DeviceState::Pending;
    const auto engine = Make();
    ASSERT_TRUE(engine->Start().has_value());
    Run(*engine, 5);
    EXPECT_EQ(engine->State(), EngineState::WaitingForDevice);
    EXPECT_EQ(engine->Snapshot().frames, 0U);
    device->SetState(rhi::DeviceState::Ready);
    Run(*engine, 1);
    EXPECT_EQ(engine->State(), EngineState::Running);
}

TEST_F(EngineTest, WaitsForPipelines) {
    initialState = rhi::DeviceState::Pending;
    const auto engine = Make();
    ASSERT_TRUE(engine->Start().has_value());
    device->SetPendingPipelines(3);
    device->SetState(rhi::DeviceState::Ready);
    Run(*engine, 5);
    EXPECT_EQ(engine->State(), EngineState::WaitingForDevice);
    EXPECT_EQ(engine->Snapshot().frames, 0U);
    EXPECT_EQ(engine->Snapshot().fixedSteps, 0U);
    EXPECT_EQ(engine->Snapshot().pipelines, 3U);
    device->SetPendingPipelines(1);
    Run(*engine, 1);
    EXPECT_EQ(engine->Snapshot().pipelinesPending, 1U);
    device->SetPendingPipelines(0);
    Run(*engine, 1);
    EXPECT_EQ(engine->State(), EngineState::Running);
    EXPECT_EQ(application.graphicsReady, 1);
}

TEST_F(EngineTest, FailsWhenAPipelineCannotBeCompiled) {
    const auto engine = Make();
    ASSERT_TRUE(engine->Start().has_value());
    device->SetPendingPipelines(1);
    Run(*engine, 1);
    device->SetState(rhi::DeviceState::Failed);
    Run(*engine, 1);
    EXPECT_EQ(engine->State(), EngineState::Failed);
}

TEST_F(EngineTest, RecoversFromDeviceLossKeepingSimulation) {
    const auto engine = Make();
    ASSERT_TRUE(engine->Start().has_value());
    Run(*engine, 30);
    const auto before = engine->Snapshot();
    device->SimulateLoss();
    Run(*engine, 30);
    const auto after = engine->Snapshot();
    EXPECT_EQ(after.state, EngineState::Running);
    EXPECT_EQ(after.deviceRecoveries, 1U);
    EXPECT_EQ(devicesCreated, 2);
    EXPECT_GT(after.fixedSteps, before.fixedSteps);
    EXPECT_EQ(application.graphicsReady, 2);
    EXPECT_EQ(application.graphicsLost, 1);
}

TEST_F(EngineTest, GivesUpAfterRepeatedLoss) {
    const auto engine = Make();
    ASSERT_TRUE(engine->Start().has_value());
    for (int i = 0; i < 4; ++i) {
        Run(*engine, 1);
        device->SimulateLoss();
        Run(*engine, 1);
    }
    EXPECT_EQ(engine->State(), EngineState::Failed);
    EXPECT_NE(engine->Snapshot().lastError.find("gpu-device-lost"), std::string::npos);
    EXPECT_FALSE(engine->Tick());
}

TEST_F(EngineTest, ReportsPlatformAndDeviceFailure) {
    platform.failInitialize = true;
    const auto broken = Make();
    EXPECT_FALSE(broken->Start().has_value());
    EXPECT_EQ(broken->State(), EngineState::Failed);

    platform.failInitialize = false;
    initialState = rhi::DeviceState::Failed;
    const auto engine = Make();
    ASSERT_TRUE(engine->Start().has_value());
    Run(*engine, 1);
    EXPECT_EQ(engine->State(), EngineState::Failed);
}

TEST_F(EngineTest, HiddenTimeNeverReachesSimulation) {
    const auto engine = Make();
    ASSERT_TRUE(engine->Start().has_value());
    Run(*engine, 10);
    const auto before = engine->Snapshot();
    engine->SetVisible(false);
    Run(*engine, 10, 60.0);
    EXPECT_EQ(engine->Snapshot().frames, before.frames);
    engine->SetVisible(true);
    Run(*engine, 1);
    EXPECT_EQ(engine->Snapshot().fixedSteps, before.fixedSteps);
}

TEST_F(EngineTest, FollowsResizeAndSkipsEmptySurface) {
    const auto engine = Make();
    ASSERT_TRUE(engine->Start().has_value());
    Run(*engine, 1);
    platform.extent = {1024, 768};
    Run(*engine, 1);
    EXPECT_EQ(device->Surface(), (SurfaceExtent{1024, 768}));
    platform.extent = {0, 0};
    Run(*engine, 3);
    EXPECT_EQ(engine->State(), EngineState::Running);
    EXPECT_EQ(device->FramesPresented(), 2U);
}

TEST_F(EngineTest, PassesInputToTheApplication) {
    const auto engine = Make();
    ASSERT_TRUE(engine->Start().has_value());
    platform.input.Set(Key::W, true);
    Run(*engine, 2);
    EXPECT_TRUE(application.keyHeld);
    EXPECT_GE(application.lastAlpha, 0.0);
    EXPECT_LT(application.lastAlpha, 1.0);
}

TEST_F(EngineTest, StopsAfterFrameLimitAndEscapesJson) {
    const auto engine = Make({.maxFrames = 3});
    ASSERT_TRUE(engine->Start().has_value());
    Run(*engine, 10);
    EXPECT_EQ(engine->State(), EngineState::Stopped);
    TelemetrySnapshot snapshot = engine->Snapshot();
    EXPECT_EQ(snapshot.frames, 3U);
    snapshot.lastError = "a \"quoted\"\nline";
    EXPECT_NE(ToJson(snapshot).find(R"("lastError":"a \"quoted\"\u000aline")"), std::string::npos);
}

} // namespace
} // namespace frontier
