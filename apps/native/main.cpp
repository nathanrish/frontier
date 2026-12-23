// Native entry point. Runs the same engine core without rendering (ADR-017).
#include "frontier/gameplay/game.h"
#include "frontier/graphics/null_device.h"
#include "frontier/native/headless_platform.h"
#include "frontier/runtime/engine.h"

#include <chrono>
#include <cstdio>
#include <memory>
#include <string_view>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    const std::vector<std::string_view> arguments(argv + (argc > 0 ? 1 : 0), argv + argc);
    auto config = frontier::ParseConfig(arguments);
    if (!config) {
        std::fprintf(stderr, "%s\n", frontier::Describe(config.error()).c_str());
        return 2;
    }
    if (config->maxFrames == 0) {
        config->maxFrames = 120;
    }

    frontier::Logger logger(config->logLevel);
    logger.AddSink([](const frontier::LogRecord& record) {
        std::fprintf(stderr, "%s\n", frontier::Format(record).c_str());
    });
    frontier::HeadlessPlatform platform;
    frontier::Game game(*config, logger);
    frontier::Engine engine(*config, platform, game, logger,
                            [] { return std::make_unique<frontier::rhi::NullDevice>(); });
    if (!engine.Start()) {
        return 1;
    }
    while (engine.Tick()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    std::printf("%s\n", frontier::ToJson(engine.Snapshot()).c_str());
    return engine.State() == frontier::EngineState::Stopped ? 0 : 1;
}
