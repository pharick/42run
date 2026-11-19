#include "app/frame_reporter.hpp"

#include <sstream>

namespace app {

namespace {

constexpr double kMillisecondsPerSecond{1000.0};

} // namespace

FrameReporter::FrameReporter(double nowSeconds) noexcept : lastReportTime_{nowSeconds} {}

std::optional<std::string> FrameReporter::tick(double nowSeconds, const engine::FrameStats& stats) {
    ++framesSinceReport_;
    const double secondsSinceLastReport = nowSeconds - lastReportTime_;
    if (secondsSinceLastReport >= kIntervalSeconds) {
        const double frameMs = kMillisecondsPerSecond * secondsSinceLastReport / framesSinceReport_;
        const double fps = framesSinceReport_ / secondsSinceLastReport;
        std::ostringstream line;
        line << frameMs << " ms/frame (" << fps << " fps), submitted " << stats.submitted
             << ", draws " << stats.drawCalls << ", blended draws " << stats.blendedDraws
             << ", vao binds " << stats.vaoBinds;
        lastReportTime_ = nowSeconds;
        framesSinceReport_ = 0;
        return line.str();
    }
    return std::nullopt;
}

} // namespace app
