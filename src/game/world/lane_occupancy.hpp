#pragma once

#include "game/world/chunk.hpp"
#include "game/world/lanes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace game {

/** What stands in a lane cell, weakest first: mark() keeps the stronger of two kinds. */
enum class CellKind : std::uint8_t {
    Free,
    Hop,    // jumpable, top at or under ObstacleField::kHopMaxTop
    Hurdle, // jumpable, taller
    Dodge,  // not jumpable
};

/** True for Hop and Hurdle: the kinds a jump clears. */
[[nodiscard]] constexpr bool isJumpable(CellKind kind) noexcept {
    return kind == CellKind::Hop || kind == CellKind::Hurdle;
}

/**
 * One slot of the track as a 3 x kCells grid: a cell per lane (-1, 0, +1) and per metre from the
 * entry edge toward -z. The spawners write it through mark() and read it through at(); of() is the
 * validator that rasterises a chunk's own box colliders, and a kit chunk must come back allFree().
 */
class LaneOccupancy {
public:
    /** Cells along a slot: one per metre. */
    static constexpr std::size_t kCells{static_cast<std::size_t>(ChunkPrefab::kLength)};
    static_assert(static_cast<float>(kCells) == ChunkPrefab::kLength,
                  "a lane cell is exactly one metre: ChunkPrefab::kLength must be a whole number");

    /** An empty grid at the origin; use the zEnd constructor for a real slot. */
    LaneOccupancy() = default;
    /** An empty grid for a slot whose entry edge is `zEnd` (world, m). */
    explicit LaneOccupancy(float zEnd) noexcept;

    /**
     * Rasterises `prefab`'s box colliders into a grid at the origin as Dodge: a box counts in a
     * lane when it overlaps the lane's full width and rises above the floor there, at any height.
     * Never allocates.
     */
    [[nodiscard]] static LaneOccupancy of(const ChunkPrefab& prefab) noexcept;

    /**
     * Sets the cell (`lane`, `cell`) to `kind` unless the cell already holds something
     * stronger: Dodge beats Hurdle beats Hop beats Free. Out-of-range cells are ignored.
     */
    void mark(int lane, std::size_t cell, CellKind kind) noexcept;
    /** The cell (`lane`, `cell`); out-of-range reads as Dodge, so callers never step off. */
    [[nodiscard]] CellKind at(int lane, std::size_t cell) const noexcept;
    /** True when every cell is Free: the kit chunk invariant. */
    [[nodiscard]] bool allFree() const noexcept;

    /** World z of the center of `cell`: zEnd() - cell - 0.5, past the slot's far edge too. */
    [[nodiscard]] float zOfCell(std::size_t cell) const noexcept;
    /** The slot's entry edge, world m. */
    [[nodiscard]] float zEnd() const noexcept;

private:
    static constexpr float kBandHalfWidth{0.5F * kLaneWidth}; // m: the three bands tile the track

    /** Indexed [laneIndex(lane)][cell from the entry]. */
    std::array<std::array<CellKind, kCells>, kLaneCount> cells_{};
    float zEnd_{0.0F}; // entry edge, world m
};

} // namespace game
