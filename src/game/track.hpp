#pragma once

#include "game/chunk.hpp"
#include "game/generator.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace game {

/* PlacedChunk */

/**
 * One slot of the track ring: a prefab laid over [zStart - ChunkPrefab::kLength, zStart], the
 * track running toward -z.
 */
struct PlacedChunk {
    float zStart{0.0F};                 // entry edge, m
    const ChunkPrefab* prefab{nullptr}; // borrowed from the library; null until reset(Generator&)

    /** The far edge, zStart - ChunkPrefab::kLength. */
    [[nodiscard]] float zEnd() const noexcept;
    /** True for z in [zEnd, zStart). */
    [[nodiscard]] bool contains(float z) const noexcept;
};

/* Track */

/**
 * A ring of kChunkCount slots that follows the player down -z: a slot the player has passed by
 * kRecycleMargin moves to the front and takes the generator's next prefab. Never allocates.
 */
class Track {
public:
    static constexpr std::size_t kChunkCount{9};
    static constexpr float kRecycleMargin{6.0F}; // m behind the player before a slot recycles

    /** The ring laid out from z 0 backwards with no prefabs. */
    Track() noexcept;

    /** Relays the geometry from z 0 and keeps the prefabs (tests). */
    void reset() noexcept;
    /** Relays the geometry from z 0 and fills every slot from `generator`. */
    void reset(Generator& generator) noexcept;

    /**
     * Recycles slots the player at `playerZ` has passed, keeping their prefabs; returns how many
     * (tests).
     */
    int update(float playerZ) noexcept;
    /**
     * Recycles slots the player at `playerZ` has passed, each taking the next prefab; returns how
     * many.
     */
    int update(float playerZ, Generator& generator) noexcept;

    /** The slots in ring order, not z order. */
    [[nodiscard]] std::span<const PlacedChunk, kChunkCount> chunks() const noexcept;
    /** zEnd of the farthest slot, m. */
    [[nodiscard]] float frontZ() const noexcept;
    /** zStart of the nearest slot, m. */
    [[nodiscard]] float backZ() const noexcept;
    /** True when some slot contains `z`. */
    [[nodiscard]] bool covers(float z) const noexcept;
    /** The slot containing `z`, or null. */
    [[nodiscard]] const PlacedChunk* chunkAt(float z) const noexcept;

private:
    /**
     * Recycles the head slot to the front while `playerZ` is past it; with a generator each
     * recycled slot takes the next prefab, without one only the geometry moves. Returns the count.
     */
    int advance(float playerZ, Generator* generator) noexcept;
    /**
     * Lays the ring out from z 0 backwards; with a generator every slot also takes the next prefab.
     */
    void refill(Generator* generator) noexcept;

    std::array<PlacedChunk, kChunkCount> chunks_{};
    std::size_t headIndex_{0};
};

} // namespace game
