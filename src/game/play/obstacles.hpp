#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "game/play/pattern.hpp"
#include "game/play/run_shape.hpp"
#include "game/world/aabb.hpp"
#include "game/world/chunk.hpp"
#include "game/world/kit.hpp"
#include "game/world/lane_occupancy.hpp"
#include "game/world/track.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>

namespace game {

/** One spawnable obstacle, resolved from a KitObstacle by ObstacleField::create. One lane wide. */
struct ObstacleSpec {
    const KitAsset* asset{nullptr}; // borrowed from the Kit
    ObstacleContext context{ObstacleContext::Any};
    CellKind cellKind{CellKind::Dodge}; // from the box top: see kindFor
};

/** A placed obstacle; `live` false marks a free pool entry. */
struct Obstacle {
    math::Vec3 position;  // world, on the floor at its cell centre, m
    Aabb box;             // world, cached at spawn; what hit() tests
    std::uint8_t spec{0}; // index into the field's spec table
    int lane{0};          // -1, 0, +1
    std::size_t metre{0}; // cell index from its slot's entry edge
    float slotZEnd{0.0F}; // the slot it belongs to, world m; for occupancyOf
    bool live{false};
    bool spent{false};  // stumbled on: hit() passes it by
    float fallen{0.0F}; // 0 upright to 1 flat on the floor; only a spent one falls
};

/** What shapes the spawn rhythm and what it lays; the scalar defaults are the shipped game. */
struct SpawnTuning {
    float openingMeters{30.0F};   // nothing spawns nearer the start line than this; on restart
    float difficultyWindow{0.4F}; // reach of a pattern's difficulty around the ramp progress
    PatternSet patterns;          // the `pattern` lines of the tuning file; empty spawns nothing
};

/**
 * Obstacles as pooled objects on the lane grid. fill() stamps patterns into freshly placed slots
 * so that every pattern keeps a passable lane (the parser's rule) and consecutive stamps sit at
 * least the gap the earlier one asked for apart, scaled by speed. tick() retires what the
 * player has passed, hit() tests the player box, spend() takes one out of that test,
 * occupancyOf() is the grid the coin spawner reads. The spawnable kinds come from the kit's
 * `obstacle` lines; nothing here names an asset.
 */
class ObstacleField {
public:
    static constexpr std::size_t kMaxSpecs{16};
    static constexpr std::size_t kPoolSize{64};
    static constexpr std::size_t kRampMargin{
        1};                                   // cells kept clear before a ramp, and at least after
    static constexpr float kHopMaxTop{0.75F}; // m; a jumpable top at or under it is a hop
    static constexpr float kTipTime{0.3F};    // seconds a spent obstacle takes to fall flat
    static constexpr std::uint32_t kSeedSalt{
        0x9E3779B9U}; // xor with the run seed; not the coin stream

    /**
     * Builds the spec table from kit.obstacles(): resolves each asset and classifies it by its
     * box top, Dodge above `maxJumpTop`, else Hop up to kHopMaxTop, else Hurdle; `seed` starts
     * the RNG. Prints the reason and returns nullopt when an asset is missing, when there are
     * more than kMaxSpecs, or when the kit has no jumpable kind (Hop or Hurdle) or no Dodge kind.
     * A kit may lack hops or lack hurdles: a pattern cell of a class with no kind is dropped.
     */
    [[nodiscard]] static std::optional<ObstacleField> create(const Kit& kit, SpawnTuning tuning,
                                                             float maxJumpTop, std::uint32_t seed);

    /**
     * Takes the window and the patterns for the next fill; the opening applies from the next
     * reset.
     */
    void setTuning(const SpawnTuning& tuning) noexcept;
    /** Re-classifies every spec Jump or Dodge against `maxJumpTop`, m. */
    void setMaxJumpTop(float maxJumpTop) noexcept;

    /** Empties the pool, frontier 0, reseeds from `seed` ^ kSeedSalt. */
    void reset(std::uint32_t seed) noexcept;
    /**
     * Spawns into every slot beyond the frontier. Walks the cells from the entry edge; a cell is
     * a candidate when it is past the opening, off the ramp and its margin, and past the gap the
     * previous stamp asked for (gapCellsAfter at `run.speed`); each candidate fires with
     * probability `density` (0..1), draws a pattern weighted by how near its difficulty is to
     * `progress` (0..1) and, when its j, J and D cells all land on free cells inside the slot,
     * a spec per cell matching the slot's context, and places them row by row. After the top
     * of a rising ramp runUpCells(run) cells stay clear, so the jump over the first obstacle
     * there starts on level floor. One draw sequence per candidate, so the same seed lays the
     * same field. Never allocates.
     */
    void fill(std::span<const PlacedChunk> slots, const RunShape& run, float progress,
              float density) noexcept;
    /** Retires obstacles Track::kRecycleMargin behind `playerZ`. */
    void tick(float playerZ) noexcept;
    /**
     * Adds `dz` to every stored world z, m: positions, boxes, slot ends, the frontier and the
     * gap mark. An origin rebase; call with the same `dz` as Track::rebaseOrigin. Never allocates.
     */
    void rebaseOrigin(float dz) noexcept;
    /**
     * The first live obstacle, not spent, whose box overlaps `playerBox`, or null. Never
     * allocates.
     */
    [[nodiscard]] const Obstacle* hit(const Aabb& playerBox) const noexcept;
    /**
     * Marks `obstacle`, one of items(), as stumbled on: hit() no longer reports it, and
     * settle() tips it over. It stays live, drawn and in the grid until it is retired.
     */
    void spend(const Obstacle& obstacle) noexcept;
    /** Advances the fall of every spent obstacle by `deltaTime` seconds. Never allocates. */
    void settle(float deltaTime) noexcept;
    /** The slot's grid as the live obstacles fill it, built with mark(); no geometry involved. */
    [[nodiscard]] LaneOccupancy occupancyOf(const PlacedChunk& slot) const noexcept;

    /** All pool entries, live or not; callers skip `live == false`. */
    [[nodiscard]] std::span<const Obstacle> items() const noexcept;
    /** The resolved kinds, in kit order. */
    [[nodiscard]] std::span<const ObstacleSpec> specs() const noexcept;
    [[nodiscard]] const ObstacleSpec& specOf(const Obstacle& o) const noexcept;
    /**
     * Model matrix of a live obstacle: at its position, upright, unit scale. A spent one is
     * tipped by `fallen` about the far bottom edge of its box, away from the player: a quarter
     * turn at 1, slow at first as a thing falls.
     */
    [[nodiscard]] static math::Mat4 transformOf(const Obstacle& o) noexcept;
    [[nodiscard]] std::size_t liveCount() const noexcept;

    /**
     * Cells kept clear after the top of a rising ramp: half a jump's length at `run`, rounded
     * up, and at least kRampMargin. A jump taken on the ramp starts from a lower floor and
     * cannot clear what stands on the upper one, so the takeoff must be past the top.
     */
    [[nodiscard]] static std::size_t runUpCells(const RunShape& run) noexcept;
    /** Free cells `pattern` asks for after its last row at `speed` m/s: ceil(speed * gapSeconds).
     */
    [[nodiscard]] static std::size_t gapCellsAfter(const Pattern& pattern, float speed) noexcept;
    /** Outdoor for a prefab tagged `outdoor`, else Indoor. */
    [[nodiscard]] static ObstacleContext contextOf(const ChunkPrefab& prefab) noexcept;
    /**
     * True when every j, J or D cell of `pattern` stamped at cell `metre` lands on a Free cell of
     * `plan` and its last row is still inside the slot. Never prints.
     */
    [[nodiscard]] static bool fits(const Pattern& pattern, std::size_t metre,
                                   const LaneOccupancy& plan) noexcept;

private:
    ObstacleField(std::array<ObstacleSpec, kMaxSpecs> specs, std::size_t specCount,
                  SpawnTuning tuning, std::uint32_t seed) noexcept;

    /** Fills one slot: the per-slot half of fill(), same draws, same rules. */
    void fillSlot(const PlacedChunk& slot, const RunShape& run, float progress,
                  float density) noexcept;
    /**
     * Marks every lane of the cells a ramp covers, kRampMargin cells before it and, after it,
     * `runUp` cells when it rises and kRampMargin when it falls, so fits() never lands there.
     * Cut at the slot's two ends.
     */
    static void markRamp(LaneOccupancy& plan, const ChunkPrefab& prefab,
                         std::size_t runUp) noexcept;
    /**
     * Places every j, J and D cell of `pattern` from cell `metre` on, a spec per cell for
     * `context`; a cell with no spec of its class is dropped. False when the pool ran out.
     */
    [[nodiscard]] bool stamp(const Pattern& pattern, std::size_t metre, const PlacedChunk& slot,
                             ObstacleContext context, LaneOccupancy& plan) noexcept;
    /** Dodge above `maxJumpTop`, else Hop up to kHopMaxTop, else Hurdle; box top in m. */
    [[nodiscard]] static CellKind kindFor(const KitAsset& asset, float maxJumpTop) noexcept;
    /**
     * Places one obstacle of `spec` in `lane` at cell `metre` of `slot`: the grid-to-world step
     * (x from the lane, z from the cell centre, y from the floor, the box from the asset bounds)
     * and the mark in `plan`. False when the pool is full.
     */
    [[nodiscard]] bool place(std::uint8_t spec, int lane, std::size_t metre,
                             const PlacedChunk& slot, LaneOccupancy& plan) noexcept;
    /**
     * A spec index of class `wanted` allowed in `context` (its own context Any or equal), drawn
     * uniformly; nullopt when none qualifies.
     */
    [[nodiscard]] std::optional<std::uint8_t> rollSpec(CellKind wanted,
                                                       ObstacleContext context) noexcept;
    /**
     * An index into tuning_.patterns, drawn by weight scaled with a triangular window around
     * `progress`: weight * max(0, 1 - |difficulty - progress| / difficultyWindow). When nothing is
     * inside the window every pattern counts at its base weight. Nullopt when no weight is left.
     * Always consumes one RNG draw.
     */
    [[nodiscard]] std::optional<std::size_t> rollPattern(float progress) noexcept;
    [[nodiscard]] Obstacle* takeFree() noexcept;

    SpawnTuning tuning_;
    std::array<ObstacleSpec, kMaxSpecs> specs_{};
    std::size_t specCount_{0};
    std::array<Obstacle, kPoolSize> pool_{};
    std::mt19937 rng_;
    float frontier_{0.0F}; // zStart of the farthest slot filled, m
    float clearBeforeZ_;   // world m; no cell centre spawns at a z at or above this
};

} // namespace game
