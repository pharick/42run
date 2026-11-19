#pragma once

#include "engine/render/frame_stats.hpp"

#include <optional>
#include <string>

namespace app {

/**
 * Turns the frames of each kIntervalSeconds into the stats line "<ms> ms/frame (<fps> fps),
 * submitted N, draws N, blended draws N, vao binds N" over the time that actually passed. The
 * caller prints it.
 */
class FrameReporter {
public:
    static constexpr double kIntervalSeconds{1.0}; // seconds

    explicit FrameReporter(double nowSeconds) noexcept;

    /**
     * Counts one frame; call after Renderer::endFrame. Returns the line when an interval has
     * elapsed since the last one, otherwise nullopt. Never prints.
     */
    [[nodiscard]] std::optional<std::string> tick(double nowSeconds,
                                                  const engine::FrameStats& stats);

private:
    double lastReportTime_;
    int framesSinceReport_{0};
};

} // namespace app
