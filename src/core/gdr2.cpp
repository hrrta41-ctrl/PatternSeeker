#include "core/gdr2.hpp"

#include <algorithm>
#include <bit>
#include <limits>

namespace patternseeker::gdr2 {
namespace {

class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : m_bytes(bytes) {}

    std::size_t position() const {
        return m_position;
    }

    std::size_t remaining() const {
        return m_bytes.size() - m_position;
    }

    bool readByte(std::uint8_t& value) {
        if (m_position >= m_bytes.size()) {
            return false;
        }
        value = m_bytes[m_position++];
        return true;
    }

    bool readVarint(std::uint64_t& value) {
        value = 0;
        for (int i = 0; i < 10; ++i) {
            std::uint8_t byte = 0;
            if (!readByte(byte)) {
                return false;
            }
            if (i == 9 && (byte & 0xfe) != 0) {
                return false;
            }
            value |= static_cast<std::uint64_t>(byte & 0x7f) << (i * 7);
            if ((byte & 0x80) == 0) {
                return true;
            }
        }
        return false;
    }

    bool readCount(std::uint64_t& value) {
        if (!readVarint(value)) {
            return false;
        }
        // Every counted item is at least one byte. This also refuses absurd
        // allocations from a damaged file before reserve().
        return value <= remaining();
    }

    bool readString(std::string& value) {
        std::uint64_t length = 0;
        if (!readVarint(length) || length > remaining()) {
            return false;
        }
        value.assign(
            reinterpret_cast<const char*>(m_bytes.data() + m_position),
            static_cast<std::size_t>(length)
        );
        m_position += static_cast<std::size_t>(length);
        return true;
    }

    bool readBool(bool& value) {
        std::uint64_t encoded = 0;
        if (!readVarint(encoded) || encoded > 1) {
            return false;
        }
        value = encoded != 0;
        return true;
    }

    bool readFloat(float& value) {
        if (remaining() < 4) {
            return false;
        }
        const auto bits = readBigEndian<std::uint32_t>(4);
        value = std::bit_cast<float>(bits);
        return true;
    }

    bool readDouble(double& value) {
        if (remaining() < 8) {
            return false;
        }
        const auto bits = readBigEndian<std::uint64_t>(8);
        value = std::bit_cast<double>(bits);
        return true;
    }

    bool skip(std::uint64_t count) {
        if (count > remaining()) {
            return false;
        }
        m_position += static_cast<std::size_t>(count);
        return true;
    }

    std::span<const std::uint8_t> take(std::size_t count) {
        const auto result = m_bytes.subspan(m_position, count);
        m_position += count;
        return result;
    }

private:
    template <typename T>
    T readBigEndian(std::size_t count) {
        T value = 0;
        for (std::size_t i = 0; i < count; ++i) {
            value = static_cast<T>((value << 8) | m_bytes[m_position + i]);
        }
        m_position += count;
        return value;
    }

    std::span<const std::uint8_t> m_bytes;
    std::size_t m_position = 0;
};

ParseResult failAt(const Reader& reader, std::string message) {
    return {
        .replay = std::nullopt,
        .error = "byte " + std::to_string(reader.position()) + ": " + std::move(message),
    };
}

ParseResult parseImpl(std::span<const std::uint8_t> bytes) {
    Reader reader(bytes);
    Replay replay;

    if (reader.remaining() < 3) {
        return failAt(reader, "file is too short");
    }
    const auto magic = reader.take(3);
    if (magic[0] != 'G' || magic[1] != 'D' || magic[2] != 'R') {
        return failAt(reader, "invalid magic (expected GDR)");
    }

    std::uint64_t version = 0;
    if (!reader.readVarint(version) || version != 2) {
        return failAt(reader, "unsupported GDR version (this reader supports version 2)");
    }
    replay.formatVersion = 2;

    std::uint64_t ignored = 0;
    if (!reader.readString(replay.inputTag)) {
        return failAt(reader, "could not read input tag");
    }
    if (!reader.readString(replay.author) || !reader.readString(replay.description)) {
        return failAt(reader, "could not read replay text");
    }
    if (!reader.readFloat(replay.duration)) {
        return failAt(reader, "could not read duration");
    }
    if (!reader.readVarint(ignored) || ignored > std::numeric_limits<std::uint32_t>::max()) {
        return failAt(reader, "could not read game version");
    }
    replay.gameVersion = static_cast<std::uint32_t>(ignored);
    if (!reader.readDouble(replay.frameRate)) {
        return failAt(reader, "could not read frame rate");
    }
    if (!reader.readVarint(ignored) || ignored > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return failAt(reader, "could not read RNG seed");
    }
    replay.seed = static_cast<std::int64_t>(ignored);
    if (!reader.readVarint(ignored) || ignored > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
        return failAt(reader, "could not read coin count");
    }
    replay.coins = static_cast<int>(ignored);
    if (!reader.readBool(replay.lowDetailMode) || !reader.readBool(replay.platformer)) {
        return failAt(reader, "could not read replay flags");
    }
    if (!reader.readString(replay.botName) || !reader.readVarint(ignored) || ignored > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
        return failAt(reader, "could not read bot information");
    }
    replay.botVersion = static_cast<int>(ignored);
    if (!reader.readVarint(ignored) || ignored > std::numeric_limits<std::uint32_t>::max()) {
        return failAt(reader, "could not read level ID");
    }
    replay.levelId = static_cast<std::uint32_t>(ignored);
    if (!reader.readString(replay.levelName)) {
        return failAt(reader, "could not read level name");
    }

    // The extension block is currently unused by the macros we read. Keep the
    // boundary so files from other bots can still be skipped safely.
    std::uint64_t extensionSize = 0;
    if (!reader.readVarint(extensionSize) || !reader.skip(extensionSize)) {
        return failAt(reader, "could not read replay extension");
    }

    std::uint64_t deathCount = 0;
    if (!reader.readCount(deathCount)) {
        return failAt(reader, "could not read death count");
    }
    replay.deathFrames.reserve(static_cast<std::size_t>(deathCount));
    std::uint64_t deathFrame = 0;
    for (std::uint64_t i = 0; i < deathCount; ++i) {
        std::uint64_t delta = 0;
        if (!reader.readVarint(delta) || delta > std::numeric_limits<std::uint64_t>::max() - deathFrame) {
            return failAt(reader, "invalid death frame delta");
        }
        deathFrame += delta;
        replay.deathFrames.push_back(deathFrame);
    }

    std::uint64_t inputCount = 0;
    std::uint64_t player1Count = 0;
    if (!reader.readCount(inputCount) || !reader.readVarint(player1Count) || player1Count > inputCount) {
        return failAt(reader, "invalid input count");
    }
    replay.inputs.reserve(static_cast<std::size_t>(inputCount));

    std::uint64_t previousFrame = 0;
    for (std::uint64_t i = 0; i < inputCount; ++i) {
        std::uint64_t packed = 0;
        if (!reader.readVarint(packed)) {
            return failAt(reader, "could not read input");
        }
        if (!replay.inputTag.empty()) {
            std::uint64_t inputExtensionSize = 0;
            if (!reader.readVarint(inputExtensionSize) || !reader.skip(inputExtensionSize)) {
                return failAt(reader, "could not read per-input extension");
            }
        }

        std::uint64_t delta = 0;
        Input input;
        if (replay.platformer) {
            delta = packed >> 3;
            input.button = static_cast<std::uint8_t>((packed >> 1) & 3);
        } else {
            delta = packed >> 1;
            input.button = 1;
        }
        if (delta > std::numeric_limits<std::uint64_t>::max() - previousFrame) {
            return failAt(reader, "input frame overflow");
        }
        previousFrame += delta;
        input.frame = previousFrame;
        input.down = (packed & 1) != 0;
        input.player2 = i >= player1Count;
        replay.inputs.push_back(input);

        // Player 2 inputs have their own zero-based delta stream.
        if (i + 1 == player1Count) {
            previousFrame = 0;
        }
    }

    if (reader.remaining() != 0) {
        return failAt(reader, "unexpected trailing data");
    }
    if (replay.frameRate <= 0.0) {
        return failAt(reader, "frame rate must be positive");
    }

    // Player 1 entries are stored before player 2 entries. Restore one
    // chronological stream while preserving the order of same-frame inputs.
    std::stable_sort(replay.inputs.begin(), replay.inputs.end(), [](const Input& left, const Input& right) {
        return left.frame < right.frame;
    });

    return {.replay = std::move(replay), .error = {}};
}

} // namespace

ParseResult parse(std::span<const std::uint8_t> bytes) {
    try {
        return parseImpl(bytes);
    } catch (const std::exception& error) {
        return {.replay = std::nullopt, .error = std::string("parser exception: ") + error.what()};
    }
}

} // namespace patternseeker::gdr2
