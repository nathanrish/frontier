#pragma once

#include "frontier/core/error.h"
#include "frontier/gameplay/player.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace frontier {

/// Everything needed to carry on later. The world itself is generated, so it is not saved.
struct SaveData {
    std::uint32_t day{0};
    double hour{8.5};
    std::uint32_t weather{0};
    std::uint32_t stage{0};
    std::uint32_t mail{0};
    std::uint32_t fate{0};
    std::uint32_t letters{0};
    std::uint32_t tully{0};
    std::uint32_t vane{0};
    bool mounted{false};
    Motion player;
    Motion horse;
};

/// Text form, one `key=value` per line, starting with a version line.
[[nodiscard]] std::string Encode(const SaveData& data);
/// Treats the text as untrusted: anything missing, repeated, unknown or out of range is an error.
[[nodiscard]] Result<SaveData> Decode(std::string_view text);

} // namespace frontier
