#pragma once

#include "game/chunk.hpp"
#include "game/lanes.hpp"
#include "game/track.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace game {

/** What stands in a lane cell: nothing, an obstacle the player can jump, or one to dodge. */
enum class CellKind : std::uint8_t {
    Free,
    Jump,
    Dodge,
};

/**
 * One slot of the track as a 3 x kMeters grid: a cell per lane (-1, 0, +1) and per metre from the
 * entry edge toward -z. The spawners write it through mark() and read it through at(); of() is the
 * validator that rasterises a chunk's own box colliders, and a kit chunk must come back allFree().
 */
class LaneOccupancy {
public:
    static constexpr std::size_t kMeters{
        static_cast<std::size_t>(ChunkPrefab::kLength)}; // one cell per metre
    static_assert(static_cast<float>(kMeters) == ChunkPrefab::kLength,
                  "a lane cell is exactly one metre: ChunkPrefab::kLength must be a whole number");

    /** An empty grid at the origin; use the zEnd constructor for a real slot. */
    LaneOccupancy() = default;
    /** An empty grid for a slot whose entry edge is `zEnd` (world, m). */
    explicit LaneOccupancy(float zEnd) noexcept;

    /**
     * Rasterises `slot`'s box colliders into the grid as Dodge: a box counts in a lane when it
     * overlaps the player-wide band around the lane centre and stands between the floor and the
     * player's head there. A slot without a prefab is empty. Never allocates.
     */
    [[nodiscard]] static LaneOccupancy of(const PlacedChunk& slot) noexcept;

    /**
     * Sets the cell at (`lane`, `metre`) to `kind` unless the cell already holds something
     * stronger: Dodge beats Jump beats Free. Out-of-range cells are ignored.
     */
    void mark(int lane, std::size_t metre, CellKind kind) noexcept;
    /** The cell at (`lane`, `metre`); out-of-range reads as Dodge, so callers never step off. */
    [[nodiscard]] CellKind at(int lane, std::size_t metre) const noexcept;
    /** True when every cell is Free: the kit chunk invariant. */
    [[nodiscard]] bool allFree() const noexcept;

    /** World z of the centre of cell `metre`: zEnd() - metre - 0.5. */
    [[nodiscard]] float zOfCell(std::size_t metre) const noexcept;
    /** The slot's entry edge, world m. */
    [[nodiscard]] float zEnd() const noexcept;

private:
    static constexpr float kBandHalfWidth{0.45F}; // m, player half-width plus a margin (of only)

    /** Indexed [laneIndex(lane)][metre from the entry]. */
    std::array<std::array<CellKind, kMeters>, kLaneCount> cells_{};
    float zEnd_{0.0F}; // entry edge, world m
};

} // namespace game
