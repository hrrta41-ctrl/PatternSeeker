#include <Geode/Geode.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/ColorChannelSprite.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/Scrollbar.hpp>
#include <Geode/ui/SliderNode.hpp>
#include <Geode/utils/file.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <new>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace {

constexpr float kDefaultTrailThickness = 2.5f;
constexpr float kMinTrailThickness = 0.5f;
constexpr float kMaxTrailThickness = 10.0f;
constexpr float kDefaultTrailOpacity = 0.88f;
constexpr float kMinTrailOpacity = 0.0f;
constexpr float kMaxTrailOpacity = 1.0f;
constexpr int kMinDiedTailSamples = 1;
constexpr int kMaxDiedTailSamples = 600;
constexpr int kDefaultRenderPointBudget = 30000;
constexpr int kMinRenderPointBudget = 0;
constexpr int kMaxRenderPointBudget = 200000;
constexpr float kDisplaySimplifyTolerance = 0.6f;
constexpr float kMaxSegmentLength = 250.0f;

bool g_renderPaths = true;
bool g_renderCurrentTrail = true;
bool g_onlyShowOnDeath = false;
bool g_onlyShowInPracticeMode = false;
bool g_onlyShowInStartPos = false;
bool g_backupPaths = true;
bool g_recordPaths = true;
float g_trailThickness = kDefaultTrailThickness;
float g_trailOpacity = kDefaultTrailOpacity;

enum SampleState : std::uint8_t {
    SampleReleased = 0,
    SampleHolding = 1,
    SampleDied = 2,
};

ccColor3B g_releasedColor{57, 255, 20};
ccColor3B g_holdingColor{255, 210, 63};
ccColor3B g_diedColor{255, 64, 64};
ccColor3B g_currentColor{255, 255, 255};
int g_diedTailSamples = kMinDiedTailSamples;
int g_renderPointBudget = kDefaultRenderPointBudget;
std::uint32_t g_holdMaskP1 = 0;
std::uint32_t g_holdMaskP2 = 0;

bool recordedPathsAllowedByContext(GJBaseGameLayer const* layer) {
    if (!layer) {
        return false;
    }
    if (g_onlyShowInPracticeMode && !layer->m_isPracticeMode) {
        return false;
    }
    if (g_onlyShowInStartPos && !layer->m_startPosObject) {
        return false;
    }
    return true;
}

bool recordedPathsHiddenByOnlyDeath(
    bool attemptActive,
    bool waitingForRespawn,
    bool sawDeadWhileWaiting,
    PlayerObject* player
) {
    if (!g_onlyShowOnDeath) {
        return false;
    }
    // Hide during an attempt. Once a death has occurred, also hide as soon as
    // the respawned player is alive, before the new-attempt debounce finishes.
    // This covers platformer respawns that do not go through resetLevel.
    return attemptActive || (waitingForRespawn && sawDeadWhileWaiting && player &&
        !player->m_isDead);
}

struct DisplayPoint {
    CCPoint point;
    std::uint32_t sourceIndex = 0;
    std::uint8_t baseState = SampleReleased;
    bool startsNewRun = false;
};

struct DisplayPath {
    std::vector<DisplayPoint> points;
};

constexpr std::uint32_t kPathStoreVersion = 3;

struct RecordedPath {
    std::vector<CCPoint> p1;
    std::vector<CCPoint> p2;
    std::vector<std::uint8_t> p1States;
    std::vector<std::uint8_t> p2States;
    std::uint64_t samples = 0;
    bool completed = false;
    bool died = false;
    mutable DisplayPath displayP1;
    mutable DisplayPath displayP2;
    mutable bool displayReady = false;
};

struct LevelRecord {
    std::vector<RecordedPath> attempts;
};

// The key includes the level name and a hash of the level string, so paths
// cannot leak into a different level (or a changed local level).
std::unordered_map<std::string, LevelRecord> g_pathsByLevel;

ccColor3B stateBaseColor(std::uint8_t state) {
    if (state == SampleHolding) {
        return g_holdingColor;
    }
    if (state == SampleDied) {
        return g_diedColor;
    }
    return g_releasedColor;
}

ccColor4F colorWithOpacity(ccColor3B color) {
    const auto alpha = static_cast<GLubyte>(
        std::lround(std::clamp(g_trailOpacity, kMinTrailOpacity, kMaxTrailOpacity) * 255.0f)
    );
    return ccc4FFromccc4B(ccColor4B{color.r, color.g, color.b, alpha});
}

ccColor4F stateColor(std::uint8_t state) {
    return colorWithOpacity(stateBaseColor(state));
}

ccColor4F currentColor() {
    return colorWithOpacity(g_currentColor);
}

std::string makeLevelKey(GJGameLevel* level) {
    std::uint64_t hash = 14695981039346656037ull;
    const auto& levelString = level->m_levelString;
    for (std::size_t i = 0; i < levelString.size(); ++i) {
        const auto byte = static_cast<unsigned char>(levelString[i]);
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    return fmt::format("{}|{:016x}", level->m_levelName, hash);
}

bool isReasonableSegment(CCPoint from, CCPoint to) {
    const auto dx = to.x - from.x;
    const auto dy = to.y - from.y;
    return dx * dx + dy * dy <= kMaxSegmentLength * kMaxSegmentLength;
}

void drawPathSegment(CCDrawNode* node, CCPoint from, CCPoint to, ccColor4F color) {
    if (node && isReasonableSegment(from, to)) {
        node->drawSegment(from, to, g_trailThickness, color);
    }
}

std::uint8_t baseStateAt(std::vector<std::uint8_t> const& states, std::size_t index) {
    const auto state = index < states.size() ? states[index] : SampleReleased;
    return state == SampleHolding ? SampleHolding : SampleReleased;
}

void drawCurrentPolyline(CCDrawNode* node, std::vector<CCPoint> const& points) {
    for (std::size_t i = 1; i < points.size(); ++i) {
        drawPathSegment(node, points[i - 1], points[i], currentColor());
    }
}

bool hasDrawableSegment(std::vector<CCPoint> const& points) {
    for (std::size_t i = 1; i < points.size(); ++i) {
        if (isReasonableSegment(points[i - 1], points[i])) {
            return true;
        }
    }
    return false;
}

float squaredDistanceToSegment(CCPoint point, CCPoint from, CCPoint to) {
    const auto dx = to.x - from.x;
    const auto dy = to.y - from.y;
    const auto lengthSquared = dx * dx + dy * dy;
    if (lengthSquared <= 0.000001f) {
        const auto px = point.x - from.x;
        const auto py = point.y - from.y;
        return px * px + py * py;
    }
    const auto projection = ((point.x - from.x) * dx + (point.y - from.y) * dy) / lengthSquared;
    const auto clamped = std::clamp(projection, 0.0f, 1.0f);
    const auto nearestX = from.x + dx * clamped;
    const auto nearestY = from.y + dy * clamped;
    const auto px = point.x - nearestX;
    const auto py = point.y - nearestY;
    return px * px + py * py;
}

void simplifyRun(
    std::vector<CCPoint> const& points,
    std::size_t begin,
    std::size_t end,
    std::uint8_t baseState,
    std::vector<DisplayPoint>& out
) {
    if (begin >= end) {
        return;
    }
    const auto count = end - begin;
    if (count <= 2) {
        for (std::size_t i = begin; i < end; ++i) {
            out.push_back(DisplayPoint{points[i], static_cast<std::uint32_t>(i), baseState});
        }
        return;
    }

    std::vector<std::uint8_t> keep(count, 0);
    keep.front() = 1;
    keep.back() = 1;
    std::vector<std::pair<std::size_t, std::size_t>> stack;
    stack.emplace_back(begin, end - 1);
    const auto toleranceSquared = kDisplaySimplifyTolerance * kDisplaySimplifyTolerance;
    while (!stack.empty()) {
        const auto [fromIndex, toIndex] = stack.back();
        stack.pop_back();
        if (toIndex <= fromIndex + 1) {
            continue;
        }
        float worstDistance = -1.0f;
        std::size_t worstIndex = fromIndex;
        for (std::size_t i = fromIndex + 1; i < toIndex; ++i) {
            const auto distance = squaredDistanceToSegment(
                points[i],
                points[fromIndex],
                points[toIndex]
            );
            if (distance > worstDistance) {
                worstDistance = distance;
                worstIndex = i;
            }
        }
        if (worstDistance > toleranceSquared) {
            keep[worstIndex - begin] = 1;
            stack.emplace_back(fromIndex, worstIndex);
            stack.emplace_back(worstIndex, toIndex);
        }
    }

    for (std::size_t i = begin; i < end; ++i) {
        if (keep[i - begin]) {
            out.push_back(DisplayPoint{points[i], static_cast<std::uint32_t>(i), baseState});
        }
    }
}

DisplayPath buildDisplayPath(
    std::vector<CCPoint> const& points,
    std::vector<std::uint8_t> const& states
) {
    DisplayPath out;
    if (points.empty()) {
        return out;
    }
    out.points.reserve(points.size() / 4 + 2);
    std::size_t begin = 0;
    while (begin < points.size()) {
        const auto state = baseStateAt(states, begin);
        auto end = begin + 1;
        while (end < points.size() &&
               baseStateAt(states, end) == state &&
               isReasonableSegment(points[end - 1], points[end])) {
            ++end;
        }
        const auto outputStart = out.points.size();
        simplifyRun(points, begin, end, state, out.points);
        if (out.points.size() > outputStart && begin > 0 &&
            !isReasonableSegment(points[begin - 1], points[begin])) {
            out.points[outputStart].startsNewRun = true;
        }
        begin = end;
    }
    return out;
}

void ensureDisplayCache(RecordedPath const& attempt) {
    if (attempt.displayReady) {
        return;
    }
    attempt.displayP1 = buildDisplayPath(attempt.p1, attempt.p1States);
    attempt.displayP2 = buildDisplayPath(attempt.p2, attempt.p2States);
    attempt.displayReady = true;
}

std::uint8_t effectiveDisplayState(
    DisplayPoint const& point,
    std::size_t sampleCount,
    bool died
) {
    if (died && sampleCount > 0) {
        const auto tail = static_cast<std::size_t>(g_diedTailSamples);
        const auto start = sampleCount > tail ? sampleCount - tail : 0;
        if (point.sourceIndex >= start) {
            return SampleDied;
        }
    }
    return point.baseState == SampleHolding ? SampleHolding : SampleReleased;
}

void drawDisplayPath(
    CCDrawNode* node,
    DisplayPath const& path,
    std::size_t sampleCount,
    bool died
) {
    if (!node || path.points.empty()) {
        return;
    }
    for (std::size_t i = 1; i < path.points.size(); ++i) {
        if (!path.points[i].startsNewRun) {
            node->drawSegment(
                path.points[i - 1].point,
                path.points[i].point,
                g_trailThickness,
                stateColor(effectiveDisplayState(path.points[i], sampleCount, died))
            );
        }
    }
    if (path.points.size() >= 2) {
        node->drawDot(
            path.points.back().point,
            g_trailThickness * 1.6f,
            stateColor(effectiveDisplayState(path.points.back(), sampleCount, died))
        );
    }
}

void drawHistoryWithBudget(CCDrawNode* node, std::string const& levelKey) {
    if (!node) {
        return;
    }
    node->clear();
    const auto found = g_pathsByLevel.find(levelKey);
    if (found == g_pathsByLevel.end()) {
        return;
    }

    std::vector<RecordedPath const*> selected;
    std::size_t usedPoints = 0;
    for (auto it = found->second.attempts.rbegin(); it != found->second.attempts.rend(); ++it) {
        ensureDisplayCache(*it);
        const auto pointCount = it->displayP1.points.size() + it->displayP2.points.size();
        if (!selected.empty() && g_renderPointBudget > 0 &&
            usedPoints + pointCount > static_cast<std::size_t>(g_renderPointBudget)) {
            break;
        }
        selected.push_back(&*it);
        usedPoints += pointCount;
        if (g_renderPointBudget > 0 &&
            usedPoints >= static_cast<std::size_t>(g_renderPointBudget)) {
            break;
        }
    }

    // Draw selected attempts oldest-to-newest, so newer traces stay on top.
    for (auto it = selected.rbegin(); it != selected.rend(); ++it) {
        const auto& attempt = **it;
        drawDisplayPath(node, attempt.displayP1, attempt.p1.size(), attempt.died);
        drawDisplayPath(node, attempt.displayP2, attempt.p2.size(), attempt.died);
    }
}

template <class T>
void appendValue(std::vector<std::uint8_t>& out, T const& value) {
    auto const* bytes = reinterpret_cast<std::uint8_t const*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

void appendString(std::vector<std::uint8_t>& out, std::string_view value) {
    appendValue<std::uint32_t>(out, static_cast<std::uint32_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
}

void appendPoints(std::vector<std::uint8_t>& out, std::vector<CCPoint> const& points) {
    appendValue<std::uint32_t>(out, static_cast<std::uint32_t>(points.size()));
    for (auto const& point : points) {
        appendValue<float>(out, point.x);
        appendValue<float>(out, point.y);
    }
}

void appendStateBytes(
    std::vector<std::uint8_t>& out,
    std::vector<CCPoint> const& points,
    std::vector<std::uint8_t> const& states
) {
    for (std::size_t i = 0; i < points.size(); ++i) {
        out.push_back(i < states.size() ? states[i] : SampleReleased);
    }
}

class ByteCursor {
public:
    explicit ByteCursor(std::vector<std::uint8_t> const& data) : m_data(data) {}

    template <class T>
    bool read(T& value) {
        if (sizeof(T) > this->remaining()) {
            return false;
        }
        std::memcpy(&value, m_data.data() + m_position, sizeof(T));
        m_position += sizeof(T);
        return true;
    }

    bool readString(std::string& value) {
        std::uint32_t size = 0;
        if (!this->read(size) || size > this->remaining()) {
            return false;
        }
        value.assign(
            reinterpret_cast<char const*>(m_data.data() + m_position),
            static_cast<std::size_t>(size)
        );
        m_position += size;
        return true;
    }

    std::size_t remaining() const {
        return m_data.size() - m_position;
    }

    bool atEnd() const {
        return m_position == m_data.size();
    }

private:
    std::vector<std::uint8_t> const& m_data;
    std::size_t m_position = 0;
};

bool readPoints(ByteCursor& cursor, std::vector<CCPoint>& points) {
    std::uint32_t count = 0;
    if (!cursor.read(count) || static_cast<std::uint64_t>(count) * 8 > cursor.remaining()) {
        return false;
    }
    points.clear();
    points.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        float x = 0.0f;
        float y = 0.0f;
        if (!cursor.read(x) || !cursor.read(y)) {
            return false;
        }
        points.emplace_back(x, y);
    }
    return true;
}

bool readStateBytes(
    ByteCursor& cursor,
    std::vector<CCPoint> const& points,
    std::vector<std::uint8_t>& states
) {
    states.resize(points.size());
    for (auto& state : states) {
        std::uint8_t value = SampleReleased;
        if (!cursor.read(value)) {
            return false;
        }
        state = value <= SampleDied ? value : SampleReleased;
    }
    return true;
}

std::filesystem::path pathsFilePath() {
    return Mod::get()->getSaveDir() / "paths.bin";
}

bool writeStoreFileAtomically(
    std::filesystem::path const& path,
    std::vector<std::uint8_t> const& data
) {
    auto temporary = path;
    temporary += ".tmp";

    auto written = utils::file::writeBinary(temporary, data);
    if (written.isErr()) {
        std::error_code cleanupError;
        std::filesystem::remove(temporary, cleanupError);
        log::warn("[PatternSeeker] Could not write path store temporary file: {}", written.unwrapErr());
        return false;
    }

    std::error_code ec;
    const auto writtenSize = std::filesystem::file_size(temporary, ec);
    if (ec || writtenSize != static_cast<std::uintmax_t>(data.size())) {
        log::warn(
            "[PatternSeeker] Path store temporary file is incomplete (expected {} bytes).",
            data.size()
        );
        std::filesystem::remove(temporary, ec);
        return false;
    }

    // rename replaces the destination atomically on both POSIX (Android/macOS)
    // and Windows. Unlike Geode's writeBinarySafe, this does not fall back to
    // truncating the live store on Android.
    std::filesystem::rename(temporary, path, ec);
    if (ec) {
        log::warn("[PatternSeeker] Could not replace path store: {}", ec.message());
        std::filesystem::remove(temporary, ec);
        return false;
    }
    return true;
}

bool normalizeLegacyDeathStates(std::vector<std::uint8_t>& states) {
    std::uint8_t firstNormal = SampleReleased;
    for (const auto state : states) {
        if (state == SampleHolding || state == SampleReleased) {
            firstNormal = state;
            break;
        }
    }

    bool hadDied = false;
    std::uint8_t lastNormal = firstNormal;
    for (auto& state : states) {
        if (state == SampleDied) {
            hadDied = true;
            state = lastNormal;
        } else if (state == SampleHolding || state == SampleReleased) {
            lastNormal = state;
        } else {
            state = SampleReleased;
        }
    }
    return hadDied;
}

bool parsePathStore(
    std::vector<std::uint8_t> const& data,
    std::string const& sourceName,
    std::unordered_map<std::string, LevelRecord>& loaded,
    std::size_t& totalPaths
) {
    loaded.clear();
    totalPaths = 0;
    ByteCursor cursor(data);

    std::string magic;
    std::uint32_t version = 0;
    std::uint32_t levelCount = 0;
    if (!cursor.readString(magic) || magic != "PSEEKER" ||
        !cursor.read(version) || version < 1 || version > kPathStoreVersion ||
        !cursor.read(levelCount)) {
        log::warn(
            "[PatternSeeker] Saved path store {} has an unsupported or corrupt header; "
            "ignoring that copy.",
            sourceName
        );
        return false;
    }

    bool valid = true;
    for (std::uint32_t levelIndex = 0; levelIndex < levelCount && valid; ++levelIndex) {
        std::string key;
        std::uint32_t attemptCount = 0;
        if (!cursor.readString(key) || !cursor.read(attemptCount)) {
            valid = false;
            break;
        }

        LevelRecord record;
        for (std::uint32_t attemptIndex = 0; attemptIndex < attemptCount; ++attemptIndex) {
            RecordedPath attempt;
            std::uint8_t completed = 0;
            std::uint8_t died = 0;
            if (!cursor.read(attempt.samples) || !cursor.read(completed)) {
                valid = false;
                break;
            }
            if (version >= 3 && !cursor.read(died)) {
                valid = false;
                break;
            }
            if (!readPoints(cursor, attempt.p1) || !readPoints(cursor, attempt.p2)) {
                valid = false;
                break;
            }
            attempt.completed = completed != 0;
            attempt.died = died != 0;
            if (version >= 2) {
                if (!readStateBytes(cursor, attempt.p1, attempt.p1States) ||
                    !readStateBytes(cursor, attempt.p2, attempt.p2States)) {
                    valid = false;
                    break;
                }
                if (version == 2) {
                    const auto p1Died = normalizeLegacyDeathStates(attempt.p1States);
                    const auto p2Died = normalizeLegacyDeathStates(attempt.p2States);
                    attempt.died = p1Died || p2Died;
                }
            } else {
                attempt.p1States.assign(attempt.p1.size(), SampleReleased);
                attempt.p2States.assign(attempt.p2.size(), SampleReleased);
            }
            if (hasDrawableSegment(attempt.p1) || hasDrawableSegment(attempt.p2)) {
                ++totalPaths;
                record.attempts.push_back(std::move(attempt));
            }
        }
        if (!record.attempts.empty()) {
            loaded.emplace(std::move(key), std::move(record));
        }
    }

    if (!valid || !cursor.atEnd()) {
        log::warn(
            "[PatternSeeker] Saved path store {} is corrupt or incomplete; ignoring that copy.",
            sourceName
        );
        return false;
    }

    return true;
}

void loadPathsFromDisk() {
    g_pathsByLevel.clear();

    const auto primary = pathsFilePath();
    auto backup = primary;
    backup += ".bak";
    std::error_code ec;
    const bool primaryExists = std::filesystem::exists(primary, ec);
    const bool backupExists = std::filesystem::exists(backup, ec);
    if (!primaryExists && !backupExists) {
        log::info("[PatternSeeker] No saved paths yet ({}).", primary.string());
        return;
    }

    auto tryLoad = [&](std::filesystem::path const& path) -> bool {
        auto binary = utils::file::readBinary(path);
        if (binary.isErr()) {
            log::warn(
                "[PatternSeeker] Could not read saved paths from {}: {}",
                path.filename().string(),
                binary.unwrapErr()
            );
            return false;
        }
        auto data = std::move(binary).unwrap();
        std::unordered_map<std::string, LevelRecord> loaded;
        std::size_t totalPaths = 0;
        if (!parsePathStore(data, path.filename().string(), loaded, totalPaths)) {
            return false;
        }
        if (path == primary) {
            // Keep the backup current as soon as a valid primary is opened,
            // without waiting for another attempt to finish.
            if (g_backupPaths) {
                (void)writeStoreFileAtomically(backup, data);
            }
        } else if (path == backup) {
            if (writeStoreFileAtomically(primary, data)) {
                log::info("[PatternSeeker] Repaired the primary path store from backup.");
            }
        }
        g_pathsByLevel = std::move(loaded);
        log::info(
            "[PatternSeeker] Loaded {} saved path(s) across {} level(s) from {}.",
            totalPaths,
            g_pathsByLevel.size(),
            path.filename().string()
        );
        return true;
    };

    if (primaryExists && tryLoad(primary)) {
        return;
    }
    if (backupExists && tryLoad(backup)) {
        log::warn(
            "[PatternSeeker] Recovered saved paths from backup {}.",
            backup.filename().string()
        );
        return;
    }
    log::warn(
        "[PatternSeeker] No readable saved path store was found; starting with an empty "
        "in-memory store. The damaged files are left on disk."
    );
}

void savePathsToDisk() {
    try {
        constexpr std::size_t kHeaderSize = 4 + 7 + 4 + 4;
        std::size_t projectedSize = kHeaderSize;
        for (auto const& [key, record] : g_pathsByLevel) {
            projectedSize += 4 + key.size() + 4;
            for (auto const& attempt : record.attempts) {
                projectedSize += 18 + 9 * (attempt.p1.size() + attempt.p2.size());
            }
        }

        std::vector<std::uint8_t> out;
        out.reserve(projectedSize);
        appendString(out, "PSEEKER");
        appendValue<std::uint32_t>(out, kPathStoreVersion);
        appendValue<std::uint32_t>(out, static_cast<std::uint32_t>(g_pathsByLevel.size()));

        for (auto const& [key, record] : g_pathsByLevel) {
            appendString(out, key);
            appendValue<std::uint32_t>(out, static_cast<std::uint32_t>(record.attempts.size()));
            for (auto const& attempt : record.attempts) {
                appendValue<std::uint64_t>(out, attempt.samples);
                appendValue<std::uint8_t>(out, static_cast<std::uint8_t>(attempt.completed ? 1 : 0));
                appendValue<std::uint8_t>(out, static_cast<std::uint8_t>(attempt.died ? 1 : 0));
                appendPoints(out, attempt.p1);
                appendPoints(out, attempt.p2);
                appendStateBytes(out, attempt.p1, attempt.p1States);
                appendStateBytes(out, attempt.p2, attempt.p2States);
            }
        }

        const auto primary = pathsFilePath();
        if (!writeStoreFileAtomically(primary, out)) {
            log::warn(
                "[PatternSeeker] Saved path store was not replaced; the previous file is intact."
            );
            return;
        }

        if (g_backupPaths) {
            auto backup = primary;
            backup += ".bak";
            if (!writeStoreFileAtomically(backup, out)) {
                log::warn(
                    "[PatternSeeker] Saved paths, but could not update backup {}.",
                    backup.filename().string()
                );
            }
        }
    } catch (std::bad_alloc const&) {
        log::error(
            "[PatternSeeker] Not enough memory to serialize the path store; "
            "the previous store was left untouched."
        );
    }
}

} // namespace

class $modify(PatternSeekerPlayLayer, PlayLayer) {
    struct Fields {
        // Accurate live overlay for the in-progress attempt, separate from
        // saved paths and from the recording toggle.
        CCDrawNode* liveTrail = nullptr;
        // Holds completed/finished attempt paths so they persist across resets.
        CCDrawNode* historyTrail = nullptr;
        bool ready = false;
        bool attemptActive = false;
        bool savingAttempt = false;
        bool waitingForRespawn = false;
        bool sawDeadWhileWaiting = false;
        std::uint64_t framesSinceDestroy = 0;
        std::uint64_t pausedFrames = 0;
        std::chrono::steady_clock::time_point attemptStartedAt;
        std::string levelKey;
        // The live overlay is tracked for the whole attempt, independently of
        // recording, so toggling it on always shows the accurate current path.
        std::vector<CCPoint> liveP1;
        std::vector<CCPoint> liveP2;
        // Pending capture of the attempt currently being recorded.
        RecordedPath current;
    };

    void applyTrailVisibility() {
        auto f = m_fields.self();
        if (f->liveTrail) {
            f->liveTrail->setVisible(g_renderCurrentTrail);
        }
        if (f->historyTrail) {
            f->historyTrail->setVisible(
                g_renderPaths && recordedPathsAllowedByContext(this) &&
                !recordedPathsHiddenByOnlyDeath(
                    f->attemptActive, f->waitingForRespawn, f->sawDeadWhileWaiting,
                    m_player1
                )
            );
        }
    }

    void placeTrailsBelowPlayer() {
        auto f = m_fields.self();
        if (!m_objectLayer || !m_player1) {
            return;
        }
        int boundaryZ = std::numeric_limits<int>::max();
        auto consider = [&](CCNode* node) {
            if (node && node->getParent() == m_objectLayer) {
                boundaryZ = std::min(boundaryZ, node->getZOrder());
            }
        };
        consider(m_player1);
        consider(m_player1->m_regularTrail);
        consider(m_player1->m_shipStreak);
        consider(m_player1->m_waveTrail);
        consider(m_player1->m_ghostTrail);
        consider(m_player1->m_trailingParticles);
        if (boundaryZ == std::numeric_limits<int>::max()) {
            return;
        }
        if (f->liveTrail && f->liveTrail->getZOrder() != boundaryZ - 1) {
            f->liveTrail->setZOrder(boundaryZ - 1);
        }
        if (f->historyTrail && f->historyTrail->getZOrder() != boundaryZ - 2) {
            f->historyTrail->setZOrder(boundaryZ - 2);
        }
    }

    void drawLoadedPaths() {
        auto f = m_fields.self();
        drawHistoryWithBudget(f->historyTrail, f->levelKey);
    }

    void startAttempt() {
        auto f = m_fields.self();
        if (!f->ready) {
            return;
        }
        if (f->liveTrail) {
            f->liveTrail->clear();
        }
        f->liveP1.clear();
        f->liveP2.clear();
        f->current = RecordedPath{};
        f->savingAttempt = g_recordPaths;
        f->pausedFrames = 0;
        f->attemptStartedAt = std::chrono::steady_clock::now();
        f->attemptActive = true;
        this->applyTrailVisibility();
        f->waitingForRespawn = false;
        f->sawDeadWhileWaiting = false;
        f->framesSinceDestroy = 0;
        // Do not seed from setup/reset time. The player can still be at its
        // pre-start construction position here; the first position taken from
        // a real postUpdate frame becomes the start of the path instead.
    }

    void appendLiveSample(PlayerObject* player, std::vector<CCPoint>& points) {
        if (!player) {
            return;
        }
        auto f = m_fields.self();
        const auto position = player->getPosition();
        if (points.empty()) {
            points.push_back(position);
            return;
        }
        const auto previous = points.back();
        if (position.x == previous.x && position.y == previous.y) {
            return;
        }
        if (f->liveTrail) {
            drawPathSegment(f->liveTrail, previous, position, currentColor());
        }
        points.push_back(position);
    }

    void appendSaveSample(
        PlayerObject* player,
        std::vector<CCPoint>& points,
        std::vector<std::uint8_t>& states,
        bool holding
    ) {
        if (!player) {
            return;
        }
        const auto position = player->getPosition();
        const auto state = static_cast<std::uint8_t>(holding ? SampleHolding : SampleReleased);
        if (points.empty()) {
            points.push_back(position);
            states.push_back(state);
            return;
        }
        const auto previous = points.back();
        if (position.x == previous.x && position.y == previous.y) {
            return;
        }
        points.push_back(position);
        states.push_back(state);
    }

    // Called after each rendered gameplay frame while an attempt is active.
    // Sampling at frame resolution keeps this independent of physics tick-rate
    // settings; adjacent duplicate positions are ignored.
    void samplePathFrame() {
        auto f = m_fields.self();
        if (!f->attemptActive) {
            return;
        }
        if (m_player1 && m_player1->m_isDead) {
            return;
        }
        if (m_isPaused) {
            if (f->savingAttempt) {
                ++f->pausedFrames;
            }
            return;
        }
        // The current trail is a live overlay, so keep its geometry whether or
        // not this attempt is being recorded. It follows the player's actual
        // positions and resets with the attempt, like a vanilla trail effect.
        appendLiveSample(m_player1, f->liveP1);
        if (m_gameState.m_isDualMode) {
            appendLiveSample(m_player2, f->liveP2);
        }
        if (!g_recordPaths || !f->savingAttempt) {
            return;
        }
        appendSaveSample(m_player1, f->current.p1, f->current.p1States, g_holdMaskP1 != 0);
        if (m_gameState.m_isDualMode) {
            appendSaveSample(m_player2, f->current.p2, f->current.p2States, g_holdMaskP2 != 0);
        }
        ++f->current.samples;
    }

    void finishAttempt(bool completed, char const* reason) {
        auto f = m_fields.self();
        if (!f->attemptActive) {
            return;
        }
        f->attemptActive = false;
        f->waitingForRespawn = true;
        f->sawDeadWhileWaiting = false;
        f->framesSinceDestroy = 0;
        this->applyTrailVisibility();
        if (f->liveTrail) {
            f->liveTrail->clear();
        }
        f->liveP1.clear();
        f->liveP2.clear();
        if (!g_recordPaths || !f->savingAttempt) {
            f->savingAttempt = false;
            f->current = RecordedPath{};
            return;
        }

        const auto samples = f->current.samples;
        const auto pausedFrames = f->pausedFrames;
        const auto elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - f->attemptStartedAt
        ).count();
        const auto p1Count = f->current.p1.size();
        const auto p2Count = f->current.p2.size();
        if (!hasDrawableSegment(f->current.p1) && !hasDrawableSegment(f->current.p2)) {
            log::debug(
                "[PatternSeeker] Discarded an attempt without a drawable segment after {} sampled frames "
                "({} paused frames skipped) in {:.2f} seconds ({})",
                samples,
                pausedFrames,
                elapsed,
                reason
            );
            f->savingAttempt = false;
            f->current = RecordedPath{};
            return;
        }

        const auto p1Start = p1Count > 0 ? f->current.p1.front() : CCPoint{0.0f, 0.0f};
        const auto p1End = p1Count > 0 ? f->current.p1.back() : CCPoint{0.0f, 0.0f};
        f->current.completed = completed;
        f->savingAttempt = false;

        auto& record = g_pathsByLevel[f->levelKey];
        record.attempts.push_back(std::move(f->current));
        f->current = RecordedPath{};
        drawHistoryWithBudget(f->historyTrail, f->levelKey);
        log::info(
            "[PatternSeeker] Saved attempt path #{} ({}): {} P1 pts, {} P2 pts, {} sampled frames "
            "({} paused frames skipped) in {:.2f} seconds; P1 ({:.1f}, {:.1f}) -> ({:.1f}, {:.1f})",
            record.attempts.size(),
            completed ? "completed" : reason,
            p1Count,
            p2Count,
            samples,
            pausedFrames,
            elapsed,
            p1Start.x,
            p1Start.y,
            p1End.x,
            p1End.y
        );
        savePathsToDisk();
    }

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();

        auto f = m_fields.self();
        if (f->ready || !m_level) {
            return;
        }

        f->levelKey = makeLevelKey(m_level);
        g_holdMaskP1 = 0;
        g_holdMaskP2 = 0;

        auto makeTrailNode = [&](char const* id, int zOrder, bool visible) {
            auto* node = CCDrawNode::create();
            node->setID(id);
            node->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
            node->m_bUseArea = false;
            node->setVisible(visible);
            m_objectLayer->addChild(node, zOrder);
            return node;
        };
        f->historyTrail = makeTrailNode("pattern-seeker-history"_spr, 500, g_renderPaths);
        f->liveTrail = makeTrailNode(
            "pattern-seeker-current"_spr, 501, g_renderCurrentTrail
        );
        this->placeTrailsBelowPlayer();
        log::info(
            "[PatternSeeker] Trail z-order set below player (player z={}, live z={}, history z={}).",
            m_player1 ? m_player1->getZOrder() : 0,
            f->liveTrail->getZOrder(),
            f->historyTrail->getZOrder()
        );
        f->ready = true;

        this->drawLoadedPaths();
        this->startAttempt();

        std::size_t saved = 0;
        if (const auto found = g_pathsByLevel.find(f->levelKey); found != g_pathsByLevel.end()) {
            saved = found->second.attempts.size();
        }
        log::info(
            "[PatternSeeker] Recording paths on '{}' ({} saved path(s) for this level, rendering {}).",
            m_level->m_levelName,
            saved,
            g_renderPaths ? "on" : "off"
        );
    }

    void resetLevel() {
        auto f = m_fields.self();
        this->finishAttempt(false, "restart");
        PlayLayer::resetLevel();
        if (f->ready) {
            this->startAttempt();
        }
    }

    void resetLevelFromStart() {
        auto f = m_fields.self();
        this->finishAttempt(false, "restart from start");
        PlayLayer::resetLevelFromStart();
        if (f->ready) {
            this->startAttempt();
        }
    }

    void togglePracticeMode(bool practiceMode) {
        PlayLayer::togglePracticeMode(practiceMode);
        if (m_fields->ready) {
            this->applyTrailVisibility();
        }
    }

    // Pause-menu restart (and some retry buttons) go through this instead of
    // resetLevel. Without this hook the previous attempt is finalized on
    // death, but the next attempt never becomes active again.
    void resumeAndRestart(bool fromStart) {
        auto f = m_fields.self();
        this->finishAttempt(false, "manual restart");
        PlayLayer::resumeAndRestart(fromStart);
        if (f->ready) {
            this->startAttempt();
        }
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        auto f = m_fields.self();
        if (!f->ready) {
            return;
        }
        // Re-assert every frame so the world-space trail nodes stay in sync
        // with the independent current-trail and recorded-path toggles.
        this->applyTrailVisibility();
        this->placeTrailsBelowPlayer();

        // MegaHack's restart-level action does not go through the vanilla
        // reset methods that we hook. Watch the actual player state instead:
        // once the player was dead and is alive again, a new attempt began,
        // whichever button or code started it.
        if (f->waitingForRespawn) {
            ++f->framesSinceDestroy;
        }
        if (!f->attemptActive && f->waitingForRespawn && !m_isPaused && m_player1) {
            if (m_player1->m_isDead) {
                f->sawDeadWhileWaiting = true;
            } else if (f->sawDeadWhileWaiting && f->framesSinceDestroy >= 8) {
                log::info(
                    "[PatternSeeker] Detected a new attempt outside the reset hooks; starting capture."
                );
                this->startAttempt();
            }
        }

        this->samplePathFrame();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto f = m_fields.self();
        const bool endedActiveAttempt = f->attemptActive;
        if (endedActiveAttempt) {
            // The died-colored tail is derived from this flag and the current
            // Died tail setting at draw time, so changing the slider later
            // recolors every saved death attempt in both directions.
            f->current.died = true;
        }
        this->finishAttempt(false, "death");
        PlayLayer::destroyPlayer(player, object);
        if (endedActiveAttempt && f->waitingForRespawn) {
            // postUpdate does not run while the game holds the death screen
            // for a late respawn, so record the dead side of the transition
            // here. The next postUpdate with a live player starts a new path.
            // Platformer can deliver repeated destroyPlayer calls while the
            // same death is settling; those must not restart the debounce.
            f->sawDeadWhileWaiting = true;
            f->framesSinceDestroy = 0;
        }
    }

    void levelComplete() {
        this->finishAttempt(true, "completed");
        PlayLayer::levelComplete();
    }

    void onQuit() {
        this->finishAttempt(false, "left level");
        PlayLayer::onQuit();
    }
};

// Input events are handled on GJBaseGameLayer. Track which jump buttons are
// held so each position sample can be tagged Released or Holding.
class $modify(PatternSeekerBaseLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
        if (button < 0 || button >= 32) {
            return;
        }
        auto& mask = isPlayer1 ? g_holdMaskP1 : g_holdMaskP2;
        const auto bit = std::uint32_t{1} << button;
        if (down) {
            mask |= bit;
        } else {
            mask &= ~bit;
        }
    }
};

namespace {

void syncPathNodeVisibility() {
    auto* playLayer = PlayLayer::get();
    if (!playLayer) {
        return;
    }
    auto f = static_cast<PatternSeekerPlayLayer*>(playLayer)->m_fields.self();
    if (f->liveTrail) {
        f->liveTrail->setVisible(g_renderCurrentTrail);
    }
    if (f->historyTrail) {
        f->historyTrail->setVisible(
            g_renderPaths && recordedPathsAllowedByContext(playLayer) &&
            !recordedPathsHiddenByOnlyDeath(
                f->attemptActive, f->waitingForRespawn, f->sawDeadWhileWaiting,
                playLayer->m_player1
            )
        );
    }
}

// Stroke thickness, opacity and endpoint-dot size are baked into CCDrawNode
// geometry. Rebuild both nodes with the current style when those settings
// change so the paths already on screen update immediately.
void refreshTrailAppearance() {
    auto* playLayer = PlayLayer::get();
    if (!playLayer) {
        return;
    }
    auto f = static_cast<PatternSeekerPlayLayer*>(playLayer)->m_fields.self();

    if (f->historyTrail) {
        drawHistoryWithBudget(f->historyTrail, f->levelKey);
    }

    if (f->liveTrail) {
        f->liveTrail->clear();
        if (f->attemptActive) {
            drawCurrentPolyline(f->liveTrail, f->liveP1);
            drawCurrentPolyline(f->liveTrail, f->liveP2);
        }
    }

    syncPathNodeVisibility();
}

void resetPathCaptureForToggle() {
    auto* playLayer = PlayLayer::get();
    if (!playLayer) {
        return;
    }
    auto f = static_cast<PatternSeekerPlayLayer*>(playLayer)->m_fields.self();
    f->current = RecordedPath{};
    f->savingAttempt = g_recordPaths && f->attemptActive && playLayer->m_player1 &&
        !playLayer->m_player1->m_isDead;
    f->pausedFrames = 0;
    f->attemptStartedAt = std::chrono::steady_clock::now();
    refreshTrailAppearance();
}

std::size_t recordedPathCountForCurrentLevel() {
    auto* playLayer = PlayLayer::get();
    if (!playLayer) {
        return 0;
    }
    auto f = static_cast<PatternSeekerPlayLayer*>(playLayer)->m_fields.self();
    std::size_t count = 0;
    if (const auto found = g_pathsByLevel.find(f->levelKey); found != g_pathsByLevel.end()) {
        count = found->second.attempts.size();
    }
    if (f->attemptActive && f->savingAttempt &&
        (hasDrawableSegment(f->current.p1) || hasDrawableSegment(f->current.p2))) {
        ++count; // include the portion currently being captured
    }
    return count;
}

} // namespace

class PathsPopup final : public geode::Popup {
public:
    static PathsPopup* create() {
        auto popup = new PathsPopup();
        if (popup->init()) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }

protected:
    CCLabelBMFont* m_countLabel = nullptr;
    CCLabelBMFont* m_thicknessLabel = nullptr;
    CCLabelBMFont* m_opacityLabel = nullptr;
    CCLabelBMFont* m_diedTailLabel = nullptr;
    CCLabelBMFont* m_budgetLabel = nullptr;
    CCSprite* m_renderOnSprite = nullptr;
    CCSprite* m_renderOffSprite = nullptr;
    CCSprite* m_currentTrailOnSprite = nullptr;
    CCSprite* m_currentTrailOffSprite = nullptr;
    CCSprite* m_recordOnSprite = nullptr;
    CCSprite* m_recordOffSprite = nullptr;
    CCSprite* m_deathOnSprite = nullptr;
    CCSprite* m_deathOffSprite = nullptr;
    CCSprite* m_practiceOnlyOnSprite = nullptr;
    CCSprite* m_practiceOnlyOffSprite = nullptr;
    CCSprite* m_startPosOnlyOnSprite = nullptr;
    CCSprite* m_startPosOnlyOffSprite = nullptr;
    CCSprite* m_backupOnSprite = nullptr;
    CCSprite* m_backupOffSprite = nullptr;
    ColorChannelSprite* m_releasedSwatch = nullptr;
    ColorChannelSprite* m_holdingSwatch = nullptr;
    ColorChannelSprite* m_diedSwatch = nullptr;
    ColorChannelSprite* m_currentSwatch = nullptr;
    geode::TextInput* m_clearInput = nullptr;
    geode::ScrollLayer* m_scroll = nullptr;
    CCNode* m_page = nullptr;
    CCMenu* m_menu = nullptr;

    CCMenuItemSpriteExtra* createCheckbox(
        bool enabled,
        SEL_MenuHandler callback,
        char const* id,
        CCSprite*& onSprite,
        CCSprite*& offSprite
    ) {
        auto off = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        auto on = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        off->setScale(0.8f);
        on->setScale(0.8f);

        auto holder = CCNode::create();
        holder->setContentSize(off->getContentSize() * 0.8f);
        on->setPosition(holder->getContentSize() / 2.0f);
        off->setPosition(holder->getContentSize() / 2.0f);
        on->setVisible(enabled);
        off->setVisible(!enabled);
        holder->addChild(off);
        holder->addChild(on);

        auto button = CCMenuItemSpriteExtra::create(holder, this, callback);
        button->setID(id);
        onSprite = on;
        offSprite = off;
        return button;
    }

    void updateCheckboxes() {
        if (m_renderOnSprite) {
            m_renderOnSprite->setVisible(g_renderPaths);
        }
        if (m_renderOffSprite) {
            m_renderOffSprite->setVisible(!g_renderPaths);
        }
        if (m_currentTrailOnSprite) {
            m_currentTrailOnSprite->setVisible(g_renderCurrentTrail);
        }
        if (m_currentTrailOffSprite) {
            m_currentTrailOffSprite->setVisible(!g_renderCurrentTrail);
        }
        if (m_deathOnSprite) {
            m_deathOnSprite->setVisible(g_onlyShowOnDeath);
        }
        if (m_deathOffSprite) {
            m_deathOffSprite->setVisible(!g_onlyShowOnDeath);
        }
        if (m_practiceOnlyOnSprite) {
            m_practiceOnlyOnSprite->setVisible(g_onlyShowInPracticeMode);
        }
        if (m_practiceOnlyOffSprite) {
            m_practiceOnlyOffSprite->setVisible(!g_onlyShowInPracticeMode);
        }
        if (m_startPosOnlyOnSprite) {
            m_startPosOnlyOnSprite->setVisible(g_onlyShowInStartPos);
        }
        if (m_startPosOnlyOffSprite) {
            m_startPosOnlyOffSprite->setVisible(!g_onlyShowInStartPos);
        }
        if (m_backupOnSprite) {
            m_backupOnSprite->setVisible(g_backupPaths);
        }
        if (m_backupOffSprite) {
            m_backupOffSprite->setVisible(!g_backupPaths);
        }
        if (m_recordOnSprite) {
            m_recordOnSprite->setVisible(g_recordPaths);
        }
        if (m_recordOffSprite) {
            m_recordOffSprite->setVisible(!g_recordPaths);
        }
    }

    void updateSwatches() {
        if (m_releasedSwatch) {
            m_releasedSwatch->setColor(g_releasedColor);
        }
        if (m_holdingSwatch) {
            m_holdingSwatch->setColor(g_holdingColor);
        }
        if (m_diedSwatch) {
            m_diedSwatch->setColor(g_diedColor);
        }
        if (m_currentSwatch) {
            m_currentSwatch->setColor(g_currentColor);
        }
    }

    void updateCountLabel() {
        if (!m_countLabel) {
            return;
        }
        const auto count = recordedPathCountForCurrentLevel();
        const auto text = fmt::format("{} recorded path{}", count, count == 1 ? "" : "s");
        m_countLabel->setString(text.c_str());
    }

    void addColorButton(
        float x,
        ccColor3B color,
        SEL_MenuHandler selector,
        char const* labelText,
        char const* id,
        ColorChannelSprite*& swatch
    ) {
        swatch = ColorChannelSprite::create();
        swatch->setScale(0.65f);
        swatch->setColor(color);
        swatch->updateOpacity(1.0f);
        swatch->setID(id);

        auto button = CCMenuItemSpriteExtra::create(swatch, this, selector);
        m_menu->addChildAtPosition(button, Anchor::Center, ccp(x, -314.0f));

        auto label = CCLabelBMFont::create(labelText, "bigFont.fnt");
        label->setScale(0.4f);
        m_page->addChildAtPosition(label, Anchor::Center, ccp(x, -339.0f));
    }

    void setSampleColor(std::uint8_t state, ccColor3B color) {
        if (state == SampleReleased) {
            g_releasedColor = color;
            (void)Mod::get()->setSettingValue<ccColor3B>("released-color", color);
        } else if (state == SampleHolding) {
            g_holdingColor = color;
            (void)Mod::get()->setSettingValue<ccColor3B>("holding-color", color);
        } else if (state == SampleDied) {
            g_diedColor = color;
            (void)Mod::get()->setSettingValue<ccColor3B>("died-color", color);
        }
        this->updateSwatches();
        refreshTrailAppearance();
    }

    void openColorPicker(std::uint8_t state) {
        auto popup = geode::ColorPickPopup::create(stateBaseColor(state));
        popup->setCallback([this, state](ccColor4B const& color) {
            this->setSampleColor(state, ccColor3B{color.r, color.g, color.b});
        });
        popup->show();
    }

    void setCurrentColor(ccColor3B color) {
        g_currentColor = color;
        (void)Mod::get()->setSettingValue<ccColor3B>("current-color", color);
        this->updateSwatches();
        refreshTrailAppearance();
    }

    void openCurrentColorPicker() {
        auto popup = geode::ColorPickPopup::create(g_currentColor);
        popup->setCallback([this](ccColor4B const& color) {
            this->setCurrentColor(ccColor3B{color.r, color.g, color.b});
        });
        popup->show();
    }

    bool init() {
        if (!geode::Popup::init(400.0f, 310.0f)) {
            return false;
        }
        this->setTitle("PatternSeeker");

        m_scroll = geode::ScrollLayer::create({360.0f, 235.0f});
        m_scroll->setID("pattern-seeker-scroll"_spr);
        m_scroll->ignoreAnchorPointForPosition(false);
        m_scroll->setAnchorPoint({0.5f, 0.5f});
        m_scroll->m_contentLayer->setContentSize({360.0f, 683.0f});

        m_page = CCNode::create();
        m_page->setContentSize({360.0f, 940.0f});
        m_page->setAnchorPoint({0.0f, 0.0f});
        m_scroll->m_contentLayer->addChild(m_page);

        m_menu = CCMenu::create();
        m_menu->setContentSize({0.0f, 0.0f});
        m_menu->setAnchorPoint({0.0f, 0.0f});
        m_menu->setPosition({180.0f, 470.0f});
        m_page->addChild(m_menu, 10);

        m_mainLayer->addChildAtPosition(m_scroll, Anchor::Center, ccp(0.0f, -10.0f));
        auto scrollbar = geode::Scrollbar::create(m_scroll);
        m_mainLayer->addChildAtPosition(scrollbar, Anchor::Center, ccp(189.0f, -10.0f));

        const auto interactionPriority = m_scroll->getTouchPriority() - 1;
        m_menu->setTouchPriority(interactionPriority);
        m_buttonMenu->setTouchPriority(interactionPriority);

        auto recordToggle = this->createCheckbox(
            g_recordPaths,
            menu_selector(PathsPopup::onRecordToggle),
            "pattern-seeker-record-toggle"_spr,
            m_recordOnSprite,
            m_recordOffSprite
        );
        m_menu->addChildAtPosition(recordToggle, Anchor::Center, ccp(-62.0f, 198.0f));

        auto recordLabel = CCLabelBMFont::create("Record paths", "bigFont.fnt");
        recordLabel->setAnchorPoint({0.0f, 0.5f});
        recordLabel->setScale(0.55f);
        m_page->addChildAtPosition(recordLabel, Anchor::Center, ccp(-27.0f, 198.0f));

        const auto count = recordedPathCountForCurrentLevel();
        const auto countText = fmt::format("{} recorded path{}", count, count == 1 ? "" : "s");
        m_countLabel = CCLabelBMFont::create(countText.c_str(), "bigFont.fnt");
        m_countLabel->setScale(0.55f);
        m_page->addChildAtPosition(m_countLabel, Anchor::Center, ccp(0.0f, 162.0f));

        auto toggle = this->createCheckbox(
            g_renderPaths,
            menu_selector(PathsPopup::onToggle),
            "pattern-seeker-render-toggle"_spr,
            m_renderOnSprite,
            m_renderOffSprite
        );
        m_menu->addChildAtPosition(toggle, Anchor::Center, ccp(-62.0f, 128.0f));

        auto toggleLabel = CCLabelBMFont::create("Render recorded paths", "bigFont.fnt");
        toggleLabel->setAnchorPoint({0.0f, 0.5f});
        toggleLabel->setScale(0.5f);
        m_page->addChildAtPosition(toggleLabel, Anchor::Center, ccp(-27.0f, 128.0f));

        auto currentTrailToggle = this->createCheckbox(
            g_renderCurrentTrail,
            menu_selector(PathsPopup::onCurrentTrailToggle),
            "pattern-seeker-current-trail-toggle"_spr,
            m_currentTrailOnSprite,
            m_currentTrailOffSprite
        );
        m_menu->addChildAtPosition(currentTrailToggle, Anchor::Center, ccp(-62.0f, 98.0f));

        auto currentTrailLabel = CCLabelBMFont::create("Render current trail", "bigFont.fnt");
        currentTrailLabel->setAnchorPoint({0.0f, 0.5f});
        currentTrailLabel->setScale(0.42f);
        m_page->addChildAtPosition(currentTrailLabel, Anchor::Center, ccp(-27.0f, 98.0f));

        // Current trail is a live overlay rather than a saved-path type, so its
        // color sits with its own render toggle instead of the three sample types.
        m_currentSwatch = ColorChannelSprite::create();
        m_currentSwatch->setScale(0.65f);
        m_currentSwatch->setColor(g_currentColor);
        m_currentSwatch->updateOpacity(1.0f);
        m_currentSwatch->setID("pattern-seeker-current-color"_spr);
        auto currentColorButton = CCMenuItemSpriteExtra::create(
            m_currentSwatch,
            this,
            menu_selector(PathsPopup::onCurrentColor)
        );
        m_menu->addChildAtPosition(currentColorButton, Anchor::Center, ccp(148.0f, 98.0f));

        auto deathToggle = this->createCheckbox(
            g_onlyShowOnDeath,
            menu_selector(PathsPopup::onDeathToggle),
            "pattern-seeker-death-toggle"_spr,
            m_deathOnSprite,
            m_deathOffSprite
        );
        m_menu->addChildAtPosition(deathToggle, Anchor::Center, ccp(-62.0f, 68.0f));

        auto deathLabel = CCLabelBMFont::create("Only show recorded on death", "bigFont.fnt");
        deathLabel->setAnchorPoint({0.0f, 0.5f});
        deathLabel->setScale(0.38f);
        m_page->addChildAtPosition(deathLabel, Anchor::Center, ccp(-27.0f, 68.0f));

        auto practiceOnlyToggle = this->createCheckbox(
            g_onlyShowInPracticeMode,
            menu_selector(PathsPopup::onPracticeOnlyToggle),
            "pattern-seeker-practice-only-toggle"_spr,
            m_practiceOnlyOnSprite,
            m_practiceOnlyOffSprite
        );
        m_menu->addChildAtPosition(practiceOnlyToggle, Anchor::Center, ccp(-62.0f, 38.0f));

        auto practiceOnlyLabel = CCLabelBMFont::create("Only show in practice mode", "bigFont.fnt");
        practiceOnlyLabel->setAnchorPoint({0.0f, 0.5f});
        practiceOnlyLabel->setScale(0.36f);
        m_page->addChildAtPosition(practiceOnlyLabel, Anchor::Center, ccp(-27.0f, 38.0f));

        auto startPosOnlyToggle = this->createCheckbox(
            g_onlyShowInStartPos,
            menu_selector(PathsPopup::onStartPosOnlyToggle),
            "pattern-seeker-startpos-only-toggle"_spr,
            m_startPosOnlyOnSprite,
            m_startPosOnlyOffSprite
        );
        m_menu->addChildAtPosition(startPosOnlyToggle, Anchor::Center, ccp(-62.0f, 8.0f));

        auto startPosOnlyLabel = CCLabelBMFont::create("Only show in StartPos", "bigFont.fnt");
        startPosOnlyLabel->setAnchorPoint({0.0f, 0.5f});
        startPosOnlyLabel->setScale(0.38f);
        m_page->addChildAtPosition(startPosOnlyLabel, Anchor::Center, ccp(-27.0f, 8.0f));

        auto backupToggle = this->createCheckbox(
            g_backupPaths,
            menu_selector(PathsPopup::onBackupToggle),
            "pattern-seeker-backup-toggle"_spr,
            m_backupOnSprite,
            m_backupOffSprite
        );
        m_menu->addChildAtPosition(backupToggle, Anchor::Center, ccp(-62.0f, -22.0f));

        auto backupLabel = CCLabelBMFont::create("Back up saved paths", "bigFont.fnt");
        backupLabel->setAnchorPoint({0.0f, 0.5f});
        backupLabel->setScale(0.45f);
        m_page->addChildAtPosition(backupLabel, Anchor::Center, ccp(-27.0f, -22.0f));

        m_thicknessLabel = CCLabelBMFont::create(
            fmt::format("Thickness: {:.1f}", g_trailThickness).c_str(),
            "bigFont.fnt"
        );
        m_thicknessLabel->setScale(0.5f);
        m_page->addChildAtPosition(m_thicknessLabel, Anchor::Center, ccp(0.0f, -58.0f));

        auto thicknessSlider = geode::SliderNode::create(
            [this](geode::SliderNode*, float value) {
                g_trailThickness = std::clamp(std::round(value * 10.0f) / 10.0f,
                    kMinTrailThickness, kMaxTrailThickness);
                (void)Mod::get()->setSettingValue<float>("trail-thickness", g_trailThickness);
                if (m_thicknessLabel) {
                    m_thicknessLabel->setString(
                        fmt::format("Thickness: {:.1f}", g_trailThickness).c_str()
                    );
                }
                refreshTrailAppearance();
            }
        );
        thicknessSlider->setID("pattern-seeker-thickness-slider"_spr);
        thicknessSlider->setContentSize({260.0f, 16.0f});
        thicknessSlider->setMin(kMinTrailThickness);
        thicknessSlider->setMax(kMaxTrailThickness);
        thicknessSlider->setSnapStep(0.1f);
        thicknessSlider->setTouchPriority(interactionPriority);
        m_page->addChildAtPosition(thicknessSlider, Anchor::Center, ccp(0.0f, -82.0f));
        thicknessSlider->setValue(g_trailThickness);

        m_opacityLabel = CCLabelBMFont::create(
            fmt::format("Opacity: {:.0f}%", g_trailOpacity * 100.0f).c_str(),
            "bigFont.fnt"
        );
        m_opacityLabel->setScale(0.5f);
        m_page->addChildAtPosition(m_opacityLabel, Anchor::Center, ccp(0.0f, -112.0f));

        auto opacitySlider = geode::SliderNode::create(
            [this](geode::SliderNode*, float value) {
                g_trailOpacity = std::clamp(std::round(value * 100.0f) / 100.0f,
                    kMinTrailOpacity, kMaxTrailOpacity);
                (void)Mod::get()->setSettingValue<float>("trail-opacity", g_trailOpacity);
                if (m_opacityLabel) {
                    m_opacityLabel->setString(
                        fmt::format("Opacity: {:.0f}%", g_trailOpacity * 100.0f).c_str()
                    );
                }
                refreshTrailAppearance();
            }
        );
        opacitySlider->setID("pattern-seeker-opacity-slider"_spr);
        opacitySlider->setContentSize({260.0f, 16.0f});
        opacitySlider->setMin(kMinTrailOpacity);
        opacitySlider->setMax(kMaxTrailOpacity);
        opacitySlider->setSnapStep(0.01f);
        opacitySlider->setTouchPriority(interactionPriority);
        m_page->addChildAtPosition(opacitySlider, Anchor::Center, ccp(0.0f, -136.0f));
        opacitySlider->setValue(g_trailOpacity);

        m_budgetLabel = CCLabelBMFont::create(
            (g_renderPointBudget == 0
                ? std::string("Render budget: unlimited")
                : fmt::format("Render budget: {} pts", g_renderPointBudget)).c_str(),
            "bigFont.fnt"
        );
        m_budgetLabel->setScale(0.5f);
        m_page->addChildAtPosition(m_budgetLabel, Anchor::Center, ccp(0.0f, -170.0f));

        auto budgetSlider = geode::SliderNode::create(
            [this](geode::SliderNode*, float value) {
                g_renderPointBudget = std::clamp(
                    static_cast<int>(std::lround(value / 1000.0f)) * 1000,
                    kMinRenderPointBudget,
                    kMaxRenderPointBudget
                );
                (void)Mod::get()->setSettingValue<int>("render-point-budget", g_renderPointBudget);
                if (m_budgetLabel) {
                    const auto text = g_renderPointBudget == 0
                        ? std::string("Render budget: unlimited")
                        : fmt::format("Render budget: {} pts", g_renderPointBudget);
                    m_budgetLabel->setString(text.c_str());
                }
                refreshTrailAppearance();
            }
        );
        budgetSlider->setID("pattern-seeker-budget-slider"_spr);
        budgetSlider->setContentSize({260.0f, 16.0f});
        budgetSlider->setMin(static_cast<float>(kMinRenderPointBudget));
        budgetSlider->setMax(static_cast<float>(kMaxRenderPointBudget));
        budgetSlider->setSnapStep(1000.0f);
        budgetSlider->setTouchPriority(interactionPriority);
        m_page->addChildAtPosition(budgetSlider, Anchor::Center, ccp(0.0f, -192.0f));
        budgetSlider->setValue(static_cast<float>(g_renderPointBudget));

        m_diedTailLabel = CCLabelBMFont::create(
            fmt::format("Died tail: {} sample{}", g_diedTailSamples, g_diedTailSamples == 1 ? "" : "s").c_str(),
            "bigFont.fnt"
        );
        m_diedTailLabel->setScale(0.5f);
        m_page->addChildAtPosition(m_diedTailLabel, Anchor::Center, ccp(0.0f, -226.0f));

        auto diedTailSlider = geode::SliderNode::create(
            [this](geode::SliderNode*, float value) {
                g_diedTailSamples = std::clamp(
                    static_cast<int>(std::lround(value)),
                    kMinDiedTailSamples,
                    kMaxDiedTailSamples
                );
                (void)Mod::get()->setSettingValue<int>("died-tail-samples", g_diedTailSamples);
                if (m_diedTailLabel) {
                    m_diedTailLabel->setString(
                        fmt::format(
                            "Died tail: {} sample{}",
                            g_diedTailSamples,
                            g_diedTailSamples == 1 ? "" : "s"
                        ).c_str()
                    );
                }
                refreshTrailAppearance();
            }
        );
        diedTailSlider->setID("pattern-seeker-died-tail-slider"_spr);
        diedTailSlider->setContentSize({260.0f, 16.0f});
        diedTailSlider->setMin(static_cast<float>(kMinDiedTailSamples));
        diedTailSlider->setMax(static_cast<float>(kMaxDiedTailSamples));
        diedTailSlider->setSnapStep(1.0f);
        diedTailSlider->setTouchPriority(interactionPriority);
        m_page->addChildAtPosition(diedTailSlider, Anchor::Center, ccp(0.0f, -248.0f));
        diedTailSlider->setValue(static_cast<float>(g_diedTailSamples));

        auto colorTitle = CCLabelBMFont::create("Recorded path colors", "bigFont.fnt");
        colorTitle->setScale(0.43f);
        m_page->addChildAtPosition(colorTitle, Anchor::Center, ccp(0.0f, -282.0f));

        this->addColorButton(
            -84.0f,
            stateBaseColor(SampleReleased),
            menu_selector(PathsPopup::onReleasedColor),
            "Released",
            "pattern-seeker-released-color"_spr,
            m_releasedSwatch
        );
        this->addColorButton(
            0.0f,
            stateBaseColor(SampleHolding),
            menu_selector(PathsPopup::onHoldingColor),
            "Holding",
            "pattern-seeker-holding-color"_spr,
            m_holdingSwatch
        );
        this->addColorButton(
            84.0f,
            stateBaseColor(SampleDied),
            menu_selector(PathsPopup::onDiedColor),
            "Died",
            "pattern-seeker-died-color"_spr,
            m_diedSwatch
        );

        auto clearTitle = CCLabelBMFont::create("Clear oldest paths", "bigFont.fnt");
        clearTitle->setScale(0.43f);
        m_page->addChildAtPosition(clearTitle, Anchor::Center, ccp(0.0f, -369.0f));

        m_clearInput = geode::TextInput::create(64.0f, "1", "bigFont.fnt");
        m_clearInput->setID("pattern-seeker-clear-input"_spr);
        m_clearInput->setCommonFilter(geode::CommonFilter::Uint);
        m_clearInput->setMaxCharCount(6);
        m_clearInput->setString("1");
        m_page->addChildAtPosition(m_clearInput, Anchor::Center, ccp(-55.0f, -397.0f));

        auto clearSprite = ButtonSprite::create("Clear", "bigFont.fnt", "GJ_button_01.png", 0.5f);
        auto clearButton = CCMenuItemSpriteExtra::create(
            clearSprite,
            this,
            menu_selector(PathsPopup::onClearOldest)
        );
        clearButton->setID("pattern-seeker-clear-button"_spr);
        m_menu->addChildAtPosition(clearButton, Anchor::Center, ccp(51.0f, -397.0f));

        auto hint = CCLabelBMFont::create(
            "Recorded from icon motion.\nSaved between sessions.",
            "bigFont.fnt"
        );
        hint->setAlignment(kCCTextAlignmentCenter);
        hint->setScale(0.36f);
        hint->setOpacity(165);
        m_page->addChildAtPosition(hint, Anchor::Center, ccp(0.0f, -442.0f));
        m_scroll->scrollToTop();
        return true;
    }

    void onToggle(CCObject*) {
        g_renderPaths = !g_renderPaths;
        this->updateCheckboxes();
        (void)Mod::get()->setSettingValue<bool>("render-paths", g_renderPaths);
        syncPathNodeVisibility();
        log::info(
            "[PatternSeeker] Recorded path rendering {}.",
            g_renderPaths ? "enabled" : "disabled"
        );
    }

    void onCurrentTrailToggle(CCObject*) {
        g_renderCurrentTrail = !g_renderCurrentTrail;
        this->updateCheckboxes();
        (void)Mod::get()->setSettingValue<bool>("render-current-trail", g_renderCurrentTrail);
        refreshTrailAppearance();
        log::info(
            "[PatternSeeker] Current trail rendering {}.",
            g_renderCurrentTrail ? "enabled" : "disabled"
        );
    }

    void onRecordToggle(CCObject*) {
        g_recordPaths = !g_recordPaths;
        this->updateCheckboxes();
        (void)Mod::get()->setSettingValue<bool>("record-paths", g_recordPaths);
        resetPathCaptureForToggle();
        log::info("[PatternSeeker] Path recording {}.", g_recordPaths ? "enabled" : "disabled");
    }

    void onDeathToggle(CCObject*) {
        g_onlyShowOnDeath = !g_onlyShowOnDeath;
        this->updateCheckboxes();
        (void)Mod::get()->setSettingValue<bool>("only-show-on-death", g_onlyShowOnDeath);
        syncPathNodeVisibility();
        log::info(
            "[PatternSeeker] Only show recorded traces on death {}.",
            g_onlyShowOnDeath ? "enabled" : "disabled"
        );
    }

    void onPracticeOnlyToggle(CCObject*) {
        g_onlyShowInPracticeMode = !g_onlyShowInPracticeMode;
        this->updateCheckboxes();
        (void)Mod::get()->setSettingValue<bool>(
            "only-show-in-practice-mode", g_onlyShowInPracticeMode
        );
        syncPathNodeVisibility();
        log::info(
            "[PatternSeeker] Only show recorded paths in practice mode {}.",
            g_onlyShowInPracticeMode ? "enabled" : "disabled"
        );
    }

    void onStartPosOnlyToggle(CCObject*) {
        g_onlyShowInStartPos = !g_onlyShowInStartPos;
        this->updateCheckboxes();
        (void)Mod::get()->setSettingValue<bool>("only-show-in-startpos", g_onlyShowInStartPos);
        syncPathNodeVisibility();
        log::info(
            "[PatternSeeker] Only show recorded paths in StartPos {}.",
            g_onlyShowInStartPos ? "enabled" : "disabled"
        );
    }

    void onBackupToggle(CCObject*) {
        g_backupPaths = !g_backupPaths;
        this->updateCheckboxes();
        (void)Mod::get()->setSettingValue<bool>("backup-paths", g_backupPaths);
    }

    void onReleasedColor(CCObject*) {
        this->openColorPicker(SampleReleased);
    }

    void onCurrentColor(CCObject*) {
        this->openCurrentColorPicker();
    }

    void onHoldingColor(CCObject*) {
        this->openColorPicker(SampleHolding);
    }

    void onDiedColor(CCObject*) {
        this->openColorPicker(SampleDied);
    }

    void onClearOldest(CCObject*) {
        auto* playLayer = PlayLayer::get();
        if (!playLayer || !m_clearInput) {
            return;
        }
        auto f = static_cast<PatternSeekerPlayLayer*>(playLayer)->m_fields.self();
        const auto raw = m_clearInput->getString();
        char* end = nullptr;
        const auto amount = std::strtoull(raw.c_str(), &end, 10);
        if (end == raw.c_str() || amount == 0) {
            log::warn("[PatternSeeker] Enter a positive number of oldest paths to clear.");
            return;
        }

        const auto found = g_pathsByLevel.find(f->levelKey);
        if (found == g_pathsByLevel.end() || found->second.attempts.empty()) {
            log::info("[PatternSeeker] No stored paths to clear for this level.");
            return;
        }

        const auto planned = std::min<std::size_t>(
            static_cast<std::size_t>(amount),
            found->second.attempts.size()
        );
        const auto message = fmt::format(
            "Clear the {} oldest saved path{} for this level?\n\nThis cannot be undone.",
            planned,
            planned == 1 ? "" : "s"
        );
        geode::createQuickPopup(
            "Clear oldest paths",
            message,
            "Cancel",
            "Clear",
            [this, planned](FLAlertLayer*, bool confirmed) {
                if (confirmed) {
                    this->clearOldestPaths(planned);
                }
            }
        );
    }

    void clearOldestPaths(std::size_t amount) {
        auto* playLayer = PlayLayer::get();
        if (!playLayer) {
            return;
        }
        auto f = static_cast<PatternSeekerPlayLayer*>(playLayer)->m_fields.self();
        const auto found = g_pathsByLevel.find(f->levelKey);
        if (found == g_pathsByLevel.end() || found->second.attempts.empty()) {
            return;
        }

        auto& attempts = found->second.attempts;
        const auto removeCount = std::min(amount, attempts.size());
        attempts.erase(attempts.begin(), attempts.begin() + removeCount);
        const auto remaining = attempts.size();
        if (remaining == 0) {
            g_pathsByLevel.erase(found);
        }

        this->updateCountLabel();
        refreshTrailAppearance();
        savePathsToDisk();
        log::info(
            "[PatternSeeker] Cleared {} oldest path(s) for this level ({} remaining).",
            removeCount,
            remaining
        );
    }
};

class $modify(PatternSeekerPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        const auto window = CCDirector::get()->getWinSize();
        // NodeIDs' side columns are 40 units wide. Keep the control a regular
        // square game button: the native green texture supplies the face, and
        // the packaged outlined Weave symbol sits centered on it.
        const auto face = CCSprite::create("GJ_button_01.png");
        if (!face) {
            log::error("[PatternSeeker] Missing native green pause-button texture.");
            return;
        }
        if (const auto symbol = CCSprite::create("weave-symbol.png"_spr)) {
            const auto faceSize = face->getContentSize();
            symbol->setPosition({faceSize.width / 2.0f, faceSize.height / 2.0f});
            face->addChild(symbol);
        } else {
            log::warn("[PatternSeeker] Missing packaged Weave pause-button symbol.");
        }
        const auto button = CCMenuItemSpriteExtra::create(
            face,
            this,
            menu_selector(PatternSeekerPauseLayer::onPaths)
        );
        button->setID("pattern-seeker-pause-button"_spr);

        // NodeIDs turns the PauseLayer button columns into layouts. Joining the
        // right column lets the layout place us among the other mod buttons
        // instead of guessing a fixed curve position.
        if (auto rightMenu = this->getChildByIDRecursive("right-button-menu");
            rightMenu && rightMenu->getLayout()) {
            rightMenu->addChild(button);
            // NodeIDs lays its reversed columns out from the last child upward.
            // Put ours in the first slot so it consistently sits at the top of
            // the column, above the existing right-column buttons.
            if (rightMenu->getChildrenCount() > 1) {
                auto first = static_cast<CCNode*>(rightMenu->getChildren()->objectAtIndex(0));
                rightMenu->swapChildIndices(button, first);
            }
            rightMenu->updateLayout();
            return;
        }

        // Defensive fallback if NodeIDs did not set up its PauseLayer menus.
        auto menu = CCMenu::create();
        menu->setID("pattern-seeker-pause-menu"_spr);
        menu->setPosition({window.width / 2.0f, 78.0f});
        menu->addChild(button);
        this->addChild(menu, 100);
    }

    void onPaths(CCObject*) {
        if (auto popup = PathsPopup::create()) {
            popup->show();
        }
    }
};

$on_mod(Loaded) {
    g_backupPaths = Mod::get()->getSettingValue<bool>("backup-paths");
    loadPathsFromDisk();
    g_renderCurrentTrail = Mod::get()->getSettingValue<bool>("render-current-trail");
    g_renderPaths = Mod::get()->getSettingValue<bool>("render-paths");
    g_onlyShowOnDeath = Mod::get()->getSettingValue<bool>("only-show-on-death");
    g_onlyShowInPracticeMode = Mod::get()->getSettingValue<bool>("only-show-in-practice-mode");
    g_onlyShowInStartPos = Mod::get()->getSettingValue<bool>("only-show-in-startpos");
    g_recordPaths = Mod::get()->getSettingValue<bool>("record-paths");
    g_trailThickness = std::clamp(
        Mod::get()->getSettingValue<float>("trail-thickness"),
        kMinTrailThickness,
        kMaxTrailThickness
    );
    g_trailOpacity = std::clamp(
        Mod::get()->getSettingValue<float>("trail-opacity"),
        kMinTrailOpacity,
        kMaxTrailOpacity
    );
    g_releasedColor = Mod::get()->getSettingValue<ccColor3B>("released-color");
    g_holdingColor = Mod::get()->getSettingValue<ccColor3B>("holding-color");
    g_diedColor = Mod::get()->getSettingValue<ccColor3B>("died-color");
    g_currentColor = Mod::get()->getSettingValue<ccColor3B>("current-color");
    g_diedTailSamples = std::clamp(
        Mod::get()->getSettingValue<int>("died-tail-samples"),
        kMinDiedTailSamples,
        kMaxDiedTailSamples
    );
    g_renderPointBudget = std::clamp(
        Mod::get()->getSettingValue<int>("render-point-budget"),
        kMinRenderPointBudget,
        kMaxRenderPointBudget
    );
    listenForSettingChanges<bool>("render-paths", [](bool enabled) {
        g_renderPaths = enabled;
        syncPathNodeVisibility();
    });
    listenForSettingChanges<bool>("render-current-trail", [](bool enabled) {
        g_renderCurrentTrail = enabled;
        refreshTrailAppearance();
        log::info(
            "[PatternSeeker] Current trail rendering {}.",
            g_renderCurrentTrail ? "enabled" : "disabled"
        );
    });
    listenForSettingChanges<bool>("only-show-on-death", [](bool enabled) {
        g_onlyShowOnDeath = enabled;
        syncPathNodeVisibility();
    });
    listenForSettingChanges<bool>("only-show-in-practice-mode", [](bool enabled) {
        g_onlyShowInPracticeMode = enabled;
        syncPathNodeVisibility();
    });
    listenForSettingChanges<bool>("only-show-in-startpos", [](bool enabled) {
        g_onlyShowInStartPos = enabled;
        syncPathNodeVisibility();
    });
    listenForSettingChanges<bool>("backup-paths", [](bool enabled) {
        g_backupPaths = enabled;
        if (g_backupPaths) {
            // Write both the current primary and its backup right away so the
            // option takes effect without waiting for another attempt to end.
            savePathsToDisk();
            log::info("[PatternSeeker] Path backups enabled; refreshed the backup copy.");
        } else {
            log::info(
                "[PatternSeeker] Path backups disabled; existing backup files were left untouched."
            );
        }
    });
    listenForSettingChanges<bool>("record-paths", [](bool enabled) {
        g_recordPaths = enabled;
        resetPathCaptureForToggle();
        log::info("[PatternSeeker] Path recording {}.", g_recordPaths ? "enabled" : "disabled");
    });
    listenForSettingChanges<float>("trail-thickness", [](float value) {
        g_trailThickness = std::clamp(value, kMinTrailThickness, kMaxTrailThickness);
        refreshTrailAppearance();
    });
    listenForSettingChanges<float>("trail-opacity", [](float value) {
        g_trailOpacity = std::clamp(value, kMinTrailOpacity, kMaxTrailOpacity);
        refreshTrailAppearance();
    });
    listenForSettingChanges<ccColor3B>("released-color", [](ccColor3B color) {
        g_releasedColor = color;
        refreshTrailAppearance();
    });
    listenForSettingChanges<ccColor3B>("holding-color", [](ccColor3B color) {
        g_holdingColor = color;
        refreshTrailAppearance();
    });
    listenForSettingChanges<ccColor3B>("died-color", [](ccColor3B color) {
        g_diedColor = color;
        refreshTrailAppearance();
    });
    listenForSettingChanges<ccColor3B>("current-color", [](ccColor3B color) {
        g_currentColor = color;
        refreshTrailAppearance();
    });
    listenForSettingChanges<int>("died-tail-samples", [](int value) {
        g_diedTailSamples = std::clamp(value, kMinDiedTailSamples, kMaxDiedTailSamples);
        refreshTrailAppearance();
    });
    listenForSettingChanges<int>("render-point-budget", [](int value) {
        g_renderPointBudget = std::clamp(
            value,
            kMinRenderPointBudget,
            kMaxRenderPointBudget
        );
        refreshTrailAppearance();
    });
    log::info(
        "[PatternSeeker] Loaded; recorded paths are {}, current trail is {}, only-on-death is {}, "
        "practice-only is {}, StartPos-only is {}, thickness is {:.1f}, opacity is {:.0f}%, "
        "died tail is {} sample(s).",
        g_renderPaths ? "on" : "off",
        g_renderCurrentTrail ? "on" : "off",
        g_onlyShowOnDeath ? "on" : "off",
        g_onlyShowInPracticeMode ? "on" : "off",
        g_onlyShowInStartPos ? "on" : "off",
        g_trailThickness,
        g_trailOpacity * 100.0f,
        g_diedTailSamples
    );
}
