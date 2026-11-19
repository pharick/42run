#include "game/play/collectibles.hpp"

#include "engine/math/transform.hpp"
#include "game/world/aabb.hpp"
#include "game/world/lane_occupancy.hpp"
#include "game/world/lanes.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace game {

namespace {

/**
 * How high above a coin on the ground the coin at (`lane`, `z`) sits: the highest of the arcs
 * over the jumpable obstacles of that lane. From the obstacle's own place, not its cell: the
 * arc is centered on it.
 */
float liftOver(const ObstacleField& obstacles, int lane, float z, const RunShape& run) noexcept {
    float lift = 0.0F;
    for (const Obstacle& obstacle : obstacles.items()) {
        if (obstacle.live && obstacle.lane == lane &&
            isJumpable(obstacles.specOf(obstacle).cellKind)) {
            lift = std::max(lift, CollectibleField::liftAt(z - obstacle.position.z, run));
        }
    }
    return lift;
}

/** True when a coin of `lane` at `z`, or at one of the `count` metres after it, is lifted. */
bool liftedAlong(const ObstacleField& obstacles, int lane, float z, std::size_t count,
                 const RunShape& run) noexcept {
    for (std::size_t i = 0; i <= count; ++i) {
        if (liftOver(obstacles, lane, z - static_cast<float>(i), run) > 0.0F) {
            return true;
        }
    }
    return false;
}

} // namespace

/**
 * The slot being filled and the one after it, as one strip of cells counted from the first
 * one's entry edge. A cell past both reads as Dodge: nothing is known there, so no line goes
 * there.
 */
struct CollectibleField::Strip {
    LaneOccupancy here;
    LaneOccupancy after;

    [[nodiscard]] CellKind at(int lane, std::size_t cell) const noexcept {
        return cell < LaneOccupancy::kCells ? here.at(lane, cell)
                                            : after.at(lane, cell - LaneOccupancy::kCells);
    }
    /** World z of the center of `cell`. */
    [[nodiscard]] float zOf(std::size_t cell) const noexcept {
        return here.zOfCell(cell); // the same line of cells runs on into `after`
    }
    /** True when a Dodge stands in `lane` at the cell `first` or one of the `count` after it. */
    [[nodiscard]] bool dodgeWithin(int lane, std::size_t first, std::size_t count) const noexcept {
        for (std::size_t i = 0; i <= count; ++i) {
            if (at(lane, first + i) == CellKind::Dodge) {
                return true;
            }
        }
        return false;
    }
    /** True when the `count` cells of `lane` from `first` on are all Free. */
    [[nodiscard]] bool freeAlong(int lane, std::size_t first, std::size_t count) const noexcept {
        for (std::size_t i = 0; i < count; ++i) {
            if (at(lane, first + i) != CellKind::Free) {
                return false;
            }
        }
        return true;
    }
};

std::optional<CollectibleField> CollectibleField::create(const Kit& kit, std::uint32_t seed) {
    const std::optional<AssetId> coin = kit.resolve(kCoinAsset, "collectibles");
    if (!coin) {
        return std::nullopt; // resolve printed the reason
    }
    const KitAsset& asset = kit.assets()[*coin];
    if (asset.collider != ColliderKind::Sphere) {
        std::cerr << "game: kit asset '" << kCoinAsset << "' has no sphere collider\n";
        return std::nullopt;
    }
    return {CollectibleField(*coin, asset.radius, seed)};
}

void CollectibleField::reset(std::uint32_t seed) noexcept {
    std::ranges::fill(pool_, Collectible{});
    std::ranges::fill(pops_, Pop{});
    score_ = 0;
    clock_ = 0.0F;
    frontier_ = 0.0F;
    popCount_ = 0;
    rng_.seed(seed);
    lane_ = 0;
    lineLeft_ = 0;
    gapLeft_ = kGapMin;
    straightLeft_ = 0;
    shiftFrom_ = 0;
    shiftStep_ = 0;
    shiftLength_ = 0;
    laid_ = 0;
}

void CollectibleField::fill(std::span<const PlacedChunk> slots, const ObstacleField& obstacles,
                            const RunShape& run) noexcept {
    // The ring is in no order, and a line runs from slot to slot, so the slots are taken as
    // the player meets them: the one whose entry edge is the frontier, then the one after it.
    constexpr float kEdgeTolerance{0.5F}; // m; slot edges lie whole chunks apart
    const auto slotEnteredAt = [&](float edge) -> const PlacedChunk* {
        for (const PlacedChunk& slot : slots) {
            if (slot.prefab != nullptr && std::fabs(slot.zEnd() - edge) < kEdgeTolerance) {
                return &slot;
            }
        }
        return nullptr;
    };

    for (;;) {
        const PlacedChunk* slot = slotEnteredAt(frontier_);
        if (slot == nullptr) {
            return;
        }
        const PlacedChunk* after = slotEnteredAt(slot->zStart);
        if (after == nullptr) {
            return; // the farthest slot waits for the one after it
        }
        lay(*slot,
            Strip{.here = obstacles.occupancyOf(*slot), .after = obstacles.occupancyOf(*after)},
            obstacles, run);
        frontier_ = slot->zStart;
    }
}

void CollectibleField::tick(float deltaTime, float playerZ) noexcept {
    clock_ = math::wrapTau(clock_ + deltaTime);

    // Retire items behind the player; the animation is computed in transformOf.
    for (Collectible& item : pool_) {
        if (item.live && item.position.z > playerZ + Track::kRecycleMargin) {
            item.live = false;
        }
    }

    // Age the pops; a finished one is replaced by the last live one.
    for (std::size_t i = 0; i < popCount_;) {
        pops_[i].age += deltaTime;
        if (pops_[i].age >= kPopDuration) {
            pops_[i] = pops_[--popCount_];
        } else {
            ++i;
        }
    }
}

Collected CollectibleField::collect(const Aabb& playerBox) noexcept {
    const float playerZ = 0.5F * (playerBox.min.z + playerBox.max.z);
    Collected taken;
    for (Collectible& item : pool_) {
        if (!item.live) {
            continue;
        }
        if (!playerBox.overlapsSphere(item.position, radius_)) {
            continue;
        }
        item.live = false;
        Pop& target = popCount_ < kMaxPops ? pops_[popCount_++]
                                           : *std::ranges::max_element(pops_, {}, &Pop::age);
        // The pop starts as the coin was drawn, hover and spin included, so nothing jumps.
        const float hover = std::sin((clock_ * kHoverRate) + item.phase) * kHoverAmplitude;
        target = Pop{
            .position =
                math::Vec3(item.position.x, item.position.y + hover, item.position.z - playerZ),
            .mesh = mesh_,
            .angle = (clock_ * kSpinRate) + item.phase,
            .age = 0.0F,
        };
        ++taken.coins;
        taken.apex = taken.apex || item.apex;
    }
    score_ += taken.coins;
    return taken;
}

void CollectibleField::rebaseOrigin(float dz) noexcept {
    for (Collectible& item : pool_) {
        item.position.z += dz;
    }
    frontier_ += dz; // a pop's z is a distance from the player, so it stays
}

std::span<const Collectible> CollectibleField::items() const noexcept {
    return pool_;
}

math::Mat4 CollectibleField::transformOf(const Collectible& item) const noexcept {
    const float hover = std::sin((clock_ * kHoverRate) + item.phase) * kHoverAmplitude;
    const math::Mat4 translation = math::translate(item.position + math::Vec3(0.0F, hover, 0.0F));
    const math::Mat4 rotation = math::rotateY((clock_ * kSpinRate) + item.phase);
    return translation * rotation;
}

std::span<const CollectibleField::Pop> CollectibleField::pops() const noexcept {
    return {pops_.data(), popCount_};
}

math::Mat4 CollectibleField::transformOf(const Pop& pop, float playerZ) noexcept {
    const float age = std::clamp(pop.age / kPopDuration, 0.0F, 1.0F);
    // Up and smaller at one even pace, so it leaves upwards as it goes. Never 0: the normal
    // matrix is the inverse of this one.
    const float rise = kPopRise * age;
    const float scale = 1.0F - ((1.0F - kPopEndScale) * age);
    const math::Vec3 position(pop.position.x, pop.position.y + rise, playerZ + pop.position.z);
    return math::translate(position) * math::rotateY(pop.angle + (pop.age * kPopSpinRate)) *
           math::scale(math::Vec3(scale, scale, scale));
}

int CollectibleField::score() const noexcept {
    return score_;
}

std::size_t CollectibleField::liveCount() const noexcept {
    return static_cast<std::size_t>(
        std::ranges::count_if(pool_, [](const Collectible& c) { return c.live; }));
}

std::size_t CollectibleField::popCount() const noexcept {
    return popCount_;
}

AssetId CollectibleField::mesh() const noexcept {
    return mesh_;
}

float CollectibleField::radius() const noexcept {
    return radius_;
}

float CollectibleField::liftAt(float distance, const RunShape& run) noexcept {
    // The jump as the player flies it: up from the floor at takeoff, jumpHeight at the middle,
    // down again at landing, over the metres the run covers in jumpDuration.
    const float length = run.speed * run.jumpDuration;
    if (length <= 0.0F || std::fabs(distance) >= 0.5F * length) {
        return 0.0F;
    }
    const float along = distance / length; // -1/2 at takeoff, +1/2 at landing
    return 4.0F * run.jumpHeight * (0.5F + along) * (0.5F - along);
}

float CollectibleField::shiftRemaining(float distance, const RunShape& run) noexcept {
    // Player::update eases x toward the new lane by exp(-laneEase * time); `distance` metres
    // of the run take distance / speed seconds.
    if (distance <= 0.0F || run.speed <= 0.0F) {
        return 1.0F;
    }
    return std::exp(-run.laneEase * distance / run.speed);
}

int CollectibleField::shiftCells(const RunShape& run) noexcept {
    if (run.laneEase <= 0.0F) {
        return kMaxShift;
    }
    const float metres = kShiftSettle * run.speed / run.laneEase;
    return std::clamp(static_cast<int>(std::ceil(metres)), 1, kMaxShift);
}

void CollectibleField::lay(const PlacedChunk& slot, const Strip& strip,
                           const ObstacleField& obstacles, const RunShape& run) noexcept {
    for (std::size_t cell = 0; cell < LaneOccupancy::kCells; ++cell) {
        if (lineLeft_ == 0 && !startLine(strip, cell)) {
            continue; // in a gap, or no lane has room here
        }
        const bool shifting = shiftLength_ > 0;
        if (!shifting && !steer(strip, cell, obstacles, run)) {
            continue; // the line ended before a Dodge
        }
        place(slot, strip, cell, obstacles, run, shifting);
    }
}

bool CollectibleField::startLine(const Strip& strip, std::size_t cell) noexcept {
    if (gapLeft_ > 0) {
        --gapLeft_;
        return false;
    }
    // A lane with room to run before anything the line would have to pass.
    std::array<int, kLaneCount> lanes{};
    std::size_t count = 0;
    for (int lane = kMinLane; lane <= kMaxLane; ++lane) {
        if (!strip.dodgeWithin(lane, cell, static_cast<std::size_t>(kLeadOut))) {
            lanes[count++] = lane;
        }
    }
    if (count == 0) {
        return false; // every lane is blocked here: try the next cell
    }
    lane_ = lanes[static_cast<std::size_t>(roll(0, static_cast<int>(count) - 1))];
    lineLeft_ = roll(kLineMin, kLineMax);
    straightLeft_ = roll(kStraightMin, kStraightMax);
    shiftLength_ = 0;
    laid_ = 0;
    return true;
}

void CollectibleField::endLine() noexcept {
    lineLeft_ = 0;
    shiftLength_ = 0;
    gapLeft_ = roll(kGapMin, kGapMax);
}

bool CollectibleField::steer(const Strip& strip, std::size_t cell, const ObstacleField& obstacles,
                             const RunShape& run) noexcept {
    // A Dodge closer than the lead-out ends the line here, before a coin.
    const auto reach = static_cast<std::size_t>(kLeadOut);
    if (strip.dodgeWithin(lane_, cell, reach)) {
        endLine();
        return false;
    }
    // One further ahead, or the line's own wish, sends it to the next lane, if it can go and
    // has the coins left to arrive there.
    const int cells = shiftCells(run);
    const bool mustPass = strip.dodgeWithin(lane_, cell, reach + static_cast<std::size_t>(cells));
    if (straightLeft_ > 0 && !mustPass) {
        --straightLeft_;
        return true;
    }
    if (lineLeft_ < cells + kAfterShift + 1) {
        return true; // this coin, the shift, and a few in the new lane: or the line stays
    }
    if (const int target = shiftTarget(strip, cell, obstacles, run); target != kNoLane) {
        shiftFrom_ = lane_;
        lane_ = target;
        shiftStep_ = 0;
        shiftLength_ = cells;
        straightLeft_ = roll(kStraightMin, kStraightMax);
    }
    return true;
}

void CollectibleField::place(const PlacedChunk& slot, const Strip& strip, std::size_t cell,
                             const ObstacleField& obstacles, const RunShape& run,
                             bool shifting) noexcept {
    const float z = strip.zOf(cell);
    float x = laneX(lane_);
    float lift = 0.0F;
    bool apex = false;
    if (shifting) {
        // Between two lanes, along the lane change itself, on the ground: shiftTarget saw to
        // it that both lanes are free here and that no arc reaches this far.
        ++shiftStep_;
        const float remaining = shiftRemaining(static_cast<float>(shiftStep_), run);
        x += (laneX(shiftFrom_) - laneX(lane_)) * remaining;
        if (shiftStep_ >= shiftLength_) {
            shiftLength_ = 0; // from the next coin on the line is in its new lane
        }
    } else if (shiftLength_ > 0) {
        // steer() began a shift at this cell. This coin is the last in the old lane: the key
        // pressed here follows the rest of them.
        x = laneX(shiftFrom_);
    } else {
        lift = liftOver(obstacles, lane_, z, run);
        apex = isJumpable(strip.at(lane_, cell)); // the coin right over the obstacle
    }

    // The trail moves on whether or not the pool has room for this coin.
    if (Collectible* item = takeFree(); item != nullptr) {
        item->position = math::Vec3(x, slot.floorAt(z) + kHeight + lift, z);
        item->phase = math::wrapTau(static_cast<float>(laid_) * kPhaseStep);
        item->apex = apex;
        item->live = true;
    }
    ++laid_;
    if (--lineLeft_ == 0) {
        endLine();
    }
}

bool CollectibleField::opensTo(int target, const Strip& strip, std::size_t cell,
                               const ObstacleField& obstacles, const RunShape& run) const noexcept {
    if (!isLane(target)) {
        return false;
    }
    const auto cells = static_cast<std::size_t>(shiftCells(run));
    // Both lanes free for the whole shift: a coin between them is over both.
    if (!strip.freeAlong(lane_, cell + 1, cells) || !strip.freeAlong(target, cell + 1, cells)) {
        return false;
    }
    // Room in the new lane once the line is in it.
    if (strip.dodgeWithin(target, cell + cells + 1, static_cast<std::size_t>(kLeadOut) - 1)) {
        return false;
    }
    // And no arc over any coin of the shift, the one it begins at included: an arc is flown
    // straight.
    const float z = strip.zOf(cell);
    return !liftedAlong(obstacles, lane_, z, cells, run) &&
           !liftedAlong(obstacles, target, z, cells, run);
}

int CollectibleField::shiftTarget(const Strip& strip, std::size_t cell,
                                  const ObstacleField& obstacles, const RunShape& run) noexcept {
    const bool left = opensTo(lane_ - 1, strip, cell, obstacles, run);
    const bool right = opensTo(lane_ + 1, strip, cell, obstacles, run);
    if (left && right) {
        return roll(0, 1) == 0 ? lane_ - 1 : lane_ + 1;
    }
    if (left) {
        return lane_ - 1;
    }
    return right ? lane_ + 1 : kNoLane;
}

int CollectibleField::roll(int least, int most) noexcept {
    // mt19937's own numbers and a remainder, not a <random> distribution: those may differ
    // from one standard library to the next, and a seed must lay the same lines everywhere.
    const auto span = static_cast<std::uint32_t>(most - least + 1);
    return least + static_cast<int>(rng_() % span);
}

Collectible* CollectibleField::takeFree() noexcept {
    // A plain loop: std::array's iterator is a class on MSVC's STL, so `auto*` does not bind.
    for (Collectible& item : pool_) {
        if (!item.live) {
            return &item;
        }
    }
    return nullptr;
}

CollectibleField::CollectibleField(AssetId mesh, float radius, std::uint32_t seed) noexcept
    : mesh_{mesh}, radius_{radius}, rng_{seed} {}

} // namespace game
