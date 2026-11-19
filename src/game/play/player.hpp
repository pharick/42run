#pragma once

#include "engine/math/vec.hpp"
#include "game/play/input.hpp"
#include "game/world/aabb.hpp"

#include <cstdint>

namespace game {

/** On the ground, or in a jump. */
enum class PlayerState : std::uint8_t {
    Grounded,
    Airborne,
};

/** Movement constants; the jump is derived from its height and duration. */
struct PlayerTuning {
    float laneEase{10.0F};     // 1/s; the lane change is an exponential approach with this rate
    float jumpHeight{1.25F};   // m at the apex
    float jumpDuration{0.6F};  // seconds from takeoff to landing
    float jumpClearance{0.2F}; // m an obstacle top must stay under the apex to count as jumpable

    /** Downward acceleration that gives jumpHeight in jumpDuration, m/s^2. */
    [[nodiscard]] float gravity() const noexcept;
    /** Initial vertical speed of a jump, m/s. */
    [[nodiscard]] float takeoffSpeed() const noexcept;
    /** Highest obstacle top the jump clears, m above the floor. */
    [[nodiscard]] float maxJumpTop() const noexcept;
};

/**
 * The runner: a lane index eased into an x position, a jump on y, and a z that only decreases
 * (the track runs toward -z). Starts at the origin in the middle lane.
 */
class Player {
public:
    static constexpr math::Vec3 kSize{math::Vec3(0.5F, 1.7F, 0.4F)}; // collision box, m
    static constexpr float kSkin{0.04F}; // m shaved off each side of the player box

    explicit Player(const PlayerTuning& tuning = {}) noexcept;

    /** New tuning from the next update on; the current state is kept. */
    void setTuning(const PlayerTuning& tuning) noexcept;

    /**
     * Applies one frame of input (`deltaTime` in seconds): lane change, jump, gravity, lane easing.
     */
    void update(float deltaTime, const PlayInput& input) noexcept;
    /**
     * Gravity alone for `deltaTime` seconds, for a player whose run has ended: an airborne one
     * comes down and lands, and a rise is cut short. Reads no input; x, z and the lane stay.
     */
    void fall(float deltaTime) noexcept;
    /**
     * Kicks the player up at `speed` m/s from where it is, on the ground or in the air: what
     * coming down on an obstacle does. Airborne from then on, until it lands.
     */
    void bounce(float speed) noexcept;
    /** Moves `distance` metres along the track, toward -z. */
    void moveForward(float distance) noexcept;
    /** Back to the origin, middle lane, grounded. */
    void reset() noexcept;
    /**
     * The floor under the player, world y in m. Grounded players follow it; airborne ones land when
     * at or below it.
     */
    void setGround(float groundY) noexcept;
    /** Adds `dz` to z, m; an origin rebase. Everything else is kept. */
    void rebaseOrigin(float dz) noexcept;

    /** The collision box: kSize centered on x and z, standing on y, shrunk by kSkin. */
    [[nodiscard]] Aabb box() const noexcept;
    [[nodiscard]] int lane() const noexcept;
    [[nodiscard]] float x() const noexcept;
    [[nodiscard]] float y() const noexcept;
    [[nodiscard]] float z() const noexcept;
    [[nodiscard]] float verticalSpeed() const noexcept;
    [[nodiscard]] PlayerState state() const noexcept;
    [[nodiscard]] math::Vec3 position() const noexcept;
    [[nodiscard]] const PlayerTuning& tuning() const noexcept;

private:
    /** One step of the jump's arc for an airborne player: the speed, the height, the landing. */
    void applyGravity(float deltaTime) noexcept;

    PlayerTuning tuning_;
    int lane_{0};
    float x_{0.0F};
    float y_{0.0F};
    float z_{0.0F};
    float verticalSpeed_{0.0F};
    float groundY_{0.0F};
    PlayerState state_{PlayerState::Grounded};
};

} // namespace game
