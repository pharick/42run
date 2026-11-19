#pragma once

#include <cstdint>

namespace engine {

/**
 * The per-frame clock: turns absolute time readings into a clamped delta, counts frames and holds
 * the optional frame limit from `--frames`.
 */
class FrameTimer {
public:
    static constexpr float kMaxDeltaSeconds{1.0F /
                                            20.0F}; // seconds; a longer frame is clamped to this

    /**
     * `nowSeconds` is the first clock reading; `frameLimit` is the tick count to stop at, -1: no
     * limit.
     */
    explicit FrameTimer(double nowSeconds, int frameLimit = -1) noexcept;

    /**
     * Advances to `nowSeconds`; returns the delta since the last tick in seconds, clamped to [0,
     * kMaxDeltaSeconds].
     */
    float tick(double nowSeconds) noexcept;

    /** The delta the last tick returned, seconds. */
    [[nodiscard]] float lastDeltaSeconds() const noexcept;
    /** Seconds from construction to the last tick, unclamped. */
    [[nodiscard]] double elapsedSeconds() const noexcept;
    [[nodiscard]] std::uint64_t frameCount() const noexcept;
    /** True once frameCount() has reached the limit; never with -1. */
    [[nodiscard]] bool frameLimitReached() const noexcept;

private:
    double startTimeSeconds_;
    double lastTimeSeconds_;
    float lastDeltaSeconds_{0.0F};
    std::uint64_t frameCount_{0};
    int frameLimit_{-1}; // -1: no limit
};

} // namespace engine
