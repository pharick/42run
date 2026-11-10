#pragma once

namespace engine {

/**
 * Turns frame deltas into whole simulation steps of a fixed length and the fraction left over
 * that render interpolates by. The caller clamps the delta; FrameTimer does.
 */
class FixedStep {
public:
    static constexpr float kStepSeconds{1.0F / 120.0F}; // seconds

    explicit FixedStep(float stepSeconds = kStepSeconds) noexcept;

    /** Adds `deltaTime` seconds and returns the steps now due; their time is subtracted. */
    [[nodiscard]] int consume(float deltaTime) noexcept;
    /**
     * The part of the next step already elapsed, 0 to 1:
     * how far the previous step blends to the current.
     */
    [[nodiscard]] float alpha() const noexcept;
    [[nodiscard]] float stepSeconds() const noexcept;

private:
    float stepSeconds_;
    float accumulator_{0.0F}; // seconds not yet stepped
};

} // namespace engine
