#include "game/obstacles.hpp"

#include "engine/math/transform.hpp"
#include "game/lanes.hpp"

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
        if (kind == CellKind::Jump) {
            ++jumpableCount;
        } else {
            ++dodgeableCount;
        }
        specs[specCount++] = ObstacleSpec{
            .asset = asset,
            .lanes = ko.lanes,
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

void ObstacleField::fill(std::span<const PlacedChunk> slots, float speed, float progress,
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
        fillSlot(*next, speed, progress, density);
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

const Obstacle* ObstacleField::hit(const Aabb& playerBox) const noexcept {
    for (const Obstacle& o : pool_) {
        if (o.live && playerBox.overlaps(o.box)) {
            return &o;
        }
    }
    return nullptr;
}

LaneOccupancy ObstacleField::occupancyOf(const PlacedChunk& slot) const noexcept {
    LaneOccupancy grid(slot.zEnd());
    for (const Obstacle& o : pool_) {
        if (!o.live || o.slotZEnd != slot.zEnd()) {
            continue;
        }
        const ObstacleSpec& spec = specOf(o);
        const int laneCount = spec.lanes;
        for (int i = 0; i < laneCount; ++i) {
            grid.mark(o.lane + i, o.metre, spec.cellKind);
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
    return math::translate(o.position);
}

std::size_t ObstacleField::liveCount() const noexcept {
    return static_cast<std::size_t>(
        std::ranges::count_if(pool_, [](const Obstacle& o) { return o.live; }));
}

std::size_t ObstacleField::gapCells(float speed) const noexcept {
    const float cells = std::ceil(std::max(speed, 0.0F) * tuning_.minGapSeconds);
    return std::max(tuning_.minGapCells, static_cast<std::size_t>(cells));
}

ObstacleContext ObstacleField::contextOf(const ChunkPrefab& prefab) noexcept {
    return prefab.hasTag("outdoor") ? ObstacleContext::Outdoor : ObstacleContext::Indoor;
}

void ObstacleField::fillSlot(const PlacedChunk& slot, float speed, float progress,
                             float density) noexcept {
    LaneOccupancy plan(slot.zEnd()); // all Free: resolveAssets enforced the kit invariant
    if (slot.prefab->exitY != 0.0F) {
        markRamp(plan, *slot.prefab);
    }
    const ObstacleContext context = contextOf(*slot.prefab);
    const auto chance = static_cast<std::uint32_t>(std::clamp(density, 0.0F, 1.0F) * 100.0F);

    for (std::size_t m = 0; m < LaneOccupancy::kMeters; ++m) {
        if (plan.zOfCell(m) > clearBeforeZ_) {
            continue; // inside the opening, or too close to the previous pattern
        }
        // One draw sequence per candidate, in a fixed order: chance, pattern, anchor, then a
        // spec per piece. The same seed lays the same field whatever the chunks.
        if (rng_() % 100 >= chance) {
            continue;
        }
        const PatternSpec& pattern = kPatterns[rollPattern(progress)];
        const int anchor = static_cast<int>(rng_() % kLaneCount) + kMinLane;
        const std::uint8_t lanes = pattern.twoLanePiece ? 2 : 1;
        bool mirrored = false;
        if (!fits(pattern.cells, anchor, m, false, lanes, plan)) {
            if (!fits(pattern.cells, anchor, m, true, lanes, plan)) {
                continue; // neither orientation fits at this anchor
            }
            mirrored = true;
        }
        std::size_t last = m;
        for (const PatternCell& cell : pattern.cells) {
            const std::size_t metre = m + static_cast<std::size_t>(cell.dMetre);
            const std::optional<std::uint8_t> spec = rollSpec(cell.kind, lanes, context);
            if (!spec) {
                continue; // no kind of that class for this context: the piece is dropped
            }
            if (!place(*spec, pieceLane(anchor, cell, mirrored, lanes), metre, slot, plan)) {
                return; // pool full
            }
            last = std::max(last, metre);
        }
        clearBeforeZ_ = plan.zOfCell(last) - static_cast<float>(gapCells(speed));
    }
}

void ObstacleField::markRamp(LaneOccupancy& plan, const ChunkPrefab& prefab) noexcept {
    // The ramp covers chunk-local z [rampZ - rampLength, rampZ]; cell m covers local z
    // (-(m + 1), -m], so in metres from the entry the ramp is [-rampZ, -rampZ + rampLength].
    const float first = std::floor(-prefab.rampZ) - static_cast<float>(kRampMargin);
    const float last =
        std::ceil(-prefab.rampZ + prefab.rampLength) + static_cast<float>(kRampMargin);
    const auto from = static_cast<std::size_t>(std::max(first, 0.0F));
    const auto to = static_cast<std::size_t>(
        std::min(last, static_cast<float>(LaneOccupancy::kMeters))); // exclusive
    for (std::size_t m = from; m < to; ++m) {
        for (int lane = kMinLane; lane <= kMaxLane; ++lane) {
            plan.mark(lane, m, CellKind::Dodge);
        }
    }
}

int ObstacleField::pieceLane(int anchorLane, const PatternCell& cell, bool mirrored,
                             std::uint8_t lanes) noexcept {
    const int dLane = mirrored ? -cell.dLane : cell.dLane;
    const int shift = (lanes == 2 && dLane < 0) ? 1 : 0;
    return anchorLane + dLane - shift;
}

bool ObstacleField::fits(std::span<const PatternCell> cells, int anchorLane,
                         std::size_t anchorMetre, bool mirrored, std::uint8_t lanes,
                         const LaneOccupancy& plan) noexcept {
    const int laneCount = lanes;
    for (const PatternCell& cell : cells) {
        const int lane = pieceLane(anchorLane, cell, mirrored, lanes);
        if (lane < kMinLane || lane + laneCount - 1 > kMaxLane) {
            return false; // off the track
        }
        const std::size_t metre = anchorMetre + static_cast<std::size_t>(cell.dMetre);
        for (int i = 0; i < laneCount; ++i) {
            if (plan.at(lane + i, metre) != CellKind::Free) {
                return false; // taken, or past the slot's end (at() reads Dodge there)
            }
        }
    }
    return true;
}

CellKind ObstacleField::kindFor(const KitAsset& asset, float maxJumpTop) noexcept {
    return asset.boundsMax.y <= maxJumpTop ? CellKind::Jump : CellKind::Dodge;
}

bool ObstacleField::place(std::uint8_t spec, int lane, std::size_t metre, const PlacedChunk& slot,
                          LaneOccupancy& plan) noexcept {
    Obstacle* o = takeFree();
    if (o == nullptr) {
        return false;
    }
    const ObstacleSpec& s = specs_[spec];
    // Grid to world: a one-lane piece sits on its lane centre, a two-lane piece between the two.
    const float x = laneX(lane) + (0.5F * kLaneWidth * static_cast<float>(s.lanes - 1));
    const float z = plan.zOfCell(metre);
    const math::Vec3 position(x, slot.floorAt(z), z);
    *o = Obstacle{
        .position = position,
        .box = Aabb{.min = position + s.asset->boundsMin, .max = position + s.asset->boundsMax},
        .spec = spec,
        .lane = lane,
        .metre = metre,
        .slotZEnd = slot.zEnd(),
        .live = true,
    };
    const int laneCount = s.lanes;
    for (int i = 0; i < laneCount; ++i) {
        plan.mark(lane + i, metre, s.cellKind);
    }
    return true;
}

std::optional<std::uint8_t> ObstacleField::rollSpec(CellKind wanted, std::uint8_t lanes,
                                                    ObstacleContext context) noexcept {
    const auto qualifies = [&](const ObstacleSpec& s) {
        return s.cellKind == wanted && s.lanes == lanes &&
               (s.context == ObstacleContext::Any || s.context == context);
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

std::size_t ObstacleField::rollPattern(float progress) noexcept {
    int total = 0;
    for (const PatternSpec& p : kPatterns) {
        if (p.minProgress <= progress) {
            total += p.weight;
        }
    }
    int roll = static_cast<int>(rng_() % static_cast<std::uint32_t>(std::max(total, 1)));
    for (std::size_t i = 0; i < kPatterns.size(); ++i) {
        if (kPatterns[i].minProgress > progress) {
            continue;
        }
        if (roll < kPatterns[i].weight) {
            return i;
        }
        roll -= kPatterns[i].weight;
    }
    return 0; // unreachable: the first pattern is unlocked at progress 0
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
