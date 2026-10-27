#pragma once

#include "engine/renderer.hpp"

#include <optional>
#include <string>

namespace app {

class FrameReporter {
public:
    static constexpr double kInterval{1.0}; // seconds

    explicit FrameReporter(double nowSeconds) noexcept;

    // Call once per frame after Renderer::endFrame. Returns the line when an interval has
    // elapsed, otherwise nullopt. Never prints.
    [[nodiscard]] std::optional<std::string> tick(double nowSeconds,
                                                  const engine::FrameStats& stats);

private:
    double lastReportTime_;
    int framesSinceReport_{0};
};

} // namespace app
