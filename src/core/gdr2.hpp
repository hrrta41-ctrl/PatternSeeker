#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Minimal reader for the geometry-dash replay format (GDR2).
// The format is documented at https://github.com/maxnut/GDReplayFormat.
namespace patternseeker::gdr2 {

struct Input {
    std::uint64_t frame = 0;
    std::uint8_t button = 0;
    bool player2 = false;
    bool down = false;
};

struct Replay {
    int formatVersion = 0;
    std::string inputTag;
    std::string author;
    std::string description;
    float duration = 0.0f;
    std::uint32_t gameVersion = 0;
    double frameRate = 0.0;
    std::int64_t seed = 0;
    int coins = 0;
    bool lowDetailMode = false;
    bool platformer = false;
    std::string botName;
    int botVersion = 0;
    std::uint32_t levelId = 0;
    std::string levelName;
    std::vector<std::uint64_t> deathFrames;
    std::vector<Input> inputs;
};

struct ParseResult {
    std::optional<Replay> replay;
    std::string error;
};

// Parse a complete GDR2 file. The input buffer is not retained.
ParseResult parse(std::span<const std::uint8_t> bytes);

} // namespace patternseeker::gdr2
