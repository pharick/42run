#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "game/play/obstacles.hpp"
#include "game/world/aabb.hpp"
#include "game/world/track.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <string_view>

namespace game {

inline constexpr std::string_view kCoinAsset{"coin"}; // the one pickup, by its kit name

/** One pooled coin; `live` false marks a free pool entry. */
struct Collectible {
    math::Vec3 position; // world rest position, m
    float phase{0.0F};   // spin and hover offset, radians
    bool apex{false};    // the top coin of an arc: only a jump over the obstacle reaches it
    bool live{false};
};

/** What one collect() took. */
struct Collected {
    int coins{0};     // how many
    bool apex{false}; // one of them was the top of an arc
};

/** How the player moves on a stretch: what its coins are laid along. */
struct RunShape {
    float speed{8.0F};        // m/s along the track
    float jumpHeight{1.25F};  // m at the apex
    float jumpDuration{0.6F}; // seconds from takeoff to landing
    float laneEase{10.0F};    // 1/s, the rate of the lane change
};

/**
 * The coins and the score. fill() lays them in lines: one coin a metre along a lane, for many
 * metres, then a gap. Where a line meets a hop or a hurdle it rises over it along the jump's own
 * parabola, so the jump that clears the obstacle takes the whole arc. A line changes to the next
 * lane along the lane change's own curve, to pass an obstacle a jump cannot clear and now and
 * then by choice. collect() takes what the player box meets, tick() animates the live coins and
 * plays a pop where one was taken.
 */
class CollectibleField {
public:
    static constexpr std::size_t kPoolSize{128};
    static constexpr std::size_t kMaxPops{8};      // the oldest is dropped
    static constexpr int kLineMin{8};              // coins in a line, at the least
    static constexpr int kLineMax{24};             // and at the most
    static constexpr int kStraightMin{4};          // cells a line keeps its lane between two shifts
    static constexpr int kStraightMax{10};         // and at the most
    static constexpr int kGapMin{4};               // free cells between two lines
    static constexpr int kGapMax{14};              // and at the most
    static constexpr int kLeadOut{2};              // cells a line is clear of a Dodge before it
    static constexpr int kMaxShift{8};             // cells a lane change may take, at the most
    static constexpr int kAfterShift{2};           // coins a line still lays in its new lane
    static constexpr float kShiftSettle{3.0F};     // lane-ease time constants a shift is given
    static constexpr float kHeight{1.0F};          // m above the floor, a coin on the ground
    static constexpr float kRadius{0.3F};          // m, pickup sphere
    static constexpr float kSpinRate{3.0F};        // radians/s about y
    static constexpr float kHoverAmplitude{0.05F}; // m
    static constexpr float kHoverRate{4.0F};       // radians/s
    static constexpr float kPhaseStep{0.7F};       // radians between neighbours in a line
    static constexpr float kPopDuration{0.25F};    // seconds
    static constexpr float kPopRise{1.5F};         // m a taken coin climbs
    static constexpr float kPopSpinRate{20.0F};    // radians/s about y
    static constexpr float kPopEndScale{0.1F};     // scale at the end of the pop

    /**
     * A pickup in flight: where it was taken, which mesh, how old. It travels with the player,
     * so its z is kept as a distance from the player and an origin rebase does not touch it.
     */
    struct Pop {
        math::Vec3 position; // x and y world, as drawn at the pickup; z is m from the player
        AssetId mesh{};
        float angle{0.0F}; // radians about y at the pickup
        float age{0.0F};   // seconds since the pickup
    };

    /**
     * Resolves kCoinAsset in `kit`. Prints the reason and returns nullopt when it is missing.
     */
    [[nodiscard]] static std::optional<CollectibleField> create(const Kit& kit, std::uint32_t seed);

    /**
     * Empties the pool and the pops, score 0, clock 0, frontier 0, the trail at the start of a
     * gap, and reseeds the line RNG.
     */
    void reset(std::uint32_t seed) noexcept;
    /**
     * Lays coins into every slot beyond the frontier that has the slot after it in `slots`, in
     * the order the player meets them, and moves the frontier. The slot after it is needed
     * because an arc starts rising before its obstacle and a line looks ahead for what it must
     * pass. The coins follow the player's own path at `run`: its jump over the hops and hurdles
     * of their lane, its lane change between two lanes. A full pool drops coins, not the line.
     * Never allocates.
     */
    void fill(std::span<const PlacedChunk> slots, const ObstacleField& obstacles,
              const RunShape& run) noexcept;
    /** Advances the clock and the pops; retires items kRecycleMargin behind `playerZ`. */
    void tick(float deltaTime, float playerZ) noexcept;
    /**
     * Takes every live coin whose sphere meets `playerBox`; each is one point of score and
     * starts a pop, placed from the middle of the box in z.
     */
    Collected collect(const Aabb& playerBox) noexcept;
    /** Adds `dz` to every item and the frontier, m; an origin rebase. Never allocates. */
    void rebaseOrigin(float dz) noexcept;

    /** All pool entries, live or not; callers skip `live == false`. */
    [[nodiscard]] std::span<const Collectible> items() const noexcept;
    /** Model matrix of a live item: rest position plus this clock's hover, spinning about y. */
    [[nodiscard]] math::Mat4 transformOf(const Collectible& item) const noexcept;
    /** The running pops, in the order the items were taken. */
    [[nodiscard]] std::span<const Pop> pops() const noexcept;
    /**
     * Model matrix of a pop for a player drawn at `playerZ`: it keeps its distance from the
     * player and, evenly over its life, climbs kPopRise and shrinks to kPopEndScale, spinning
     * at kPopSpinRate.
     */
    [[nodiscard]] static math::Mat4 transformOf(const Pop& pop, float playerZ) noexcept;

    /** The coins taken since reset. */
    [[nodiscard]] int score() const noexcept;
    [[nodiscard]] std::size_t liveCount() const noexcept;
    [[nodiscard]] std::size_t popCount() const noexcept;
    /** The coin's mesh. */
    [[nodiscard]] AssetId mesh() const noexcept;

    /**
     * How far above a coin on the ground a coin `distance` metres along z from a jumpable
     * obstacle's centre sits: the jump's parabola centred on the obstacle, 0 beyond its ends.
     */
    [[nodiscard]] static float liftAt(float distance, const RunShape& run) noexcept;
    /**
     * Where between two lanes a coin `distance` metres after a shift began sits, 1 still in the
     * old lane and 0 in the new one: the lane change's exponential ease at the run's speed.
     */
    [[nodiscard]] static float shiftLeft(float distance, const RunShape& run) noexcept;
    /** How many cells a shift takes at `run`: kShiftSettle time constants, 1 to kMaxShift. */
    [[nodiscard]] static int shiftCells(const RunShape& run) noexcept;

private:
    CollectibleField(AssetId mesh, std::uint32_t seed) noexcept;

    /** Two neighbouring slots as one strip of cells, counted from the first one's entry edge. */
    struct Strip;

    /** Lays the coins of `slot`, a cell at a time, moving the trail along. */
    void lay(const PlacedChunk& slot, const Strip& strip, const ObstacleField& obstacles,
             const RunShape& run) noexcept;
    /**
     * Spends a cell of the gap, or starts a line at `cell` in a lane with room to run. Returns
     * true when a line starts here.
     */
    [[nodiscard]] bool startLine(const Strip& strip, std::size_t cell) noexcept;
    /** Ends the line and draws the gap before the next one. */
    void endLine() noexcept;
    /**
     * Decides what the line does at `cell` while it is in its lane: it ends when a Dodge is
     * within kLeadOut cells, and begins a shift to pass one further ahead or when its straight
     * stretch is over. Returns false when the line ended.
     */
    [[nodiscard]] bool steer(const Strip& strip, std::size_t cell, const ObstacleField& obstacles,
                             const RunShape& run) noexcept;
    /**
     * Lays the line's coin of `cell`: on the lane change's curve when `shifting`, else in its
     * lane with the lift of the arcs over it. Moves the trail on, and ends the line after its
     * last coin.
     */
    void place(const PlacedChunk& slot, const Strip& strip, std::size_t cell,
               const ObstacleField& obstacles, const RunShape& run, bool shifting) noexcept;
    /**
     * True when a shift from `cell` may go to the lane `target`: both lanes free for the whole
     * shift, no arc over it, and the new lane clear of a Dodge after it.
     */
    [[nodiscard]] bool opensTo(int target, const Strip& strip, std::size_t cell,
                               const ObstacleField& obstacles, const RunShape& run) const noexcept;
    /** The lane next to the trail's that a shift from `cell` may go to, or kNoLane. */
    [[nodiscard]] int shiftTarget(const Strip& strip, std::size_t cell,
                                  const ObstacleField& obstacles, const RunShape& run) noexcept;
    /** A whole number from `least` to `most`, from the line RNG. */
    [[nodiscard]] int roll(int least, int most) noexcept;
    /** The first dead pool entry, or null when the pool is full. */
    [[nodiscard]] Collectible* takeFree() noexcept;

    static constexpr int kNoLane{99}; // no lane to shift to

    AssetId mesh_{};
    std::array<Collectible, kPoolSize> pool_{};
    std::array<Pop, kMaxPops> pops_{};
    std::size_t popCount_{0};
    std::mt19937 rng_;
    float frontier_{0.0F}; // zStart of the farthest slot filled, m
    float clock_{0.0F};    // seconds since reset
    int score_{0};

    // The trail: where the spawner is in its line or its gap. Counted in cells, never in
    // metres of the world, so an origin rebase does not move it.
    int lane_{0};          // the line's lane; while a shift runs, the lane it goes to
    int lineLeft_{0};      // coins still to lay in this line; 0 in a gap
    int gapLeft_{kGapMin}; // cells still to skip before the next line
    int straightLeft_{0};  // cells until the line may change lane by choice
    int shiftFrom_{0};     // the lane the running shift left
    int shiftStep_{0};     // coins laid in the running shift
    int shiftLength_{0};   // coins the running shift takes; 0 when none runs
    int laid_{0};          // coins laid in this line so far: the phase of the next
};

} // namespace game
