#include "game/play/obstacles.hpp"

#include "engine/math/transform.hpp"
#include "game/world/lanes.hpp"
#include "game/world/tags.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace game {

std::optional<ObstacleField> ObstacleField::create(const Kit& kit, SpawnTuning tuning,
                                                   float maxJumpTop, std::uint32_t seed) {
    std::array<ObstacleSpec, kMaxSpecs> specs{};
    std::size_t jumpableCount = 0;
    std::size_t dodgeableCount = 0;
    std::size_t specCount = 0;
    for (const KitObstacle& ko : kit.obstacles()) {
        if (specCount >= specs.size()) {
            std::cerr << "game: more than " << specs.size() << " obstacle specs in kit\n";
            return std::nullopt;
        }
        const KitAsset* asset = kit.find(ko.asset);
        if (asset == nullptr) {
            std::cerr << "game: obstacle spec references missing asset `" << ko.asset << "`\n";
            return std::nullopt;
        }
        const CellKind kind = kindFor(*asset, maxJumpTop);
        if (isJumpable(kind)) {
            ++jumpableCount;
        } else {
            ++dodgeableCount;
        }
        specs[specCount++] = ObstacleSpec{
            .asset = asset,
            .context = ko.context,
            .cellKind = kind,
        };
    }
    if (jumpableCount == 0) {
        std::cerr << "game: no jumpable obstacles in kit\n";
        return std::nullopt;
    }
    if (dodgeableCount == 0) {
        std::cerr << "game: no dodgeable obstacles in kit\n";
        return std::nullopt;
    }
    return ObstacleField{specs, specCount, tuning, seed};
}

void ObstacleField::setTuning(const SpawnTuning& tuning) noexcept {
    tuning_ = tuning;
}

void ObstacleField::setMaxJumpTop(float maxJumpTop) noexcept {
    for (std::size_t i = 0; i < specCount_; ++i) {
        const KitAsset* asset = specs_[i].asset;
        specs_[i].cellKind = kindFor(*asset, maxJumpTop);
    }
}

ObstacleField::ObstacleField(std::array<ObstacleSpec, kMaxSpecs> specs, std::size_t specCount,
                             SpawnTuning tuning, std::uint32_t seed) noexcept
    : tuning_{tuning}, specs_{specs}, specCount_{specCount}, rng_{seed ^ kSeedSalt},
      clearBeforeZ_{-tuning.openingMeters} {}

void ObstacleField::reset(std::uint32_t seed) noexcept {
    pool_.fill(Obstacle{});
    frontier_ = 0.0F;
    clearBeforeZ_ = -tuning_.openingMeters;
    rng_.seed(seed ^ kSeedSalt);
}

void ObstacleField::fill(std::span<const PlacedChunk> slots, const RunShape& run, float progress,
                         float density) noexcept {
    // Nearest unfilled slot first: the gap chains from one slot into the next, and `slots` is in
    // ring order, which is not z order after a wrap.
    for (;;) {
        const PlacedChunk* next = nullptr;
        for (const PlacedChunk& slot : slots) {
            if (slot.zStart >= frontier_ || slot.prefab == nullptr) {
                continue; // already filled, or nothing to fill yet
            }
            if (next == nullptr || slot.zStart > next->zStart) {
                next = &slot;
            }
        }
        if (next == nullptr) {
            return;
        }
        fillSlot(*next, run, progress, density);
        frontier_ = next->zStart;
    }
}

void ObstacleField::tick(float playerZ) noexcept {
    for (Obstacle& o : pool_) {
        if (o.live && o.box.min.z > playerZ + Track::kRecycleMargin) {
            o.live = false;
        }
    }
}

void ObstacleField::rebaseOrigin(float dz) noexcept {
    for (Obstacle& o : pool_) {
        o.position.z += dz;
        o.box.min.z += dz;
        o.box.max.z += dz;
        o.slotZEnd += dz;
    }
    frontier_ += dz;
    clearBeforeZ_ += dz;
}

const Obstacle* ObstacleField::hit(const Aabb& playerBox) const noexcept {
    for (const Obstacle& o : pool_) {
        if (o.live && !o.spent && playerBox.overlaps(o.box)) {
            return &o;
        }
    }
    return nullptr;
}

void ObstacleField::spend(const Obstacle& obstacle) noexcept {
    for (Obstacle& o : pool_) {
        if (&o == &obstacle) {
            o.spent = true;
        }
    }
}

void ObstacleField::settle(float deltaTime) noexcept {
    for (Obstacle& o : pool_) {
        if (o.live && o.spent) {
            o.fallen = std::min(1.0F, o.fallen + (deltaTime / kTipTime));
        }
    }
}

LaneOccupancy ObstacleField::occupancyOf(const PlacedChunk& slot) const noexcept {
    LaneOccupancy grid(slot.zEnd());
    for (const Obstacle& o : pool_) {
        if (o.live && o.slotZEnd == slot.zEnd()) {
            grid.mark(o.lane, o.metre, specOf(o).cellKind);
        }
    }
    return grid;
}

std::span<const Obstacle> ObstacleField::items() const noexcept {
    return pool_;
}

std::span<const ObstacleSpec> ObstacleField::specs() const noexcept {
    return std::span<const ObstacleSpec>(specs_).first(specCount_);
}

const ObstacleSpec& ObstacleField::specOf(const Obstacle& o) const noexcept {
    return specs_[o.spec];
}

math::Mat4 ObstacleField::transformOf(const Obstacle& o) noexcept {
    if (o.fallen <= 0.0F) {
        return math::translate(o.position);
    }
    // The hinge is the far edge of the box on the floor; the top goes toward -z, the way the
    // player kicked it.
    const math::Vec3 hinge(0.0F, 0.0F, o.box.min.z - o.position.z);
    const float angle = 0.5F * math::kPi * o.fallen * o.fallen;
    return math::translate(o.position + hinge) * math::rotateX(-angle) *
           math::translate(math::Vec3(0.0F, 0.0F, -hinge.z));
}

std::size_t ObstacleField::liveCount() const noexcept {
    return static_cast<std::size_t>(
        std::ranges::count_if(pool_, [](const Obstacle& o) { return o.live; }));
}

std::size_t ObstacleField::gapCellsAfter(const Pattern& pattern, float speed) noexcept {
    return static_cast<std::size_t>(
        std::ceil(std::max(speed, 0.0F) * std::max(pattern.gapSeconds, 0.0F)));
}

ObstacleContext ObstacleField::contextOf(const ChunkPrefab& prefab) noexcept {
    return prefab.hasTag(kOutdoorTag) ? ObstacleContext::Outdoor : ObstacleContext::Indoor;
}

bool ObstacleField::fits(const Pattern& pattern, std::size_t metre,
                         const LaneOccupancy& plan) noexcept {
    if (pattern.rowCount == 0 || metre + pattern.rowCount > LaneOccupancy::kMeters) {
        return false; // nothing to stamp, or the last row would cross into the next slot
    }
    for (std::size_t r = 0; r < pattern.rowCount; ++r) {
        for (int lane = kMinLane; lane <= kMaxLane; ++lane) {
            if (pattern.rows[r][laneIndex(lane)] != CellKind::Free &&
                plan.at(lane, metre + r) != CellKind::Free) {
                return false; // a ramp, its margin, or an earlier piece
            }
        }
    }
    return true;
}

void ObstacleField::fillSlot(const PlacedChunk& slot, const RunShape& run, float progress,
                             float density) noexcept {
    LaneOccupancy plan(slot.zEnd()); // all Free: resolveAssets enforced the kit invariant
    if (slot.prefab->exitY != 0.0F) {
        markRamp(plan, *slot.prefab, runUpCells(run));
    }
    const ObstacleContext context = contextOf(*slot.prefab);
    const auto chance = static_cast<std::uint32_t>(std::clamp(density, 0.0F, 1.0F) * 100.0F);

    for (std::size_t m = 0; m < LaneOccupancy::kMeters; ++m) {
        if (plan.zOfCell(m) >= clearBeforeZ_) {
            continue; // inside the opening, or inside the gap the previous stamp asked for
        }
        // One draw sequence per candidate, in a fixed order: chance, pattern, then a spec per
        // piece. The same seed lays the same field whatever the chunks.
        if (rng_() % 100 >= chance) {
            continue;
        }
        const std::optional<std::size_t> patternIndex = rollPattern(progress);
        if (!patternIndex) {
            continue; // every pattern unlocked here has weight 0
        }
        const Pattern& pattern = tuning_.patterns.items[*patternIndex];
        if (!fits(pattern, m, plan)) {
            continue;
        }
        if (!stamp(pattern, m, slot, context, plan)) {
            return; // pool full
        }
        const std::size_t last = m + pattern.rowCount - 1;
        clearBeforeZ_ = plan.zOfCell(last) - static_cast<float>(gapCellsAfter(pattern, run.speed));
    }
}

bool ObstacleField::stamp(const Pattern& pattern, std::size_t metre, const PlacedChunk& slot,
                          ObstacleContext context, LaneOccupancy& plan) noexcept {
    for (std::size_t r = 0; r < pattern.rowCount; ++r) {
        for (int lane = kMinLane; lane <= kMaxLane; ++lane) {
            const CellKind kind = pattern.rows[r][laneIndex(lane)];
            if (kind == CellKind::Free) {
                continue;
            }
            const std::optional<std::uint8_t> spec = rollSpec(kind, context);
            if (!spec) {
                continue; // no kind of that class for this context: the piece is dropped
            }
            if (!place(*spec, lane, metre + r, slot, plan)) {
                return false;
            }
        }
    }
    return true;
}

std::size_t ObstacleField::runUpCells(const RunShape& run) noexcept {
    const float halfJump = 0.5F * run.speed * run.jumpDuration; // m from the takeoff to the top
    return std::max(kRampMargin, static_cast<std::size_t>(std::ceil(std::max(halfJump, 0.0F))));
}

void ObstacleField::markRamp(LaneOccupancy& plan, const ChunkPrefab& prefab,
                             std::size_t runUp) noexcept {
    // The ramp covers chunk-local z [rampZ - rampLength, rampZ]; cell m covers local z
    // (-(m + 1), -m], so in metres from the entry the ramp is [-rampZ, -rampZ + rampLength].
    // Up a ramp the floor past its top is higher than where a jump from the ramp starts, so
    // the takeoff needs level floor there; down a ramp a jump only has height to spare.
    const std::size_t after = prefab.exitY > 0.0F ? std::max(runUp, kRampMargin) : kRampMargin;
    const float first = std::floor(-prefab.rampZ) - static_cast<float>(kRampMargin);
    const float last = std::ceil(-prefab.rampZ + prefab.rampLength) + static_cast<float>(after);
    const auto from = static_cast<std::size_t>(std::max(first, 0.0F));
    const auto to = static_cast<std::size_t>(
        std::min(last, static_cast<float>(LaneOccupancy::kMeters))); // exclusive
    for (std::size_t m = from; m < to; ++m) {
        for (int lane = kMinLane; lane <= kMaxLane; ++lane) {
            plan.mark(lane, m, CellKind::Dodge);
        }
    }
}

CellKind ObstacleField::kindFor(const KitAsset& asset, float maxJumpTop) noexcept {
    if (asset.boundsMax.y > maxJumpTop) {
        return CellKind::Dodge;
    }
    return asset.boundsMax.y <= kHopMaxTop ? CellKind::Hop : CellKind::Hurdle;
}

bool ObstacleField::place(std::uint8_t spec, int lane, std::size_t metre, const PlacedChunk& slot,
                          LaneOccupancy& plan) noexcept {
    Obstacle* o = takeFree();
    if (o == nullptr) {
        return false;
    }
    const ObstacleSpec& s = specs_[spec];
    const float z = plan.zOfCell(metre);
    const math::Vec3 position(laneX(lane), slot.floorAt(z), z);
    *o = Obstacle{
        .position = position,
        .box = Aabb{.min = position + s.asset->boundsMin, .max = position + s.asset->boundsMax},
        .spec = spec,
        .lane = lane,
        .metre = metre,
        .slotZEnd = slot.zEnd(),
        .live = true,
        .spent = false,
        .fallen = 0.0F,
    };
    plan.mark(lane, metre, s.cellKind);
    return true;
}

std::optional<std::uint8_t> ObstacleField::rollSpec(CellKind wanted,
                                                    ObstacleContext context) noexcept {
    const auto qualifies = [&](const ObstacleSpec& s) {
        return s.cellKind == wanted && (s.context == ObstacleContext::Any || s.context == context);
    };
    const auto count = static_cast<std::uint32_t>(std::ranges::count_if(specs(), qualifies));
    if (count == 0) {
        return std::nullopt;
    }
    std::uint32_t pick = rng_() % count;
    for (std::size_t i = 0; i < specCount_; ++i) {
        if (qualifies(specs_[i]) && pick-- == 0) {
            return static_cast<std::uint8_t>(i);
        }
    }
    return std::nullopt; // unreachable: pick < count
}

std::optional<std::size_t> ObstacleField::rollPattern(float progress) noexcept {
    const PatternSet& set = tuning_.patterns;
    const float window = std::max(tuning_.difficultyWindow, 1e-6F);
    // The weight of pattern i at this progress: through the window, or the base weight when
    // `fallback` is on (nothing was inside the window).
    const auto effective = [&](std::size_t i, bool fallback) {
        const Pattern& p = set.items[i];
        if (p.weight <= 0) {
            return 0.0F;
        }
        const float near = 1.0F - (std::fabs(p.difficulty - progress) / window);
        return static_cast<float>(p.weight) * (fallback ? 1.0F : std::max(near, 0.0F));
    };
    const auto total = [&](bool fallback) {
        float sum = 0.0F;
        for (std::size_t i = 0; i < set.count; ++i) {
            sum += effective(i, fallback);
        }
        return sum;
    };
    const auto draw = rng_(); // one draw whatever the set, so a seed replays the same field
    bool fallback = false;
    float sum = total(false);
    if (sum <= 0.0F) {
        fallback = true; // a coverage hole in the set: every pattern at its base weight
        sum = total(true);
    }
    if (sum <= 0.0F) {
        return std::nullopt;
    }
    // draw / 2^32 is in [0, 1); scaled to [0, sum) it walks the weights like an integer roll.
    constexpr float kDrawRange{4294967296.0F};
    float roll = (static_cast<float>(draw) / kDrawRange) * sum;
    for (std::size_t i = 0; i < set.count; ++i) {
        const float w = effective(i, fallback);
        if (w <= 0.0F) {
            continue;
        }
        if (roll < w) {
            return i;
        }
        roll -= w;
    }
    // Rounding at the very top of the range: the last pattern with weight.
    for (std::size_t i = set.count; i-- > 0;) {
        if (effective(i, fallback) > 0.0F) {
            return i;
        }
    }
    return std::nullopt; // unreachable: sum > 0
}

Obstacle* ObstacleField::takeFree() noexcept {
    // A plain loop: std::array's iterator is a class on MSVC's STL, so `auto*` does not bind.
    for (Obstacle& o : pool_) {
        if (!o.live) {
            return &o;
        }
    }
    return nullptr;
}

} // namespace game
