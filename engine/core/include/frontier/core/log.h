#pragma once

#include <cstdint>
#include <functional>
#include <initializer_list>
#include <mutex>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace frontier {

enum class LogLevel : std::uint8_t { Trace, Debug, Info, Warn, Error, Off };

[[nodiscard]] std::string_view ToString(LogLevel level) noexcept;

/// One key/value pair attached to a log record.
struct LogField {
    std::string key;
    std::string value;

    LogField(std::string_view k, std::string_view v) : key(k), value(v) {}
    LogField(std::string_view k, const char* v) : key(k), value(v) {}
    LogField(std::string_view k, bool v) : key(k), value(v ? "true" : "false") {}
    template <typename T>
        requires(std::is_arithmetic_v<T> && !std::is_same_v<T, bool>)
    LogField(std::string_view k, T v) : key(k), value(std::to_string(v)) {}
};

struct LogRecord {
    LogLevel level{LogLevel::Info};
    std::string subsystem;
    std::string message;
    std::vector<LogField> fields;
};

/// Renders a record as `[level] [subsystem] message key=value ...`.
[[nodiscard]] std::string Format(const LogRecord& record);

/// Structured logger. Thread-safe: sinks run under the logger's lock, one record at a time, and
/// must not log themselves.
class Logger {
public:
    using Sink = std::function<void(const LogRecord&)>;

    explicit Logger(LogLevel minimum = LogLevel::Info) : minimum_(minimum) {}

    void AddSink(Sink sink);
    void SetMinimumLevel(LogLevel level);

    void Write(LogLevel level, std::string_view subsystem, std::string_view message,
               std::initializer_list<LogField> fields = {});

private:
    std::mutex mutex_;
    std::vector<Sink> sinks_;
    LogLevel minimum_;
};

} // namespace frontier
