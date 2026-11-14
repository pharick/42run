#include "game/screens.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <string_view>

namespace game::screens {

namespace {

using engine::Font;
using engine::Renderer;
using engine::UiQuad;

constexpr math::Vec4 kNone{math::Vec4(0.0F, 0.0F, 0.0F, 0.0F)}; // no outline, no cut, no cell

/** A plain rectangle of one colour. */
void box(Renderer& renderer, math::Vec2 origin, math::Vec2 size, math::Vec4 color) {
    renderer.submitUi({
        .origin = origin,
        .size = size,
        .fill = color,
        .fillRight = color,
        .border = kNone,
        .cut = kNone,
    });
}

/**
 * The dark panel: solid from the left edge, then fading out into the scene. The canvas is 100
 * units high whatever the window, so the panel is too.
 */
void panel(Renderer& renderer) {
    box(renderer, math::Vec2(0.0F, 0.0F),
        math::Vec2(kPanelSolid + kPanelOverlap, Renderer::kHudHeight), kPanelColor);
    // To the same colour with no alpha, not to black: a fade to black would show a dark band.
    math::Vec4 clear = kPanelColor;
    clear.w = 0.0F;
    renderer.submitUi({
        .origin = math::Vec2(kPanelSolid, 0.0F),
        .size = math::Vec2(kPanelFade, Renderer::kHudHeight),
        .fill = kPanelColor,
        .fillRight = clear,
        .border = kNone,
        .cut = kNone,
    });
}

/** The separator under a heading: a slanted bar in `accent` and a thin line after it. */
void separator(Renderer& renderer, math::Vec4 accent) {
    renderer.submitUi({
        .origin = math::Vec2(kAccentX, kSeparatorRow),
        .size = kAccentSize,
        .fill = accent,
        .fillRight = accent,
        .border = kNone,
        // The top-left and the bottom-right corner cut by the bar's whole height: a slant.
        .cut = math::Vec4(kAccentSize.y, 0.0F, kAccentSize.y, 0.0F),
    });
    const float middle = kSeparatorRow + (0.5F * (kAccentSize.y - kLineThickness));
    box(renderer, math::Vec2(kLineX, middle), math::Vec2(kLineWidth, kLineThickness), kLineColor);
}

/** A heading on the left margin, bolder than the font. */
void heading(Renderer& renderer, const Font& font, std::string_view text, float baseline, float cap,
             math::Vec4 color) {
    font.draw(renderer, text, math::Vec2(kMargin, baseline), cap, color, Font::Align::Left,
              kHeadingWeight);
}

/** A small grey label at `x`, on `baseline`. */
void label(Renderer& renderer, const Font& font, std::string_view text, float x,
           float baseline = kLabelBaseline) {
    font.draw(renderer, text, math::Vec2(x, baseline), kLabelCap, kLabelColor, Font::Align::Left,
              kLabelWeight);
}

/** A number under its label; returns the x where it ends. */
float number(Renderer& renderer, const Font& font, std::string_view text, math::Vec2 anchor,
             float cap, math::Vec4 color) {
    font.draw(renderer, text, anchor, cap, color, Font::Align::Left, kValueWeight);
    return anchor.x + font.width(text, cap);
}

/**
 * A button with its bottom edge on `row`: the plate, its label on the left and the key that
 * presses it on a chip on the right. With an `accent` the plate is filled with it and the text
 * is dark; without, when its alpha is 0, the plate is dark with an outline.
 */
void button(Renderer& renderer, const Font& font, float row, std::string_view text,
            std::string_view key, math::Vec4 accent) {
    const bool filled = accent.w > 0.0F;
    const math::Vec4 plate = filled ? accent : kPlainFill;
    renderer.submitUi({
        .origin = math::Vec2(kButtonX, row),
        .size = kButtonSize,
        .fill = plate,
        .fillRight = plate,
        .border = filled ? kNone : kOutline,
        .borderWidth = filled ? 0.0F : kButtonBorder,
        .cut = math::Vec4(0.0F, 0.0F, kButtonCut, 0.0F),
    });

    // Text is placed by its baseline: half a capital under the middle centres the capitals.
    const float middle = row + (0.5F * kButtonSize.y);
    font.draw(renderer, text, math::Vec2(kButtonLabelX, middle - (0.5F * kButtonLabelCap)),
              kButtonLabelCap, filled ? kInk : kCream);

    const math::Vec2 chip = math::Vec2(kButtonX + kButtonSize.x - kChipInset - kChipSize.x,
                                       middle - (0.5F * kChipSize.y));
    const math::Vec4 shade = filled ? math::Vec4(accent.x * kChipShade, accent.y * kChipShade,
                                                 accent.z * kChipShade, 1.0F)
                                    : kPlainChip;
    renderer.submitUi({
        .origin = chip,
        .size = kChipSize,
        .fill = shade,
        .fillRight = shade,
        .border = kNone,
        .radius = kChipRadius,
        .cut = kNone,
    });
    font.draw(renderer, key, math::Vec2(chip.x + (0.5F * kChipSize.x), middle - (0.5F * kChipCap)),
              kChipCap, kCream, Font::Align::Center);
}

/** The two buttons every screen ends with: `confirm` filled with `accent`, `back` outlined. */
void buttons(Renderer& renderer, const Font& font, std::string_view confirm, std::string_view back,
             math::Vec4 accent) {
    button(renderer, font, kConfirmRow, confirm, kConfirmKey, accent);
    button(renderer, font, kBackRow, back, kBackKey, kNone);
}

/** Where the second column starts: at kColumn, or further right when the first number is long. */
float secondColumn(float firstEnd) noexcept {
    return std::max(kColumn, firstEnd + kColumnGap);
}

} // namespace

std::string_view groupedNumber(std::array<char, kMaxNumberText>& buffer, int value) noexcept {
    std::array<char, 10> digits{}; // kMaxNumber has nine
    const std::to_chars_result result = std::to_chars(digits.data(), digits.data() + digits.size(),
                                                      std::clamp(value, 0, kMaxNumber));
    const auto count = static_cast<std::size_t>(result.ptr - digits.data());

    std::size_t length{0};
    for (std::size_t i = 0; i < count; ++i) {
        // A comma before every digit that has a multiple of three digits from it to the end.
        if (i > 0 && (count - i) % 3 == 0) {
            buffer[length++] = ',';
        }
        buffer[length++] = digits[i];
    }
    return {buffer.data(), length};
}

std::string_view metersText(std::array<char, kMaxNumberText>& buffer, int meters) noexcept {
    std::size_t length = groupedNumber(buffer, meters).size();
    buffer[length++] = ' ';
    buffer[length++] = 'm';
    return {buffer.data(), length};
}

void drawMenu(Renderer& renderer, const Font& font, int bestMeters) {
    panel(renderer);

    // The title in two colours: the second half starts where the first one's pen stopped.
    heading(renderer, font, kTitleLead, kTitleBaseline, kTitleCap, kCream);
    font.draw(renderer, kTitleTail,
              math::Vec2(kMargin + font.width(kTitleLead, kTitleCap), kTitleBaseline), kTitleCap,
              kTeal, Font::Align::Left, kHeadingWeight);
    font.draw(renderer, kEdition, math::Vec2(kMargin, kEditionBaseline), kEditionCap, kAmber);
    separator(renderer, kTeal);

    if (bestMeters > 0) { // no best yet: nothing to show
        std::array<char, kMaxNumberText> buffer{};
        label(renderer, font, kBestLabel, kMargin);
        (void)number(renderer, font, metersText(buffer, bestMeters),
                     math::Vec2(kMargin, kValueBaseline), kValueCap, kCream);
    }

    buttons(renderer, font, kStart, kQuit, kTeal);
}

void drawPause(Renderer& renderer, const Font& font, int meters, int coins) {
    panel(renderer);
    heading(renderer, font, kPaused, kHeadingBaseline, kPausedCap, kCream);
    separator(renderer, kTeal);

    std::array<char, kMaxNumberText> buffer{};
    label(renderer, font, kDistanceLabel, kMargin);
    const float end = number(renderer, font, metersText(buffer, meters),
                             math::Vec2(kMargin, kValueBaseline), kValueCap, kCream);
    const float column = secondColumn(end);
    label(renderer, font, kCoinsLabel, column);
    (void)number(renderer, font, groupedNumber(buffer, coins), math::Vec2(column, kValueBaseline),
                 kValueCap, kAmber);

    buttons(renderer, font, kResume, kToMenu, kTeal);
}

void drawGameOver(Renderer& renderer, const Font& font, int meters, int coins, int bestMeters,
                  bool newBest) {
    panel(renderer);
    heading(renderer, font, kGameOver, kHeadingBaseline, kGameOverCap, kCoral);
    separator(renderer, kCoral);

    // The distance is the screen's hero number, taller than the others, so the labels sit
    // higher here. The coins and the best share the column beside it.
    std::array<char, kMaxNumberText> buffer{};
    label(renderer, font, kDistanceLabel, kMargin, kHeroLabelBaseline);
    const float end = number(renderer, font, metersText(buffer, meters),
                             math::Vec2(kMargin, kValueBaseline), kHeroCap, kCream);
    const float column = secondColumn(end);
    label(renderer, font, kCoinsLabel, column, kHeroLabelBaseline);
    (void)number(renderer, font, groupedNumber(buffer, coins), math::Vec2(column, kCoinsBaseline),
                 kValueCap, kAmber);

    if (newBest) {
        font.draw(renderer, kNewBest, math::Vec2(column, kBestBaseline), kBestCap, kCoral);
    } else {
        font.draw(renderer, kBestPrefix, math::Vec2(column, kBestBaseline), kBestCap, kCream);
        // One space after the prefix, as the pen would leave it.
        const float after = font.width(kBestPrefix, kBestCap) + font.width(" ", kBestCap);
        font.draw(renderer, metersText(buffer, bestMeters),
                  math::Vec2(column + after, kBestBaseline), kBestCap, kCream);
    }

    buttons(renderer, font, kRetry, kToMenu, kCoral);
}

} // namespace game::screens
