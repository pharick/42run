#include "game/screens.hpp"

#include "engine/math/vec.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <string_view>
#include <system_error>

namespace game::screens {

namespace {

/** Submits `text` centred across the canvas on `row`, glyphs `height` tall. */
void line(engine::Renderer& renderer, const Hud& hud, std::string_view text, float row,
          float height) {
    hud.drawText(renderer, text, math::Vec2(0.5F * renderer.hudWidth(), row), height);
}

} // namespace

void drawMenu(engine::Renderer& renderer, const Hud& hud, int bestMeters) {
    line(renderer, hud, kTitle, kHeadingRow, kTitleHeight);
    if (bestMeters > 0) {
        std::array<char, Hud::kMaxTextLength> buffer{};
        line(renderer, hud, metersLine(buffer, kBestLabel, bestMeters), kBestRow, kLineHeight);
    }
    line(renderer, hud, kStartPrompt, kPromptRow, kPromptHeight);
    line(renderer, hud, kQuitPrompt, kBackRow, kPromptHeight);
}

void drawPause(engine::Renderer& renderer, const Hud& hud) {
    line(renderer, hud, kPaused, kHeadingRow, kHeadingHeight);
    line(renderer, hud, kResumePrompt, kPromptRow, kPromptHeight);
    line(renderer, hud, kMenuPrompt, kBackRow, kPromptHeight);
}

void drawGameOver(engine::Renderer& renderer, const Hud& hud, int meters, int bestMeters,
                  bool newBest) {
    std::array<char, Hud::kMaxTextLength> buffer{};
    line(renderer, hud, kGameOver, kHeadingRow, kHeadingHeight);
    line(renderer, hud, metersLine(buffer, {}, meters), kValueRow, kValueHeight);
    if (newBest) {
        line(renderer, hud, kNewBest, kBestRow, kLineHeight);
    } else {
        line(renderer, hud, metersLine(buffer, kBestLabel, bestMeters), kBestRow, kLineHeight);
    }
    line(renderer, hud, kRetryPrompt, kPromptRow, kPromptHeight);
    line(renderer, hud, kMenuPrompt, kBackRow, kPromptHeight);
}

std::string_view metersLine(std::array<char, Hud::kMaxTextLength>& buffer, std::string_view label,
                            int meters) noexcept {
    // The widest tail is " 999999999 M": the label gets what is left of the line.
    constexpr std::size_t kTail{1 + Hud::kMaxDigits + 2};
    label = label.substr(0, buffer.size() - kTail);

    char* out = std::ranges::copy(label, buffer.data()).out;
    if (!label.empty()) {
        *out++ = ' ';
    }
    char* const end = buffer.data() + buffer.size();
    const std::to_chars_result number =
        std::to_chars(out, end - 2, std::clamp(meters, 0, Hud::kMaxValue));
    if (number.ec == std::errc{}) { // always: kTail leaves room for kMaxDigits
        out = number.ptr;
        *out++ = ' ';
        *out++ = 'M';
    }
    return {buffer.data(), static_cast<std::size_t>(out - buffer.data())};
}

} // namespace game::screens
