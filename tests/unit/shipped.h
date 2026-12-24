#pragma once

#include "frontier/gameplay/player_body.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

/// Files that ship with the game.
namespace frontier {

inline std::vector<std::byte> ShippedBytes(const std::string& name) {
    std::ifstream file(FRONTIER_ASSETS "/" + name, std::ios::binary);
    const std::vector<char> text{std::istreambuf_iterator<char>(file), {}};
    std::vector<std::byte> bytes(text.size());
    std::ranges::transform(text, bytes.begin(), [](char c) { return static_cast<std::byte>(c); });
    return bytes;
}

/// The player's body, dressed in one of the outfits.
inline PlayerBody ShippedPlayer(int outfit = 0) {
    auto body = PlayerBody::Parse(ShippedBytes("player/shape.bin"));
    EXPECT_TRUE(body.has_value());
    const std::string clothes = "player/outfit" + std::to_string(outfit) + ".bin";
    EXPECT_TRUE(body->Wear(PlayerBody::Slot::Outfit, ShippedBytes(clothes)).has_value());
    EXPECT_TRUE(
        body->Wear(PlayerBody::Slot::Face, ShippedBytes("player/face.bin")).has_value());
    return std::move(*body);
}

} // namespace frontier
