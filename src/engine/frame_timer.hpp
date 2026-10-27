#pragma once

#include <cstdint>

namespace engine {

class FrameTimer {
public:
    static constexpr float kMaxDelta{1.0F / 20.0F}; // seconds

    explicit FrameTimer(double nowSeconds, int frameLimit = -1) noexcept;

    float tick(double nowSeconds) noexcept;

    [[nodiscard]] float lastDelta() const noexcept;
    [[nodiscard]] double elapsedSeconds() const noexcept;
    [[nodiscard]] std::uint64_t frameCount() const noexcept;
    [[nodiscard]] bool frameLimitReached() const noexcept;

private:
    double startTimeSeconds_;
    double lastTimeSeconds_;
    float lastDeltaSeconds_{0.0F};
    std::uint64_t frameCount_{0};
    int frameLimit_{-1}; // -1 means no limit
};

} // namespace engine
