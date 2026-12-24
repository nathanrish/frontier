#pragma once

#include "frontier/core/error.h"
#include "frontier/core/log.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace frontier {

/// Settings fixed at startup. Native reads them from argv; the browser reads the URL query string.
struct RuntimeConfig {
    LogLevel logLevel{LogLevel::Info};
    double fixedHz{60.0};
    double maxFrameDeltaSeconds{0.1};
    std::uint32_t workers{4};     ///< Upper bound on job workers; 0 runs jobs inline.
    std::uint64_t maxFrames{0};   ///< Stop after this many frames; 0 runs until closed.
    std::string quality{"auto"};  ///< auto, low, medium, high or ultra.
    std::string camera{"follow"}; ///< follow, or fly for a free camera.
    std::string weather{"auto"};  ///< auto, clear, cloudy, rain, storm or fog.
    double startHour{8.5};        ///< Time of day at the start, 0 to 24.
    double dayMinutes{24.0};      ///< Real minutes per game day; 0 stops the clock.
    bool freshStart{false};       ///< Ignore any saved game.
    bool figures{false};          ///< Draw people as plain jointed figures, to test skeletons.
};

/// Parses `key=value` arguments (a leading `--` is allowed). Keys: log, fixed-hz, max-delta,
/// workers, frames, quality, camera, weather, hour, day-minutes, fresh, figures. Unknown keys and
/// malformed values are errors, not silently ignored.
[[nodiscard]] Result<RuntimeConfig> ParseConfig(std::span<const std::string_view> arguments);

} // namespace frontier
