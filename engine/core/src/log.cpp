#include "frontier/core/log.h"

#include <utility>

namespace frontier {

std::string_view ToString(LogLevel level) noexcept {
    switch (level) {
    case LogLevel::Trace: return "trace";
    case LogLevel::Debug: return "debug";
    case LogLevel::Info: return "info";
    case LogLevel::Warn: return "warn";
    case LogLevel::Error: return "error";
    case LogLevel::Off: return "off";
    }
    return "unknown";
}

std::string Format(const LogRecord& record) {
    std::string line;
    line.append("[").append(ToString(record.level)).append("] [");
    line.append(record.subsystem).append("] ").append(record.message);
    for (const LogField& field : record.fields) {
        line.append(" ").append(field.key).append("=");
        const bool quote = field.value.empty() || field.value.find(' ') != std::string::npos;
        if (quote) {
            line.append("\"").append(field.value).append("\"");
        } else {
            line.append(field.value);
        }
    }
    return line;
}

void Logger::AddSink(Sink sink) {
    const std::scoped_lock lock(mutex_);
    sinks_.push_back(std::move(sink));
}

void Logger::SetMinimumLevel(LogLevel level) {
    const std::scoped_lock lock(mutex_);
    minimum_ = level;
}

void Logger::Write(LogLevel level, std::string_view subsystem, std::string_view message,
                   std::initializer_list<LogField> fields) {
    const std::scoped_lock lock(mutex_);
    if (level < minimum_ || level == LogLevel::Off) {
        return;
    }
    const LogRecord record{level, std::string(subsystem), std::string(message), fields};
    for (const Sink& sink : sinks_) {
        sink(record);
    }
}

} // namespace frontier
