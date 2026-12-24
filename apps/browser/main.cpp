// Browser entry point. Composes the engine with the browser platform and the WebGPU device.
#include "frontier/browser/browser_platform.h"
#include "frontier/gameplay/game.h"
#include "frontier/runtime/engine.h"
#include "frontier/webgpu/webgpu_device.h"

#include <emscripten/console.h>
#include <emscripten/emscripten.h>
#include <emscripten/threading.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <span>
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
        platform.SetPointerLock(config.camera != "fly");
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

/// Diagnostic hook: puts the player on the ground at a place.
EMSCRIPTEN_KEEPALIVE void frontier_set_player(float x, float z) {
    if (g_app != nullptr) {
        g_app->game.PlacePlayer(x, z);
    }
}

/// Game state for the page as JSON. The pointer stays valid until the next call.
EMSCRIPTEN_KEEPALIVE const char* frontier_status() {
    static std::string json;
    json = g_app != nullptr ? g_app->game.StatusJson() : "{}";
    return json.c_str();
}

/// Sound levels and counters, in the order of SoundState. Valid until the next call.
EMSCRIPTEN_KEEPALIVE const float* frontier_sound() {
    static frontier::SoundState sound;
    if (g_app != nullptr) {
        sound = g_app->game.Sound();
    }
    return &sound.wind;
}

/// The current game as text, or an empty string. Valid until the next call.
EMSCRIPTEN_KEEPALIVE const char* frontier_save() {
    static std::string text;
    text = g_app != nullptr ? g_app->game.Save() : std::string();
    return text.c_str();
}

/// Continues from text that frontier_save returned earlier. Returns false when it is not valid.
EMSCRIPTEN_KEEPALIVE bool frontier_restore(const char* text) {
    if (g_app == nullptr || text == nullptr) {
        return false;
    }
    const auto restored = g_app->game.Restore(text);
    if (!restored) {
        g_app->logger.Write(frontier::LogLevel::Warn, "save", "saved game ignored",
                            {{"reason", frontier::Describe(restored.error())}});
    }
    return restored.has_value();
}

/// Models packed by tools/pack_assets.py. Returns false when they are not valid.
EMSCRIPTEN_KEEPALIVE bool frontier_set_models(const std::byte* data, std::size_t size) {
    return g_app != nullptr && g_app->game.SetModels(std::span(data, size)).has_value();
}

/// People packed by tools/pack_people.py. Returns false when they are not valid.
EMSCRIPTEN_KEEPALIVE bool frontier_set_people(const std::byte* data, std::size_t size) {
    return g_app != nullptr && g_app->game.SetPeople(std::span(data, size)).has_value();
}

/// The player's own body from tools/pack_player.py: its shapes, and each thing it wears by its
/// PlayerBody::Slot. No bytes take that slot's piece off.
EMSCRIPTEN_KEEPALIVE bool frontier_set_player_body(const std::byte* data, std::size_t size) {
    return g_app != nullptr && g_app->game.SetPlayerBody(std::span(data, size)).has_value();
}

EMSCRIPTEN_KEEPALIVE bool frontier_dress_player(std::uint32_t slot, const std::byte* data,
                                                std::size_t size) {
    return g_app != nullptr && slot < frontier::PlayerBody::kSlots &&
           g_app->game
               .DressPlayer(static_cast<frontier::PlayerBody::Slot>(slot), std::span(data, size))
               .has_value();
}

/// Numbers in the order of PlayerShape. Also shows what was put on or taken off before.
EMSCRIPTEN_KEEPALIVE void frontier_shape_player(const float* numbers, std::size_t count) {
    if (g_app != nullptr) {
        g_app->game.ShapePlayer(frontier::PlayerShape::From(std::span(numbers, count)));
    }
}

/// Shows the player from the front. Returns false when this is no moment for it.
EMSCRIPTEN_KEEPALIVE bool frontier_portrait(float turn, float close, float aside) {
    return g_app != nullptr && g_app->game.ShowPortrait(frontier::Game::Portrait{
                                   .turn = turn, .close = close, .aside = aside});
}

EMSCRIPTEN_KEEPALIVE void frontier_end_portrait() {
    if (g_app != nullptr) {
        g_app->game.ShowPortrait(std::nullopt);
    }
}

/// The horse from tools/shape_horse.py. Returns false when it is not valid.
EMSCRIPTEN_KEEPALIVE bool frontier_set_horse(const std::byte* data, std::size_t size) {
    return g_app != nullptr && g_app->game.SetHorse(std::span(data, size)).has_value();
}

EMSCRIPTEN_KEEPALIVE bool frontier_has_scans() {
    const frontier::Renderer* renderer = g_app != nullptr ? g_app->engine.GetRenderer() : nullptr;
    return renderer != nullptr && renderer->ScansReady();
}

/// True while there is a renderer that still needs the scanned images, also after device loss.
EMSCRIPTEN_KEEPALIVE bool frontier_wants_scans() {
    return g_app != nullptr && g_app->engine.GetRenderer() != nullptr && !frontier_has_scans();
}

/// One layer of scanned images as two mip chains. See Renderer::SetScan.
EMSCRIPTEN_KEEPALIVE bool frontier_set_scan(std::uint32_t layer, const std::byte* color,
                                            const std::byte* detail) {
    frontier::Renderer* renderer = g_app != nullptr ? g_app->engine.GetRenderer() : nullptr;
    if (renderer == nullptr) {
        return false;
    }
    const auto done = renderer->SetScan(
        layer, std::span(color, frontier::MipChainBytes(frontier::kScanColorSize)),
        std::span(detail, frontier::MipChainBytes(frontier::kScanDetailSize)));
    if (!done) {
        g_app->logger.Write(frontier::LogLevel::Warn, "graphics", "scan upload failed",
                            {{"reason", frontier::Describe(done.error())}});
    }
    return done.has_value();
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
