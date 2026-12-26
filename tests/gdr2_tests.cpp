#include "core/gdr2.hpp"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

using patternseeker::gdr2::Replay;

namespace {

std::vector<std::uint8_t> readFile(const char* path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error(std::string("could not open ") + path);
    }
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

} // namespace

int main(int argc, char** argv) {
    try {
        const char* fixture = argc > 1 ? argv[1] : "tests/fixtures/test-iii.gdr2";
        auto bytes = readFile(fixture);

        auto parsed = patternseeker::gdr2::parse(bytes);
        require(parsed.replay.has_value(), "fixture should parse");
        const Replay& replay = *parsed.replay;

        require(replay.formatVersion == 2, "format version");
        require(replay.inputTag.empty(), "unexpected input tag");
        require(replay.gameVersion == 22081, "game version");
        require(replay.frameRate == 240.0, "frame rate");
        require(replay.botName == "MEGA", "bot name");
        require(replay.levelId == 152057413, "level id");
        require(replay.levelName == "test iii", "level name");
        require(replay.deathFrames.empty(), "death frames");
        require(replay.inputs.size() == 212, "input count");
        require(replay.inputs.front().frame == 139, "first frame");
        require(replay.inputs.front().button == 1, "non-platformer button");
        require(replay.inputs.front().down, "first event is a press");
        require(replay.inputs.back().frame == 7497, "last frame");
        require(std::none_of(replay.inputs.begin(), replay.inputs.end(), [](const auto& input) {
            return input.player2;
        }), "fixture should contain only player 1 inputs");
        for (std::size_t i = 1; i < replay.inputs.size(); ++i) {
            require(replay.inputs[i - 1].frame <= replay.inputs[i].frame, "inputs should be sorted");
        }

        auto wrongMagic = bytes;
        wrongMagic[0] = 'X';
        require(!patternseeker::gdr2::parse(wrongMagic).replay.has_value(), "bad magic should fail");

        auto truncated = bytes;
        truncated.resize(truncated.size() - 1);
        require(!patternseeker::gdr2::parse(truncated).replay.has_value(), "truncated file should fail");

        auto wrongVersion = bytes;
        wrongVersion[3] = 1;
        require(!patternseeker::gdr2::parse(wrongVersion).replay.has_value(), "v1 should be rejected");

        std::cout << "ok: " << replay.levelName << " (" << replay.levelId << "), "
                  << replay.inputs.size() << " inputs, "
                  << replay.botName << " v" << replay.botVersion << ", "
                  << replay.frameRate << " fps, game " << replay.gameVersion << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
