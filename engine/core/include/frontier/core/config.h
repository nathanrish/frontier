#pragma once

#include "frontier/core/error.h"
#include "frontier/core/log.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace frontier {

/// Settings fixed at startup. Native reads them from argv; the browser reads the URL query string.
struct RuntimeConfig {
    LogLevel logLevel{LogLevel::Info};
    double fixedHz{60.0};
    double maxFrameDeltaSeconds{0.1};
    std::uint32_t workers{4};   ///< Upper bound on job workers; 0 runs jobs inline.
    std::uint64_t maxFrames{0}; ///< Stop after this many frames; 0 runs until closed.
};

/// Parses `key=value` arguments (a leading `--` is allowed). Keys: log, fixed-hz, max-delta,
/// workers, frames. Unknown keys and malformed values are errors, not silently ignored.
[[nodiscard]] Result<RuntimeConfig> ParseConfig(std::span<const std::string_view> arguments);

} // namespace frontier
