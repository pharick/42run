#include "engine/time/fixed_step.hpp"

namespace engine {

FixedStep::FixedStep(float stepSeconds) noexcept : stepSeconds_(stepSeconds) {}

int FixedStep::consume(float deltaTime) noexcept {
    accumulator_ += deltaTime;
    int steps = 0;
    while (accumulator_ >= stepSeconds_) {
        accumulator_ -= stepSeconds_;
        ++steps;
    }
    return steps;
}

float FixedStep::alpha() const noexcept {
    return accumulator_ / stepSeconds_;
}

float FixedStep::stepSeconds() const noexcept {
    return stepSeconds_;
}

} // namespace engine
