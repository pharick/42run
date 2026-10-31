#include "game/character.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kTau{2.0F * math::kPi};

} // namespace

namespace game {

/* Skeleton */

std::optional<Skeleton> Skeleton::fromKit(const Kit& kit) {
    const std::optional<math::Vec3> neck = kit.attach("char_torso", "neck");
    const std::optional<math::Vec3> shoulderLeft = kit.attach("char_torso", "shoulder_l");
    const std::optional<math::Vec3> shoulderRight = kit.attach("char_torso", "shoulder_r");
    const std::optional<math::Vec3> hipLeft = kit.attach("char_torso", "hip_l");
    const std::optional<math::Vec3> hipRight = kit.attach("char_torso", "hip_r");

    if (!neck || !shoulderLeft || !shoulderRight || !hipLeft || !hipRight) {
        return std::nullopt;
    }

    return Skeleton{
        .neck = *neck,
        .shoulderLeft = *shoulderLeft,
        .shoulderRight = *shoulderRight,
        .hipLeft = *hipLeft,
        .hipRight = *hipRight,
    };
}

/* CharacterRig */

CharacterRig::CharacterRig(const Skeleton& skeleton) noexcept : skeleton_(skeleton) {}

void CharacterRig::update(float deltaTime, float distanceDelta, PlayerState state) noexcept {
    // Update the walk cycle phase based on distance traveled when grounded
    if (state == PlayerState::Grounded) {
        phase_ += (distanceDelta / kStrideLength) * kTau;
        phase_ = std::fmod(phase_, kTau); // Keep phase in [0, 2π)
        if (phase_ < 0.0F) {
            phase_ += kTau;
        }
    }

    // Update jump weight based on player state
    if (state == PlayerState::Airborne) {
        jumpWeight_ = std::min(jumpWeight_ + (deltaTime * kPoseBlend), 1.0F);
    } else {
        jumpWeight_ = std::max(jumpWeight_ - (deltaTime * kPoseBlend), 0.0F);
    }
}

void CharacterRig::reset() noexcept {
    phase_ = 0.0F;
    jumpWeight_ = 0.0F;
}

std::array<math::Mat4, CharacterRig::kPartCount>
CharacterRig::pose(math::Vec3 feet) const noexcept {
    std::array<math::Mat4, kPartCount> matrices{};

    // Calculate leg and arm swing based on phase
    const float legL = std::sin(phase_) * kLegSwing;
    const float legR = -std::sin(phase_) * kLegSwing;
    const float armL = -std::sin(phase_) * kArmSwing;
    const float armR = std::sin(phase_) * kArmSwing;

    // Interpolate between run and jump poses based on jump weight
    const float jumpLegL = legL * (1.0F - jumpWeight_);
    const float jumpLegR = legR * (1.0F - jumpWeight_);
    const float jumpArmL = armL * (1.0F - jumpWeight_);
    const float jumpArmR = armR * (1.0F - jumpWeight_);

    const float bob = kBob * std::abs(std::sin(phase_));
    const math::Vec3 hips = feet + math::Vec3(0.0F, kRootHeight + bob, 0.0F); // Bobbing effect

    const math::Mat4 root = math::translate(hips) * math::rotateY(math::kPi);

    matrices[static_cast<std::size_t>(Part::Torso)] = root;
    matrices[static_cast<std::size_t>(Part::Head)] = root * math::translate(skeleton_.neck);
    matrices[static_cast<std::size_t>(Part::ArmLeft)] =
        root * math::translate(skeleton_.shoulderLeft) * math::rotateX(jumpArmL);
    matrices[static_cast<std::size_t>(Part::ArmRight)] =
        root * math::translate(skeleton_.shoulderRight) * math::rotateX(jumpArmR);
    matrices[static_cast<std::size_t>(Part::LegLeft)] =
        root * math::translate(skeleton_.hipLeft) * math::rotateX(jumpLegL);
    matrices[static_cast<std::size_t>(Part::LegRight)] =
        root * math::translate(skeleton_.hipRight) * math::rotateX(jumpLegR);

    return matrices;
}

float CharacterRig::phase() const noexcept {
    return phase_;
}

float CharacterRig::jumpWeight() const noexcept {
    return jumpWeight_;
}

} // namespace game
