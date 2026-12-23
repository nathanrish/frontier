#include "frontier/core/config.h"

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
        } else {
            return std::unexpected(Invalid(original, "unknown setting"));
        }
    }
    return config;
}

} // namespace frontier
