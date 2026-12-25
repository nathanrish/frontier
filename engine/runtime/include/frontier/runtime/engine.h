#pragma once

#include "frontier/core/clock.h"
#include "frontier/core/config.h"
#include "frontier/core/log.h"
#include "frontier/core/memory.h"
#include "frontier/core/telemetry.h"
#include "frontier/graphics/renderer.h"
#include "frontier/graphics/rhi.h"
#include "frontier/jobs/job_system.h"
#include "frontier/platform/platform.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace frontier {

/// Game-side callbacks. All run on the main thread.
class IApplication {
public:
    IApplication() = default;
    IApplication(const IApplication&) = delete;
    IApplication& operator=(const IApplication&) = delete;
    virtual ~IApplication() = default;

    virtual void OnStart() = 0;
    /// Runs once per rendered frame, before the fixed steps, with the input for that frame.
    virtual void OnFrame(const InputState& input, double deltaSeconds) = 0;
    /// Runs zero or more times per frame at the configured fixed rate.
    virtual void OnFixedUpdate(double stepSeconds, JobSystem& jobs) = 0;
    /// Fills the scene; alpha blends the previous and current fixed step.
    virtual void OnExtract(double alpha, RenderScene& scene) = 0;
    virtual void OnShutdown() noexcept = 0;

    /// A device is ready and the renderer is empty: called at the start and after device loss.
    virtual Result<void> OnGraphicsReady(Renderer& /*renderer*/) { return {}; }
    /// Every GPU handle is dead. The renderer they came from is already gone.
    virtual void OnGraphicsLost() noexcept {}
    /// Runs once per frame before OnExtract. Uploads and releases GPU data here.
    virtual void OnStream(Renderer& /*renderer*/, JobSystem& /*jobs*/,
                          const QualitySettings& /*quality*/) {}
    /// Game state for telemetry and the page around the canvas: one JSON object.
    [[nodiscard]] virtual std::string StatusJson() const { return "{}"; }
};

enum class EngineState : std::uint8_t { Created, WaitingForDevice, Running, Failed, Stopped };

[[nodiscard]] std::string_view ToString(EngineState state) noexcept;

struct TelemetrySnapshot {
    EngineState state{EngineState::Created};
    std::uint64_t frames{0};
    std::uint64_t fixedSteps{0};
    Percentiles frameMs; ///< Time between frames.
    Percentiles cpuMs;   ///< Main-thread time spent inside Tick.
    Percentiles gpuMs;   ///< Zeros when the device cannot measure it.
    bool gpuTiming{false};
    RenderStats render;
    SurfaceExtent surface;
    PlatformMemory platformMemory;
    AllocatorStats engineMemory;
    std::uint32_t workers{0};
    std::uint64_t jobs{0};
    std::uint32_t gpuErrors{0};
    std::uint32_t deviceRecoveries{0};
    std::uint32_t pipelines{0};        ///< GPU programs the renderer needs.
    std::uint32_t pipelinesPending{0}; ///< Those still being compiled.
    std::uint64_t inputEvents{0};
    Camera camera;
    std::string adapter;
    std::string lastError;
    QualityTier quality{QualityTier::Medium};
    float renderScale{1.0F};
    std::uint64_t gpuBytes{0};
    std::string game{"{}"};
};

[[nodiscard]] std::string ToJson(const TelemetrySnapshot& snapshot);

/// Owns the frame loop and every engine subsystem. The platform, application and logger are
/// borrowed and must outlive it. Main thread only.
///
/// Lifecycle: Start, then Tick once per frame, then Shutdown. Device loss is recovered by building
/// a new device and renderer; simulation state survives.
class Engine {
public:
    Engine(const RuntimeConfig& config, IPlatform& platform, IApplication& application,
           Logger& logger, rhi::DeviceFactory deviceFactory);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    [[nodiscard]] Result<void> Start();
    /// Runs one frame. Returns false once the engine has stopped or failed.
    bool Tick();
    void Shutdown() noexcept;
    /// Suspends or resumes the loop, for example when a browser tab is hidden. While suspended,
    /// Tick does nothing, and the hidden time never reaches the simulation.
    void SetVisible(bool visible);

    [[nodiscard]] EngineState State() const noexcept { return state_; }
    [[nodiscard]] TelemetrySnapshot Snapshot() const;
    [[nodiscard]] rhi::IDevice* Device() noexcept { return device_.get(); }
    /// Null while there is no working device.
    [[nodiscard]] Renderer* GetRenderer() noexcept { return renderer_.get(); }

private:
    static constexpr std::uint32_t kMaxConsecutiveRecoveries = 3;

    void Fail(const Error& error);
    void RequestDevice();
    void ReleaseGraphics() noexcept;
    /// Moves device state forward. Returns true when a frame can be rendered.
    bool UpdateDevice();
    void Simulate(double nowSeconds);
    void RenderFrame();

    RuntimeConfig config_;
    IPlatform& platform_;
    IApplication& application_;
    Logger& logger_;
    rhi::DeviceFactory deviceFactory_;

    EngineState state_{EngineState::Created};
    SystemAllocator persistent_;
    LinearAllocator frameAllocator_;
    FrameClock frameClock_;
    FixedStepClock fixedClock_;
    std::unique_ptr<JobSystem> jobs_;
    std::unique_ptr<rhi::IDevice> device_;
    std::unique_ptr<Renderer> renderer_; // Declared after device_: must be destroyed first.
    RenderScene scene_;
    AdaptiveQuality quality_;

    SampleWindow frameMs_;
    SampleWindow cpuMs_;
    SampleWindow gpuMs_;
    RenderStats renderStats_;
    SurfaceExtent surface_;
    std::uint64_t frames_{0};
    std::uint64_t inputEvents_{0};
    std::uint32_t pipelines_{0};
    std::uint32_t recoveries_{0};
    std::uint32_t consecutiveRecoveries_{0};
    std::uint32_t gpuErrors_{0};
    bool visible_{true};
    std::string lastError_;
};

} // namespace frontier
