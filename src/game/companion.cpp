#include "game/companion.hpp"

#include "engine/math/constants.hpp"

#include <cmath>
#include <iostream>

namespace game {

namespace {

/** The kit asset drawn for each part, indexed by CompanionRig::Part. */
constexpr std::array<std::string_view, CompanionRig::kPartCount> kPartAssets{"cat_body", "cat_head",
                                                                             "cat_tail"};

} // namespace

/* CatSkeleton */

std::optional<CatSkeleton> CatSkeleton::fromKit(const Kit& kit) {
    const std::optional<math::Vec3> neck = kit.attach("cat_body", "neck");
    const std::optional<math::Vec3> tail = kit.attach("cat_body", "tail");
    if (!neck || !tail) {
        std::cerr << "game: cat_body needs neck and tail attach lines\n";
        return std::nullopt;
    }
    return CatSkeleton{
        .neck = *neck,
        .tail = *tail,
    };
}

/* CompanionRig */

std::optional<CompanionRig> CompanionRig::create(const Kit& kit) {
    const std::optional<CatSkeleton> skeleton = CatSkeleton::fromKit(kit);
    if (!skeleton) {
        return std::nullopt; // fromKit printed the reason
    }
    std::array<AssetId, kPartCount> meshes{};
    if (!kit.resolve(kPartAssets, meshes, "companion")) {
        return std::nullopt; // resolve printed the reason
    }
    return CompanionRig(*skeleton, meshes);
}

const std::array<AssetId, CompanionRig::kPartCount>& CompanionRig::meshes() const noexcept {
    return meshes_;
}

void CompanionRig::update(float deltaTime, float distanceDelta, float playerX) noexcept {
    // Ease x toward the target
    const float targetX = playerX + kOffsetX;
    const float alpha = 1.0F - std::exp(-deltaTime / kLaneLag);
    x_ += (targetX - x_) * alpha;

    // Advance the bob and tail clock
    phase_ += distanceDelta / kStrideLength * math::kTau;
    phase_ = std::fmod(phase_, math::kTau);
    if (phase_ < 0.0F) {
        phase_ += math::kTau;
    }
    tailPhase_ += deltaTime * kTailRate;
    tailPhase_ = std::fmod(tailPhase_, math::kTau);
    if (tailPhase_ < 0.0F) {
        tailPhase_ += math::kTau;
    }
}

void CompanionRig::reset(float playerX) noexcept {
    x_ = playerX + kOffsetX;
    phase_ = 0.0F;
    tailPhase_ = 0.0F;
}

std::array<math::Mat4, CompanionRig::kPartCount> CompanionRig::pose(float floorY,
                                                                    float z) const noexcept {
    const float bob = kBob * std::abs(std::sin(phase_));
    const math::Mat4 root =
        math::translate(math::Vec3(x_, floorY + bob, z)) * math::rotateY(math::kPi);
    const math::Mat4 head =
        math::translate(skeleton_.neck) * math::rotateX(kHeadNod * std::sin(phase_));
    const math::Mat4 tail =
        math::translate(skeleton_.tail) * math::rotateZ(kTailSwing * std::sin(tailPhase_));
    return {root, root * head, root * tail};
}

float CompanionRig::x() const noexcept {
    return x_;
}

float CompanionRig::phase() const noexcept {
    return phase_;
}

float CompanionRig::tailPhase() const noexcept {
    return tailPhase_;
}

CompanionRig::CompanionRig(const CatSkeleton& skeleton,
                           const std::array<AssetId, kPartCount>& meshes) noexcept
    : skeleton_(skeleton), meshes_(meshes) {}

} // namespace game
