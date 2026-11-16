#pragma once

#include "game/world/lane_occupancy.hpp"
#include "game/world/lanes.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace game {

inline constexpr std::size_t kMaxPatternRows{8}; // metres a pattern may span
inline constexpr std::size_t kMaxPatterns{16};   // `pattern` lines a tuning file may hold

/** One metre of a pattern: a kind per lane, indexed by laneIndex(lane). */
using PatternRow = std::array<CellKind, kLaneCount>;

/**
 * A spawn template as rows near to far, one per metre. Fixed size, so SpawnTuning stays
 * trivially copyable and fill() never allocates.
 */
struct Pattern {
    std::array<PatternRow, kMaxPatternRows> rows{};
    std::size_t rowCount{0}; // 1 to kMaxPatternRows
    int weight{0};           // relative; 0 disables
    float difficulty{0.0F};  // 0 to 1: where on the ramp it is at home
    float gapSeconds{0.0F};  // free track after the last row, times the run speed
};

/** The patterns a run draws from; the first `count` of `items` are in use. */
struct PatternSet {
    std::array<Pattern, kMaxPatterns> items{};
    std::size_t count{0};
};

/** Parses a row token, three of `.` `j` `J` `D` for lanes -1 0 +1, into `out`. Never prints. */
[[nodiscard]] bool parsePatternRow(std::string_view token, PatternRow& out) noexcept;
/** True when some lane holds no Dodge in any row: a straight line through the pattern. */
[[nodiscard]] bool hasPassableLane(const Pattern& pattern) noexcept;
/** True when every cell of every row is Free. */
[[nodiscard]] bool placesNothing(const Pattern& pattern) noexcept;
/** The row glyph of a kind: `.`, `j`, `J` or `D`. */
[[nodiscard]] char cellGlyph(CellKind kind) noexcept;

} // namespace game
