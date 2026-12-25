#include "frontier/gameplay/save.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace frontier {

namespace {

constexpr std::string_view kHeader = "frontier-save 5";
/// Older versions lack the last fields.
struct OldVersion {
    std::string_view header;
    std::size_t missing;
};
constexpr std::array kOldVersions{
    OldVersion{"frontier-save 4", 1}, OldVersion{"frontier-save 3", 3},
    OldVersion{"frontier-save 2", 4}, OldVersion{"frontier-save 1", 5}};

struct Field {
    std::string_view name;
    double low;
    double high;
    bool whole;
};
constexpr double kEdge = TerrainField::kHalfExtent;
constexpr std::array<Field, 18> kFields{{{"hour", 0.0, 24.0, false},
                                         {"weather", 0.0, 7.0, true},
                                         {"stage", 0.0, 21.0, true},
                                         {"mail", 0.0, 15.0, true},
                                         {"mounted", 0.0, 1.0, true},
                                         {"player.x", -kEdge, kEdge, false},
                                         {"player.y", -50.0, 1000.0, false},
                                         {"player.z", -kEdge, kEdge, false},
                                         {"player.yaw", -10.0, 10.0, false},
                                         {"horse.x", -kEdge, kEdge, false},
                                         {"horse.y", -50.0, 1000.0, false},
                                         {"horse.z", -kEdge, kEdge, false},
                                         {"horse.yaw", -10.0, 10.0, false},
                                         {"fate", 0.0, 3.0, true},
                                         {"day", 0.0, 100000.0, true},
                                         {"letters", 0.0, 3.0, true},
                                         {"tully", 0.0, 3.0, true},
                                         {"vane", 0.0, 3.0, true}}};
using Values = std::array<double, kFields.size()>;

std::unexpected<Error> Invalid(std::string message) {
    return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
                                 .subsystem = "save",
                                 .message = std::move(message),
                                 .recoverability = Recoverability::Recoverable,
                                 .resource = {},
                                 .context = {}});
}

} // namespace

std::string Encode(const SaveData& data) {
    const Values values{data.hour,
                        static_cast<double>(data.weather),
                        static_cast<double>(data.stage),
                        static_cast<double>(data.mail),
                        data.mounted ? 1.0 : 0.0,
                        data.player.position.x,
                        data.player.position.y,
                        data.player.position.z,
                        data.player.yaw,
                        data.horse.position.x,
                        data.horse.position.y,
                        data.horse.position.z,
                        data.horse.yaw,
                        static_cast<double>(data.fate),
                        static_cast<double>(data.day),
                        static_cast<double>(data.letters),
                        static_cast<double>(data.tully),
                        static_cast<double>(data.vane)};
    std::string text(kHeader);
    for (std::size_t i = 0; i < kFields.size(); ++i) {
        std::array<char, 32> number{};
        std::snprintf(number.data(), number.size(), "%.3f", values[i]);
        text.append("\n").append(kFields[i].name).append("=").append(number.data());
    }
    return text;
}

Result<SaveData> Decode(std::string_view text) {
    if (text.size() > 2048) {
        return Invalid("save is too large");
    }
    const auto takeLine = [&text] {
        const std::size_t end = text.find('\n');
        const std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        return line;
    };
    const std::string_view header = takeLine();
    std::size_t fields = kFields.size();
    if (header != kHeader) {
        const auto old = std::ranges::find(kOldVersions, header, &OldVersion::header);
        if (old == kOldVersions.end()) {
            return Invalid("not a save of a known version");
        }
        fields -= old->missing;
    }
    Values values{};
    for (std::size_t i = 0; i < fields; ++i) {
        const Field& field = kFields[i];
        const std::string_view line = takeLine();
        if (!line.starts_with(field.name) || line.substr(field.name.size(), 1) != "=") {
            return Invalid("expected " + std::string(field.name));
        }
        const std::string number(line.substr(field.name.size() + 1));
        char* end = nullptr;
        const double value = std::strtod(number.c_str(), &end);
        if (number.empty() || end != number.c_str() + number.size() || !std::isfinite(value) ||
            value < field.low || value > field.high ||
            (field.whole && value != std::floor(value))) {
            return Invalid(std::string(field.name) + " is out of range");
        }
        values[i] = value;
    }
    if (!text.empty()) {
        return Invalid("unexpected text after the last field");
    }
    const auto real = [&values](std::size_t i) { return static_cast<float>(values[i]); };
    SaveData data;
    data.hour = values[0];
    data.weather = static_cast<std::uint32_t>(values[1]);
    data.stage = static_cast<std::uint32_t>(values[2]);
    data.mail = static_cast<std::uint32_t>(values[3]);
    data.fate = static_cast<std::uint32_t>(values[13]);
    data.day = static_cast<std::uint32_t>(values[14]);
    data.letters = static_cast<std::uint32_t>(values[15]);
    data.tully = static_cast<std::uint32_t>(values[16]);
    data.vane = static_cast<std::uint32_t>(values[17]);
    data.mounted = values[4] > 0.5;
    data.player = {{real(5), real(6), real(7)}, real(8)};
    data.horse = {{real(9), real(10), real(11)}, real(12)};
    return data;
}

} // namespace frontier
