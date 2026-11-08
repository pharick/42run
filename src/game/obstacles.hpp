#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "game/aabb.hpp"
#include "game/chunk.hpp"
#include "game/kit.hpp"
#include "game/lane_occupancy.hpp"
#include "game/track.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>

namespace game {

/** One spawnable obstacle, resolved from a KitObstacle by ObstacleField::create. */
struct ObstacleSpec {
    const KitAsset* asset{nullptr}; // borrowed from the Kit
    std::uint8_t lanes{1};          // lanes covered from the lower lane toward +x
    ObstacleContext context{ObstacleContext::Any};
    CellKind cellKind{CellKind::Dodge}; // Jump when the box top is within maxJumpTop
};

/** A placed obstacle; `live` false marks a free pool entry. */
struct Obstacle {
    math::Vec3 position;  // world, on the floor at its cell centre, m
    Aabb box;             // world, cached at spawn; what hit() tests
    std::uint8_t spec{0}; // index into the field's spec table
    int lane{0};          // the lower lane it covers (-1, 0, +1)
    std::size_t metre{0}; // cell index from its slot's entry edge
    float slotZEnd{0.0F}; // the slot it belongs to, world m; for occupancyOf
    bool live{false};
};

/**
 * One piece of a pattern, relative to the anchor lane (the lane the pattern leaves open) and the
 * anchor cell. `dLane` is never 0. When a piece would fall outside the three lanes, fill() tries
 * the mirrored pattern: every dLane negated and a two-lane piece shifted down one lane so it still
 * starts at its lower lane; a pattern that fits neither way is skipped for that anchor.
 */
struct PatternCell {
    int dLane;     // lanes from the anchor
    int dMetre;    // cells past the anchor cell, >= 0
    CellKind kind; // Jump or Dodge: the class of obstacle to put there
};

/** A spawn template: its pieces, its pick weight and the difficulty progress that unlocks it. */
struct PatternSpec {
    std::span<const PatternCell> cells;
    int weight;        // relative, drawn against the sum of the unlocked patterns
    float minProgress; // DifficultyTuning::progressAt below which the pattern is not drawn
    bool twoLanePiece; // the piece must be a two-lane kind (the low bar), else one-lane kinds only
};

inline constexpr std::array<PatternCell, 1> kSingleJump{
    {{.dLane = +1, .dMetre = 0, .kind = CellKind::Jump}}};
inline constexpr std::array<PatternCell, 1> kSingleDodge{
    {{.dLane = +1, .dMetre = 0, .kind = CellKind::Dodge}}};
inline constexpr std::array<PatternCell, 1> kLowBar{
    {{.dLane = +1, .dMetre = 0, .kind = CellKind::Jump}}};
inline constexpr std::array<PatternCell, 2> kDodgePair{
    {{.dLane = -1, .dMetre = 0, .kind = CellKind::Dodge},
     {.dLane = +1, .dMetre = 0, .kind = CellKind::Dodge}}};
inline constexpr std::array<PatternCell, 2> kJumpThenDodge{
    {{.dLane = +1, .dMetre = 0, .kind = CellKind::Jump},
     {.dLane = -1, .dMetre = 3, .kind = CellKind::Dodge}}};
inline constexpr std::size_t kPatternCount{5};
/** The table fill() draws from. */
inline constexpr std::array<PatternSpec, kPatternCount> kPatterns{{
    {.cells = kSingleJump, .weight = 40, .minProgress = 0.0F, .twoLanePiece = false},
    {.cells = kSingleDodge, .weight = 25, .minProgress = 0.0F, .twoLanePiece = false},
    {.cells = kLowBar, .weight = 15, .minProgress = 0.1F, .twoLanePiece = true},
    {.cells = kDodgePair, .weight = 12, .minProgress = 0.3F, .twoLanePiece = false},
    {.cells = kJumpThenDodge, .weight = 8, .minProgress = 0.5F, .twoLanePiece = false},
}};

/** What shapes the spawn rhythm; the defaults are the shipped game. */
struct SpawnTuning {
    float openingMeters{30.0F}; // nothing spawns nearer the start line than this; on restart
    float minGapSeconds{1.0F};  // between patterns, times the run speed
    std::size_t minGapCells{6}; // floor of the gap: a lane change at speed
};

/**
 * Obstacles as pooled objects on the lane grid. fill() lays patterns into freshly placed slots
 * so that every pattern leaves its anchor lane open and consecutive patterns sit at least a
 * speed-scaled gap apart: a run is solvable by construction. tick() retires what the player has
 * passed, hit() tests the player box, occupancyOf() is the grid the coin spawner reads. The
 * spawnable kinds come from the kit's `obstacle` lines; nothing here names an asset.
 */
class ObstacleField {
public:
    static constexpr std::size_t kMaxSpecs{16};
    static constexpr std::size_t kPoolSize{64};
    static constexpr std::size_t kRampMargin{1}; // cells kept clear before and after a ramp
    static constexpr std::uint32_t kSeedSalt{
        0x9E3779B9U}; // xor with the run seed; not the coin stream

    /**
     * Builds the spec table from kit.obstacles(): resolves each asset and mesh, classifies it
     * Jump when its box top is at most `maxJumpTop` above its base, else Dodge; `seed` starts the
     * RNG. Prints the reason and returns nullopt when an asset or mesh is missing, when there are
     * more than kMaxSpecs, or when no Jump kind or no Dodge kind exists (patterns could not be
     * filled).
     */
    [[nodiscard]] static std::optional<ObstacleField> create(const Kit& kit, SpawnTuning tuning,
                                                             float maxJumpTop, std::uint32_t seed);

    /** Takes the rhythm for the next fill; the opening applies from the next reset. */
    void setTuning(const SpawnTuning& tuning) noexcept;
    /** Re-classifies every spec Jump or Dodge against `maxJumpTop`, m. */
    void setMaxJumpTop(float maxJumpTop) noexcept;

    /** Empties the pool, frontier 0, reseeds from `seed` ^ kSeedSalt. */
    void reset(std::uint32_t seed) noexcept;
    /**
     * Spawns into every slot beyond the frontier. Walks the cells from the entry edge; a cell is
     * a candidate when it is past kOpeningMeters, off the ramp and its margin, and at least
     * gapCells(speed) past the previous pattern; each candidate fires with probability `density`
     * (0..1), draws a pattern unlocked at `progress` (0..1), an anchor lane and a spec per piece
     * matching the slot's context, and places the pieces. One draw sequence per candidate, so the
     * same seed lays the same field. Never allocates.
     */
    void fill(std::span<const PlacedChunk> slots, float speed, float progress,
              float density) noexcept;
    /** Retires obstacles Track::kRecycleMargin behind `playerZ`. */
    void tick(float playerZ) noexcept;
    /** The first live obstacle whose box overlaps `playerBox`, or null. Never allocates. */
    [[nodiscard]] const Obstacle* hit(const Aabb& playerBox) const noexcept;
    /** The slot's grid as the live obstacles fill it, built with mark(); no geometry involved. */
    [[nodiscard]] LaneOccupancy occupancyOf(const PlacedChunk& slot) const noexcept;

    /** All pool entries, live or not; callers skip `live == false`. */
    [[nodiscard]] std::span<const Obstacle> items() const noexcept;
    /** The resolved kinds, in kit order. */
    [[nodiscard]] std::span<const ObstacleSpec> specs() const noexcept;
    [[nodiscard]] const ObstacleSpec& specOf(const Obstacle& o) const noexcept;
    /** Model matrix of a live obstacle: translate to its position, no rotation, unit scale. */
    [[nodiscard]] static math::Mat4 transformOf(const Obstacle& o) noexcept;
    [[nodiscard]] std::size_t liveCount() const noexcept;

    /** Cells between patterns at `speed` m/s: max(minGapCells, ceil(speed * minGapSeconds)). */
    [[nodiscard]] std::size_t gapCells(float speed) const noexcept;
    /** Outdoor for a prefab tagged `outdoor`, else Indoor. */
    [[nodiscard]] static ObstacleContext contextOf(const ChunkPrefab& prefab) noexcept;

private:
    ObstacleField(std::array<ObstacleSpec, kMaxSpecs> specs, std::size_t specCount,
                  SpawnTuning tuning, std::uint32_t seed) noexcept;

    /** Fills one slot: the per-slot half of fill(), same draws, same rules. */
    void fillSlot(const PlacedChunk& slot, float speed, float progress, float density) noexcept;
    /** Marks every lane of the cells a ramp and its kRampMargin cover, so fits() never lands there.
     */
    static void markRamp(LaneOccupancy& plan, const ChunkPrefab& prefab) noexcept;
    /**
     * The lower lane of a piece: the anchor plus `dLane`, negated when `mirrored`; a two-lane piece
     * on the negative side moves down one more so it still starts at its lower lane.
     */
    [[nodiscard]] static int pieceLane(int anchorLane, const PatternCell& cell, bool mirrored,
                                       std::uint8_t lanes) noexcept;
    /** True when every piece of `cells` lands in a lane and on Free cells of `plan`. */
    [[nodiscard]] static bool fits(std::span<const PatternCell> cells, int anchorLane,
                                   std::size_t anchorMetre, bool mirrored, std::uint8_t lanes,
                                   const LaneOccupancy& plan) noexcept;
    /** Returns cellKind for the asset based on its box top and `maxJumpTop`. */
    [[nodiscard]] static CellKind kindFor(const KitAsset& asset, float maxJumpTop) noexcept;
    /**
     * Places one obstacle of `spec` with its lower lane at `lane`, cell `metre` of `slot`: the
     * grid-to-world step (x from the lane, z from the cell centre, y from the floor, the box from
     * the asset bounds) and the marks in `plan`. False when the pool is full.
     */
    [[nodiscard]] bool place(std::uint8_t spec, int lane, std::size_t metre,
                             const PlacedChunk& slot, LaneOccupancy& plan) noexcept;
    /**
     * A spec index of class `wanted`, with `lanes` lanes, allowed in `context` (its own context
     * Any or equal), drawn uniformly; nullopt when none qualifies.
     */
    [[nodiscard]] std::optional<std::uint8_t> rollSpec(CellKind wanted, std::uint8_t lanes,
                                                       ObstacleContext context) noexcept;
    /** A pattern index by weight among those unlocked at `progress`. */
    [[nodiscard]] std::size_t rollPattern(float progress) noexcept;
    [[nodiscard]] Obstacle* takeFree() noexcept;

    SpawnTuning tuning_;
    std::array<ObstacleSpec, kMaxSpecs> specs_{};
    std::size_t specCount_{0};
    std::array<Obstacle, kPoolSize> pool_{};
    std::mt19937 rng_;
    float frontier_{0.0F}; // zStart of the farthest slot filled, m
    float clearBeforeZ_;   // world m; no cell centre spawns at a z above this
};

} // namespace game
