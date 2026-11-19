#include "game/play/stumble.hpp"

#include "engine/math/transform.hpp"
#include "game/play/player.hpp"
#include "game/world/aabb.hpp"
#include "game/world/lane_occupancy.hpp"

#include <algorithm>

namespace game {

HitKind Stumble::classify(const Aabb& playerBox, PlayerState state, const Aabb& obstacle,
                          CellKind kind) const noexcept {
    // A Dodge is named, not measured: with a low clearance its top can be within kDepth of the
    // feet at the jump's apex.
    if (active() || state != PlayerState::Airborne || !isJumpable(kind)) {
        return HitKind::Crash;
    }
    const float depth = obstacle.max.y - playerBox.min.y; // the feet under the top, m
    return depth <= kDepth ? HitKind::Stumble : HitKind::Crash;
}

void Stumble::start() noexcept {
    age_ = 0.0F;
}

void Stumble::update(float deltaTime) noexcept {
    age_ = std::min(kDuration, age_ + deltaTime);
}

void Stumble::reset() noexcept {
    age_ = kDuration;
}

bool Stumble::active() const noexcept {
    return age_ < kDuration;
}

float Stumble::speedFactor() const noexcept {
    // How much of the slow-down is on: up over kDrop, down over kRecovery, smooth at each end.
    const float part = age_ < kDrop ? age_ / kDrop : 1.0F - ((age_ - kDrop) / kRecovery);
    const float eased = math::smoothstep(part);
    return 1.0F - ((1.0F - kSpeed) * eased);
}

} // namespace game
