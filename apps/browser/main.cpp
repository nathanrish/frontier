// Browser entry point. Composes the engine with the browser platform and the WebGPU device.
#include "frontier/browser/browser_platform.h"
#include "frontier/gameplay/game.h"
#include "frontier/runtime/engine.h"
#include "frontier/webgpu/webgpu_device.h"

#include <emscripten/console.h>
#include <emscripten/emscripten.h>
#include <emscripten/threading.h>

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr const char* kCanvas = "#frontier-canvas";

struct App {
    explicit App(const frontier::RuntimeConfig& config)
        : logger(config.logLevel), platform(kCanvas), game(config, logger),
          engine(config, platform, game, logger,
                 [this] { return frontier::rhi::CreateWebGpuDevice(logger, kCanvas); }) {
        logger.AddSink([](const frontier::LogRecord& record) {
            const std::string line = frontier::Format(record);
            if (record.level >= frontier::LogLevel::Error) {
                emscripten_console_error(line.c_str());
            } else if (record.level == frontier::LogLevel::Warn) {
                emscripten_console_warn(line.c_str());
            } else {
                emscripten_console_log(line.c_str());
            }
        });
        platform.SetVisibilityListener([this](bool visible) { engine.SetVisible(visible); });
    }

    frontier::Logger logger;
    frontier::BrowserPlatform platform;
    frontier::Game game;
    frontier::Engine engine;
};

// The browser owns the loop and calls back in, so the application needs static storage.
std::unique_ptr<App> g_app;
std::string g_startupError;

} // namespace

extern "C" {

/// Returns a JSON snapshot. The pointer stays valid until the next call.
EMSCRIPTEN_KEEPALIVE const char* frontier_telemetry() {
    static std::string json;
    frontier::TelemetrySnapshot snapshot;
    if (g_app != nullptr) {
        snapshot = g_app->engine.Snapshot();
    } else {
        snapshot.state = frontier::EngineState::Failed;
        snapshot.lastError = g_startupError;
    }
    json = frontier::ToJson(snapshot);
    return json.c_str();
}

/// Diagnostic hook: destroys the GPU device, so that recovery can be tested.
EMSCRIPTEN_KEEPALIVE void frontier_simulate_device_loss() {
    if (g_app != nullptr && g_app->engine.Device() != nullptr) {
        g_app->engine.Device()->SimulateLoss();
    }
}

/// Diagnostic hook: places the free camera (camera=fly). Heights are above the ground.
EMSCRIPTEN_KEEPALIVE void frontier_set_camera(float x, float y, float z, float yaw, float pitch) {
    if (g_app != nullptr) {
        g_app->game.PlaceCamera({x, y, z}, yaw, pitch);
    }
}

} // extern "C"

int main(int argc, char** argv) {
    const std::vector<std::string_view> arguments(argv + std::min(argc, 1), argv + argc);
    auto config = frontier::ParseConfig(arguments);
    if (!config) {
        g_startupError = frontier::Describe(config.error());
        emscripten_console_error(g_startupError.c_str());
        return 1;
    }
#if defined(__EMSCRIPTEN_PTHREADS__)
    // Never ask for more workers than the pool pre-warmed at load (PTHREAD_POOL_SIZE): starting
    // another would need the main thread to return to the event loop first.
    const auto pool = static_cast<std::uint32_t>(std::min(4, emscripten_num_logical_cores()));
    config->workers = std::min(config->workers, pool);
#else
    config->workers = 0;
#endif

    g_app = std::make_unique<App>(*config);
    if (!g_app->engine.Start()) {
        return 1;
    }
    emscripten_set_main_loop(
        [] {
            if (!g_app->engine.Tick()) {
                emscripten_cancel_main_loop();
            }
        },
        0, false);
    return 0;
}
