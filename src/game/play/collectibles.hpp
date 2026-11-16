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

/** A pickup kind; also the index into the value, weight, asset and mesh tables. */
enum class CollectibleKind : std::uint8_t {
    Coin,
    Tea,
    Flower,
    Emblem,
};

inline constexpr std::size_t kCollectibleKindCount{4};
inline constexpr std::array<std::string_view, kCollectibleKindCount> kCollectibleAssets{
    "coin", "thai_tea", "thai_flower", "royal_emblem"};
inline constexpr std::array<int, kCollectibleKindCount> kCollectibleValues{1, 2, 3, 10};  // points
inline constexpr std::array<int, kCollectibleKindCount> kCollectibleWeights{40, 6, 3, 1}; // per row

/** One pooled pickup; `live` false marks a free pool entry. */
struct Collectible {
    math::Vec3 position; // world rest position, m
    CollectibleKind kind{CollectibleKind::Coin};
    float phase{0.0F}; // spin/hover offset, radians
    bool live{false};
};

/**
 * Pickups and score: fills freshly placed slots with rows in free lanes, collects what the player
 * box meets, animates live items and plays a pop where one was taken.
 */
class CollectibleField {
public:
    static constexpr std::size_t kPoolSize{128};
    static constexpr std::size_t kMaxPops{8};      // the oldest is dropped
    static constexpr int kRowsPerChunk{3};         // candidate segments of 4 m
    static constexpr int kRowLength{3};            // items per row
    static constexpr float kRowSpacing{1.0F};      // m between items along -z
    static constexpr int kRowChance{60};           // percent that a segment gets a row
    static constexpr float kHeight{1.0F};          // m above the floor
    static constexpr float kRadius{0.3F};          // m, pickup sphere
    static constexpr float kSpinRate{3.0F};        // radians/s about y
    static constexpr float kHoverAmplitude{0.05F}; // m
    static constexpr float kHoverRate{4.0F};       // radians/s
    static constexpr float kPhaseStep{0.7F};       // radians between row neighbours
    static constexpr float kPopDuration{0.15F};    // seconds
    static constexpr float kPopScale{1.6F};        // scale at the end of the pop
    static constexpr std::size_t kSegmentCells{4}; // cells per candidate segment

    /** A pickup in flight: where it was, which mesh, how old. */
    struct Pop {
        math::Vec3 position; // world, m
        AssetId mesh{};
        float age{0.0F}; // seconds since the pickup
    };

    /**
     * Resolves kCollectibleAssets in `kit`.
     * Prints the reason and returns nullopt when one is missing.
     */
    [[nodiscard]] static std::optional<CollectibleField> create(const Kit& kit, std::uint32_t seed);

    /** Empties the pool and the pops, score 0, clock 0, frontier 0, reseeds the row RNG. */
    void reset(std::uint32_t seed) noexcept;
    /**
     * Spawns rows into every slot whose zStart lies beyond the frontier (the slots that got a
     * prefab since the last call) and moves the frontier. Skips full pools. Never allocates.
     */
    void fill(std::span<const PlacedChunk> slots, const ObstacleField& obstacles) noexcept;
    /** Advances the clock and the pops; retires items kRecycleMargin behind `playerZ`. */
    void tick(float deltaTime, float playerZ) noexcept;
    /** Takes every live item whose sphere meets `playerBox`; returns the points gained. */
    int collect(const Aabb& playerBox) noexcept;
    /** Adds `dz` to every item, pop and the frontier, m; an origin rebase. Never allocates. */
    void rebaseOrigin(float dz) noexcept;

    /** All pool entries, live or not; callers skip `live == false`. */
    [[nodiscard]] std::span<const Collectible> items() const noexcept;
    /** Model matrix of a live item: rest position plus this clock's hover, spinning about y. */
    [[nodiscard]] math::Mat4 transformOf(const Collectible& item) const noexcept;
    /** The running pops, in the order the items were taken. */
    [[nodiscard]] std::span<const Pop> pops() const noexcept;
    /** Model matrix of a pop: its snapshot position, scaled up to kPopScale with its age. */
    [[nodiscard]] static math::Mat4 transformOf(const Pop& pop) noexcept;

    [[nodiscard]] int score() const noexcept;
    [[nodiscard]] std::size_t liveCount() const noexcept;
    [[nodiscard]] std::size_t popCount() const noexcept;
    [[nodiscard]] AssetId meshOf(CollectibleKind kind) const noexcept;

private:
    CollectibleField(std::array<AssetId, kCollectibleKindCount> meshes,
                     std::uint32_t seed) noexcept;

    /** Lays one row of `kind` in `lane` starting at world `zNear`, on the slot's floor. */
    void spawnRow(const PlacedChunk& slot, int lane, float zNear, CollectibleKind kind) noexcept;
    /** The next weighted kind from the row RNG. */
    [[nodiscard]] CollectibleKind rollKind() noexcept;
    /** The first dead pool entry, or null when the pool is full. */
    [[nodiscard]] Collectible* takeFree() noexcept;

    std::array<AssetId, kCollectibleKindCount> meshes_{};
    std::array<Collectible, kPoolSize> pool_{};
    std::array<Pop, kMaxPops> pops_{};
    std::size_t popCount_{0};
    std::mt19937 rng_;
    float frontier_{0.0F}; // zStart of the farthest slot filled, m
    float clock_{0.0F};    // seconds since reset
    int score_{0};
};

} // namespace game
