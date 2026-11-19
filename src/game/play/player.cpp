#include "game/play/player.hpp"

#include "game/world/lanes.hpp"

#include <algorithm>
#include <cmath>

namespace game {

/* PlayerTuning */

float PlayerTuning::gravity() const noexcept {
    return (8.0F * jumpHeight) / (jumpDuration * jumpDuration);
}

float PlayerTuning::takeoffSpeed() const noexcept {
    return (4.0F * jumpHeight) / jumpDuration;
}

float PlayerTuning::maxJumpTop() const noexcept {
    return jumpHeight - jumpClearance;
}

/* Player */

Player::Player(const PlayerTuning& tuning) noexcept : tuning_{tuning} {}

void Player::setTuning(const PlayerTuning& tuning) noexcept {
    tuning_ = tuning;
}

void Player::update(float deltaTime, const PlayInput& input) noexcept {
    // Handle lane switching
    if (input.left && lane_ > kMinLane) {
        --lane_;
    } else if (input.right && lane_ < kMaxLane) {
        ++lane_;
    }

    // Handle jumping
    if (input.jump && state_ == PlayerState::Grounded) {
        verticalSpeed_ = tuning_.takeoffSpeed();
        state_ = PlayerState::Airborne;
    }

    applyGravity(deltaTime);

    // Smoothly interpolate x position towards the target lane position
    const float deltaX = laneX(lane_) - x_;
    x_ += deltaX * (1.0F - std::exp(-tuning_.laneEase * deltaTime));
}

void Player::fall(float deltaTime) noexcept {
    // The hit stopped the jump: whatever was left of the rise is gone
    verticalSpeed_ = std::min(verticalSpeed_, 0.0F);
    applyGravity(deltaTime);
}

void Player::applyGravity(float deltaTime) noexcept {
    if (state_ != PlayerState::Airborne) {
        return;
    }
    verticalSpeed_ -= tuning_.gravity() * deltaTime;
    y_ += verticalSpeed_ * deltaTime;

    if (y_ <= groundY_ && verticalSpeed_ < 0.0F) {
        y_ = groundY_;
        verticalSpeed_ = 0.0F;
        state_ = PlayerState::Grounded;
    }
}

void Player::bounce(float speed) noexcept {
    verticalSpeed_ = speed;
    state_ = PlayerState::Airborne;
}

void Player::moveForward(float distance) noexcept {
    z_ -= distance;
}

void Player::reset() noexcept {
    lane_ = 0;
    x_ = 0.0F;
    y_ = 0.0F;
    z_ = 0.0F;
    verticalSpeed_ = 0.0F;
    groundY_ = 0.0F;
    state_ = PlayerState::Grounded;
}

void Player::setGround(float groundY) noexcept {
    groundY_ = groundY;
    if (state_ == PlayerState::Grounded) {
        y_ = groundY;
    } else if (y_ <= groundY) {
        y_ = groundY;
        verticalSpeed_ = 0.0F;
        state_ = PlayerState::Grounded;
    }
}

void Player::rebaseOrigin(float dz) noexcept {
    z_ += dz;
}

Aabb Player::box() const noexcept {
    const float halfWidth = kSize.x / 2.0F;
    const float halfDepth = kSize.z / 2.0F;
    return Aabb{
        .min = math::Vec3(x_ - halfWidth + kSkin, y_ + kSkin, z_ - halfDepth + kSkin),
        .max = math::Vec3(x_ + halfWidth - kSkin, y_ + kSize.y - kSkin, z_ + halfDepth - kSkin),
    };
}

int Player::lane() const noexcept {
    return lane_;
}

float Player::x() const noexcept {
    return x_;
}

float Player::y() const noexcept {
    return y_;
}

float Player::z() const noexcept {
    return z_;
}

float Player::verticalSpeed() const noexcept {
    return verticalSpeed_;
}

PlayerState Player::state() const noexcept {
    return state_;
}

math::Vec3 Player::position() const noexcept {
    return math::Vec3(x_, y_, z_);
}

const PlayerTuning& Player::tuning() const noexcept {
    return tuning_;
}

} // namespace game
