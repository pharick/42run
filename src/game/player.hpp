#pragma once

#include "engine/math/vec.hpp"
#include "game/input.hpp"

#include <cstdint>

namespace game {

enum class PlayerState : std::uint8_t {
    Grounded,
    Airborne,
};

struct PlayerTuning {
    float laneWidth{2.0F};
    float laneEase{10.0F};
    float jumpHeight{1.0F};
    float jumpDuration{0.6F};

    [[nodiscard]] float gravity() const noexcept;
    [[nodiscard]] float takeoffSpeed() const noexcept;
};

class Player {
public:
    static constexpr int kMinLane{-1};
    static constexpr int kMaxLane{1};
    static constexpr math::Vec3 kSize{math::Vec3(0.5F, 1.7F, 0.4F)};

    explicit Player(const PlayerTuning& tuning = {}) noexcept;

    void update(float deltaTime, const Input& input) noexcept;
    void moveForward(float distance) noexcept;
    void reset() noexcept;

    [[nodiscard]] int lane() const noexcept;
    [[nodiscard]] float x() const noexcept;
    [[nodiscard]] float y() const noexcept;
    [[nodiscard]] float z() const noexcept;
    [[nodiscard]] float verticalSpeed() const noexcept;
    [[nodiscard]] PlayerState state() const noexcept;
    [[nodiscard]] math::Vec3 position() const noexcept;
    [[nodiscard]] const PlayerTuning& tuning() const noexcept;

private:
    PlayerTuning tuning_;
    int lane_{0};
    float x_{0.0F};
    float y_{0.0F};
    float z_{0.0F};
    float verticalSpeed_{0.0F};
    PlayerState state_{PlayerState::Grounded};
};

} // namespace game
