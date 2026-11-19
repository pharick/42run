#include "engine/time/frame_timer.hpp"

#include <algorithm>
#include <utility>

namespace engine {

FrameTimer::FrameTimer(double nowSeconds, int frameLimit) noexcept
    : startTimeSeconds_{nowSeconds}, lastTimeSeconds_{nowSeconds}, frameLimit_{frameLimit} {}

float FrameTimer::tick(double nowSeconds) noexcept {
    const double delta = nowSeconds - lastTimeSeconds_;
    lastDeltaSeconds_ = std::clamp(static_cast<float>(delta), 0.0F, kMaxDeltaSeconds);
    lastTimeSeconds_ = nowSeconds;
    ++frameCount_;
    return lastDeltaSeconds_;
}

float FrameTimer::lastDeltaSeconds() const noexcept {
    return lastDeltaSeconds_;
}

double FrameTimer::elapsedSeconds() const noexcept {
    return lastTimeSeconds_ - startTimeSeconds_;
}

std::uint64_t FrameTimer::frameCount() const noexcept {
    return frameCount_;
}

bool FrameTimer::frameLimitReached() const noexcept {
    return frameLimit_ >= 0 && std::cmp_greater_equal(frameCount_, frameLimit_);
}

} // namespace engine
