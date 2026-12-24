#include "frontier/core/config.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>

namespace frontier {

namespace {

// std::from_chars for double is not available in every supported standard library.
std::optional<double> ParseNumber(std::string_view text) {
    const std::string owned(text);
    char* end = nullptr;
    const double value = std::strtod(owned.c_str(), &end);
    if (owned.empty() || end != owned.c_str() + owned.size() || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

std::optional<LogLevel> ParseLevel(std::string_view text) {
    for (const LogLevel level : {LogLevel::Trace, LogLevel::Debug, LogLevel::Info, LogLevel::Warn,
                                 LogLevel::Error, LogLevel::Off}) {
        if (ToString(level) == text) {
            return level;
        }
    }
    return std::nullopt;
}

Error Invalid(std::string_view argument, std::string_view reason) {
    return {.code = ErrorCode::InvalidArgument,
            .subsystem = "config",
            .message = std::string(reason),
            .recoverability = Recoverability::Recoverable,
            .resource = std::string(argument),
            .context = {}};
}

struct Choice {
    std::string_view key;
    std::string RuntimeConfig::* target;
    std::span<const std::string_view> allowed;
};

constexpr std::array<std::string_view, 5> kQualities{"auto", "low", "medium", "high", "ultra"};
constexpr std::array<std::string_view, 2> kCameras{"follow", "fly"};
constexpr std::array<std::string_view, 9> kWeathers{"auto", "clear", "cloudy", "rain",    "storm",
                                                    "fog",  "heat",  "dust",   "blizzard"};
constexpr std::array<Choice, 3> kChoices{{{"quality", &RuntimeConfig::quality, kQualities},
                                          {"camera", &RuntimeConfig::camera, kCameras},
                                          {"weather", &RuntimeConfig::weather, kWeathers}}};

} // namespace

Result<RuntimeConfig> ParseConfig(std::span<const std::string_view> arguments) {
    RuntimeConfig config;
    for (const std::string_view original : arguments) {
        std::string_view argument = original;
        if (argument.starts_with("--")) {
            argument.remove_prefix(2);
        }
        const std::size_t split = argument.find('=');
        if (split == std::string_view::npos) {
            return std::unexpected(Invalid(original, "expected key=value"));
        }
        const std::string_view key = argument.substr(0, split);
        const std::string_view value = argument.substr(split + 1);

        if (key == "log") {
            const auto level = ParseLevel(value);
            if (!level) {
                return std::unexpected(Invalid(original, "unknown log level"));
            }
            config.logLevel = *level;
            continue;
        }

        const auto choice = std::ranges::find(kChoices, key, &Choice::key);
        if (choice != kChoices.end()) {
            if (std::ranges::find(choice->allowed, value) == choice->allowed.end()) {
                return std::unexpected(Invalid(original, "not one of the allowed values"));
            }
            config.*(choice->target) = value;
            continue;
        }

        const auto number = ParseNumber(value);
        const bool integral = number && *number >= 0.0 && std::floor(*number) == *number;
        if (key == "fixed-hz") {
            if (!number || *number < 1.0 || *number > 1000.0) {
                return std::unexpected(Invalid(original, "fixed-hz must be within 1 to 1000"));
            }
            config.fixedHz = *number;
        } else if (key == "max-delta") {
            if (!number || *number <= 0.0 || *number > 1.0) {
                return std::unexpected(Invalid(original, "max-delta must be within 0 to 1"));
            }
            config.maxFrameDeltaSeconds = *number;
        } else if (key == "workers") {
            if (!integral || *number > 64.0) {
                return std::unexpected(Invalid(original, "workers must be an integer up to 64"));
            }
            config.workers = static_cast<std::uint32_t>(*number);
        } else if (key == "frames") {
            if (!integral || *number > 1e12) {
                return std::unexpected(Invalid(original, "frames must be a whole number"));
            }
            config.maxFrames = static_cast<std::uint64_t>(*number);
        } else if (key == "hour") {
            if (!number || *number < 0.0 || *number >= 24.0) {
                return std::unexpected(Invalid(original, "hour must be within 0 to 24"));
            }
            config.startHour = *number;
        } else if (key == "day-minutes") {
            if (!number || *number < 0.0 || *number > 1440.0) {
                return std::unexpected(Invalid(original, "day-minutes must be within 0 to 1440"));
            }
            config.dayMinutes = *number;
        } else if (key == "fresh") {
            if (!integral || *number > 1.0) {
                return std::unexpected(Invalid(original, "fresh must be 0 or 1"));
            }
            config.freshStart = *number > 0.0;
        } else if (key == "figures") {
            if (!integral || *number > 1.0) {
                return std::unexpected(Invalid(original, "figures must be 0 or 1"));
            }
            config.figures = *number > 0.0;
        } else {
            return std::unexpected(Invalid(original, "unknown setting"));
        }
    }
    return config;
}

} // namespace frontier
