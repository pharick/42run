#include "engine/frame_timer/frame_timer.hpp"

#include <algorithm>

namespace engine {

FrameTimer::FrameTimer(double nowSeconds) noexcept
    : startTimeSeconds_(nowSeconds), lastTimeSeconds_(nowSeconds) {}

float FrameTimer::tick(double nowSeconds) noexcept {
    const double delta = nowSeconds - lastTimeSeconds_;
    lastDeltaSeconds_ = std::clamp(static_cast<float>(delta), 0.0F, kMaxDelta);
    lastTimeSeconds_ = nowSeconds;
    ++frameCount_;
    return lastDeltaSeconds_;
}

float FrameTimer::lastDelta() const noexcept {
    return lastDeltaSeconds_;
}

double FrameTimer::elapsedSeconds() const noexcept {
    return lastTimeSeconds_ - startTimeSeconds_;
}

std::uint64_t FrameTimer::frameCount() const noexcept {
    return frameCount_;
}

} // namespace engine
