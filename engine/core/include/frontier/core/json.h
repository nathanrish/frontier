#pragma once

#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <type_traits>

namespace frontier {

/// Writes one flat JSON object. Values that are not finite become 0.
class JsonObject {
public:
    void Text(std::string_view key, std::string_view value) {
        Key(key);
        out_.push_back('"');
        for (const char c : value) {
            const auto byte = static_cast<unsigned char>(c);
            if (c == '"' || c == '\\') {
                out_.push_back('\\');
                out_.push_back(c);
            } else if (byte < 0x20U) {
                char buffer[8];
                std::snprintf(buffer, sizeof buffer, "\\u%04x", static_cast<unsigned>(byte));
                out_.append(buffer);
            } else {
                out_.push_back(c);
            }
        }
        out_.push_back('"');
    }

    void Number(std::string_view key, double value) {
        Key(key);
        char buffer[40];
        std::snprintf(buffer, sizeof buffer, "%.4f", std::isfinite(value) ? value : 0.0);
        out_.append(buffer);
    }

    template <typename T>
        requires(std::is_integral_v<T> && !std::is_same_v<T, bool>)
    void Integer(std::string_view key, T value) {
        Key(key);
        out_.append(std::to_string(value));
    }

    void Boolean(std::string_view key, bool value) { Raw(key, value ? "true" : "false"); }

    void Raw(std::string_view key, std::string_view json) {
        Key(key);
        out_.append(json);
    }

    [[nodiscard]] std::string Finish() { return out_ + "}"; }

private:
    void Key(std::string_view key) {
        if (out_.size() > 1) {
            out_.push_back(',');
        }
        out_.append("\"").append(key).append("\":");
    }

    std::string out_{"{"};
};

} // namespace frontier
