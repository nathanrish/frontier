#include "frontier/runtime/engine.h"

#include <algorithm>
#include <utility>

namespace frontier {

namespace {
constexpr std::size_t kFrameAllocatorBytes = std::size_t{1} << 20U;
constexpr std::uint32_t kStableFramesAfterRecovery = 60;
} // namespace

std::string_view ToString(EngineState state) noexcept {
    switch (state) {
    case EngineState::Created: return "created";
    case EngineState::WaitingForDevice: return "waiting-for-device";
    case EngineState::Running: return "running";
    case EngineState::Failed: return "failed";
    case EngineState::Stopped: return "stopped";
    }
    return "unknown";
}

Engine::Engine(const RuntimeConfig& config, IPlatform& platform, IApplication& application,
               Logger& logger, rhi::DeviceFactory deviceFactory)
    : config_(config), platform_(platform), application_(application), logger_(logger),
      deviceFactory_(std::move(deviceFactory)), frameAllocator_(persistent_, kFrameAllocatorBytes),
      frameClock_(config.maxFrameDeltaSeconds), fixedClock_(1.0 / config.fixedHz),
      quality_(ParseQualityTier(config.quality)) {}

Engine::~Engine() {
    Shutdown();
}

Result<void> Engine::Start() {
    if (state_ != EngineState::Created) {
        return std::unexpected(Error{.code = ErrorCode::InvalidState,
                                     .subsystem = "engine",
                                     .message = "Start called twice",
                                     .recoverability = Recoverability::Recoverable,
                                     .resource = {},
                                     .context = std::string(ToString(state_))});
    }
    if (frameAllocator_.Capacity() == 0) {
        const Error error{.code = ErrorCode::OutOfMemory,
                          .subsystem = "engine",
                          .message = "could not reserve frame memory",
                          .recoverability = Recoverability::Fatal,
                          .resource = {},
                          .context = {}};
        Fail(error);
        return std::unexpected(error);
    }
    if (auto initialized = platform_.Initialize(); !initialized) {
        Fail(initialized.error());
        return initialized;
    }
    jobs_ = std::make_unique<JobSystem>(config_.workers);
    logger_.Write(LogLevel::Info, "engine", "starting",
                  {{"platform", platform_.Name()},
                   {"workers", jobs_->WorkerCount()},
                   {"fixed_hz", config_.fixedHz}});
    application_.OnStart();
    RequestDevice();
    return {};
}

void Engine::RequestDevice() {
    state_ = EngineState::WaitingForDevice;
    device_ = deviceFactory_();
}

void Engine::ReleaseGraphics() noexcept {
    if (renderer_ != nullptr) {
        renderer_.reset();
        application_.OnGraphicsLost();
    }
    device_.reset();
}

void Engine::Fail(const Error& error) {
    lastError_ = Describe(error);
    logger_.Write(
        LogLevel::Error, error.subsystem, error.message,
        {{"code", ToString(error.code)}, {"resource", error.resource}, {"context", error.context}});
    ReleaseGraphics();
    state_ = EngineState::Failed;
}

bool Engine::UpdateDevice() {
    switch (device_->GetState()) {
    case rhi::DeviceState::Pending: return false;
    case rhi::DeviceState::Failed: Fail(device_->LastError()); return false;
    case rhi::DeviceState::Lost: {
        const Error error = device_->LastError();
        gpuErrors_ += device_->ErrorCount();
        if (consecutiveRecoveries_ >= kMaxConsecutiveRecoveries) {
            Fail(error);
            return false;
        }
        ++recoveries_;
        ++consecutiveRecoveries_;
        logger_.Write(LogLevel::Warn, "engine", "GPU device lost, recreating it",
                      {{"reason", error.message}, {"attempt", consecutiveRecoveries_}});
        ReleaseGraphics();
        RequestDevice();
        return false;
    }
    case rhi::DeviceState::Ready: break;
    }

    if (renderer_ == nullptr) {
        renderer_ = std::make_unique<Renderer>(*device_);
        if (auto initialized = renderer_->Initialize(); !initialized) {
            Fail(initialized.error());
            return false;
        }
        if (auto ready = application_.OnGraphicsReady(*renderer_); !ready) {
            Fail(ready.error());
            return false;
        }
        pipelines_ = device_->PendingPipelines();
        logger_.Write(LogLevel::Info, "graphics", "preparing pipelines", {{"count", pipelines_}});
    }
    if (state_ == EngineState::WaitingForDevice) {
        if (device_->PendingPipelines() > 0) {
            return false;
        }
        const rhi::DeviceInfo& info = device_->Info();
        logger_.Write(LogLevel::Info, "graphics", "device ready",
                      {{"backend", info.backend},
                       {"vendor", info.vendor},
                       {"architecture", info.architecture},
                       {"max_texture_2d", info.maxTextureDimension2D},
                       {"gpu_timing", info.gpuTiming}});
        frameClock_.Reset();
        state_ = EngineState::Running;
    }
    return true;
}

void Engine::Simulate(double nowSeconds) {
    const double delta = frameClock_.Tick(nowSeconds);
    if (frameClock_.RawDelta() > 0.0) {
        frameMs_.Add(frameClock_.RawDelta() * 1000.0);
    }
    const InputState input = platform_.SampleInput();
    inputEvents_ = input.eventCount;
    application_.OnFrame(input, delta);
    const std::uint32_t steps = fixedClock_.Advance(delta);
    for (std::uint32_t i = 0; i < steps; ++i) {
        application_.OnFixedUpdate(fixedClock_.StepSeconds(), *jobs_);
    }
}

void Engine::RenderFrame() {
    surface_ = platform_.GetSurfaceExtent();
    if (surface_.width == 0 || surface_.height == 0) {
        return;
    }
    const std::uint32_t limit = device_->Info().maxTextureDimension2D;
    surface_ = {std::min(surface_.width, limit), std::min(surface_.height, limit)};
    const QualitySettings settings = SettingsFor(quality_.Tier());
    if (auto configured = renderer_->Configure(surface_, settings, quality_.RenderScale());
        !configured) {
        Fail(configured.error());
        return;
    }
    application_.OnStream(*renderer_, *jobs_, settings);
    scene_.Clear();
    application_.OnExtract(fixedClock_.Alpha(), scene_);
    const auto rendered = renderer_->Render(scene_);
    if (!rendered) {
        // A skipped frame is recoverable; device loss is picked up by the next UpdateDevice.
        lastError_ = Describe(rendered.error());
        logger_.Write(LogLevel::Warn, "graphics", "frame skipped", {{"reason", lastError_}});
        return;
    }
    renderStats_ = *rendered;
    if (const double gpu = device_->LastGpuFrameMs(); gpu >= 0.0) {
        gpuMs_.Add(gpu);
    }
}

bool Engine::Tick() {
    if (state_ != EngineState::WaitingForDevice && state_ != EngineState::Running) {
        return false;
    }
    if (!visible_) {
        return true;
    }
    const double start = platform_.NowSeconds();
    frameAllocator_.Reset();
    if (!UpdateDevice()) {
        return state_ != EngineState::Failed;
    }
    Simulate(start);
    RenderFrame();
    if (state_ == EngineState::Failed) {
        return false;
    }
    const double cpu = (platform_.NowSeconds() - start) * 1000.0;
    cpuMs_.Add(cpu);
    quality_.Update(frameClock_.RawDelta() * 1000.0, cpu, device_->LastGpuFrameMs());
    if (++frames_ == 1) {
        logger_.Write(LogLevel::Info, "engine", "first frame drawn");
    }
    if (consecutiveRecoveries_ > 0 && frames_ % kStableFramesAfterRecovery == 0) {
        consecutiveRecoveries_ = 0;
    }
    if (config_.maxFrames != 0 && frames_ >= config_.maxFrames) {
        Shutdown();
        return false;
    }
    return true;
}

void Engine::SetVisible(bool visible) {
    if (visible == visible_) {
        return;
    }
    visible_ = visible;
    frameClock_.Reset();
    logger_.Write(LogLevel::Info, "engine", visible ? "resumed" : "suspended");
}

void Engine::Shutdown() noexcept {
    if (state_ == EngineState::Created || state_ == EngineState::Stopped) {
        return;
    }
    ReleaseGraphics();
    if (jobs_ != nullptr) {
        application_.OnShutdown();
        jobs_.reset();
        platform_.Shutdown();
    }
    state_ = EngineState::Stopped;
    logger_.Write(LogLevel::Info, "engine", "stopped", {{"frames", frames_}});
}

TelemetrySnapshot Engine::Snapshot() const {
    TelemetrySnapshot snapshot;
    snapshot.state = state_;
    snapshot.frames = frames_;
    snapshot.fixedSteps = fixedClock_.TotalSteps();
    snapshot.frameMs = frameMs_.Compute();
    snapshot.cpuMs = cpuMs_.Compute();
    snapshot.gpuMs = gpuMs_.Compute();
    snapshot.render = renderStats_;
    snapshot.surface = surface_;
    snapshot.platformMemory = platform_.Memory();
    snapshot.engineMemory = persistent_.Stats();
    snapshot.gpuErrors = gpuErrors_;
    snapshot.deviceRecoveries = recoveries_;
    snapshot.inputEvents = inputEvents_;
    snapshot.camera = scene_.camera;
    snapshot.lastError = lastError_;
    snapshot.quality = quality_.Tier();
    snapshot.renderScale = quality_.RenderScale();
    snapshot.game = application_.StatusJson();
    if (jobs_ != nullptr) {
        snapshot.workers = jobs_->WorkerCount();
        snapshot.jobs = jobs_->CompletedJobs();
    }
    if (device_ != nullptr) {
        const rhi::DeviceInfo& info = device_->Info();
        snapshot.gpuTiming = info.gpuTiming;
        snapshot.gpuBytes = device_->ResourceBytes();
        snapshot.gpuErrors += device_->ErrorCount();
        snapshot.pipelines = pipelines_;
        snapshot.pipelinesPending = renderer_ != nullptr ? device_->PendingPipelines() : 0;
        snapshot.adapter = info.vendor + " " + info.architecture;
        if (device_->ErrorCount() > 0) {
            snapshot.lastError = Describe(device_->LastError());
        }
    }
    return snapshot;
}

} // namespace frontier
