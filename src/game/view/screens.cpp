#include "game/view/screens.hpp"

#include "game/view/portraits.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <ranges>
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
        math::Vec2(kPanelSolid + kPanelOverlap, Renderer::kCanvasHeight), kPanelColor);
    // To the same colour with no alpha, not to black: a fade to black would show a dark band.
    math::Vec4 clear = kPanelColor;
    clear.w = 0.0F;
    renderer.submitUi({
        .origin = math::Vec2(kPanelSolid, 0.0F),
        .size = math::Vec2(kPanelFade, Renderer::kCanvasHeight),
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

/** The width of one digit cell: the widest of '0' to '9' with capitals `cap` high. */
float digitCell(const Font& font, float cap) noexcept {
    float maxWidth{0.0F};
    for (char c = '0'; c <= '9'; ++c) {
        maxWidth = std::max(maxWidth, font.width(std::string_view(&c, 1), cap));
    }
    return maxWidth;
}

/** The width of `text` with every digit in a digitCell; other characters keep their own. */
float steadyWidth(const Font& font, std::string_view text, float cap) noexcept {
    float width{0.0F};
    const float cell = digitCell(font, cap);
    for (const char c : text) {
        if (c >= '0' && c <= '9') {
            width += cell;
        } else {
            width += font.width(std::string_view(&c, 1), cap);
        }
    }
    return width;
}

/** Draws `text` ending at `right.x` on the baseline `right.y`, each digit centred in its cell. */
void steadyNumber(Renderer& renderer, const Font& font, std::string_view text, math::Vec2 right,
                  float cap, math::Vec4 color) {
    const float cell = digitCell(font, cap);
    float x = right.x;
    for (char c : std::ranges::reverse_view(text)) {
        const float w = (c >= '0' && c <= '9') ? cell : font.width(std::string_view(&c, 1), cap);
        x -= w;
        font.draw(renderer, std::string_view(&c, 1), math::Vec2(x + (0.5F * w), right.y), cap,
                  color, Font::Align::Center);
    }
}

constexpr float kOctagonCut{0.2929F};    // a regular octagon's cut over its width: 1 / (2 + sqrt 2)
constexpr float kCoinRingInset{0.4F};    // canvas units from the mark's edge to its ring
constexpr float kCoinRingWidth{0.25F};   // canvas units
constexpr float kCoinTextWeight{0.012F}; // em, bolder: the "42" is a few pixels high

/** A regular octagon in a square of side `size`; `ring` wide in `border` when above 0. */
void octagon(Renderer& renderer, math::Vec2 origin, float size, math::Vec4 fill, math::Vec4 border,
             float ring) {
    const float cut = kOctagonCut * size;
    renderer.submitUi({
        .origin = origin,
        .size = math::Vec2(size, size),
        .fill = fill,
        .fillRight = fill,
        .border = border,
        .borderWidth = ring,
        .cut = math::Vec4(cut, cut, cut, cut),
    });
}

/** The coin mark with its bottom-left corner at `origin`: an amber octagon, a ring, "42". */
void coinMark(Renderer& renderer, const Font& font, math::Vec2 origin) {
    const math::Vec4 shade(kAmber.x * kRunCoinShade, kAmber.y * kRunCoinShade,
                           kAmber.z * kRunCoinShade, 1.0F);

    // The rim, then a smaller octagon whose outline is the ring: the cut follows the size, so
    // the two stay parallel.
    octagon(renderer, origin, kRunCoinSize, kAmber, kNone, 0.0F);
    octagon(renderer, math::Vec2(origin.x + kCoinRingInset, origin.y + kCoinRingInset),
            kRunCoinSize - (2.0F * kCoinRingInset), kAmber, shade, kCoinRingWidth);

    // Text is placed by its baseline: half a capital under the middle centres the digits.
    const float middle = 0.5F * kRunCoinSize;
    font.draw(renderer, "42",
              math::Vec2(origin.x + middle, origin.y + middle - (0.5F * kRunCoinCap)), kRunCoinCap,
              shade, Font::Align::Center, kCoinTextWeight);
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

void drawFace(Renderer& renderer, Face face, math::Vec2 origin, float size, math::Vec4 accent) {
    constexpr math::Vec4 kAsPainted{math::Vec4(1.0F, 1.0F, 1.0F, 1.0F)}; // no tint
    const float cut = kFaceCut * size;
    renderer.submitUi({
        .origin = origin,
        .size = math::Vec2(size, size),
        .fill = kAsPainted,
        .fillRight = kAsPainted,
        .border = accent,
        .borderWidth = kFaceBorder * size,
        .cut = math::Vec4(cut, 0.0F, cut, 0.0F),
        .source = engine::UiSource::Picture,
        .cell = faceCell(face),
    });
}

void drawSpeech(Renderer& renderer, const Font& font, Face face, std::string_view line,
                math::Vec4 accent, float scale) {
    // Every length of the corner times `scale`, measured from the canvas' top-left corner.
    const float side = kFaceSize * scale;
    const math::Vec2 frame(kFaceLeft * scale,
                           Renderer::kCanvasHeight - ((kFaceTop * scale) + side));
    drawFace(renderer, face, frame, side, accent);

    // The plate: as wide as the longer of its two lines, centred on the frame's height.
    const float lineCap = kLineCap * scale;
    const float speakerCap = kSpeakerCap * scale;
    const float text = std::max(font.width(line, lineCap), font.width(kSpeaker, speakerCap));
    const float height = kBubbleHeight * scale;
    const float border = kBubbleBorder * scale;
    const math::Vec2 plate(frame.x + side + (kBubbleGap * scale),
                           frame.y + (0.5F * (side - height)));
    renderer.submitUi({
        .origin = plate,
        .size = math::Vec2(((kBubblePadLeft + kBubblePadRight) * scale) + text, height),
        .fill = kBubbleFill,
        .fillRight = kBubbleFill,
        .border = accent,
        .borderWidth = border,
        .cut = math::Vec4(0.0F, 0.0F, kBubbleCut * scale, 0.0F),
    });

    // The tail. A square with both left corners cut to its middle is an arrow pointing left:
    // its left half is the triangle, and its right half lies over the plate's left edge, so
    // the outline opens where the tail joins.
    const float tail = kBubbleTail * scale;
    const float half = 0.5F * tail;
    const float tailBottom = plate.y + (0.5F * (height - tail));
    renderer.submitUi({
        .origin = math::Vec2(plate.x - half, tailBottom),
        .size = math::Vec2(tail, tail),
        .fill = kBubbleFill,
        .fillRight = kBubbleFill,
        .border = accent,
        .borderWidth = border,
        .cut = math::Vec4(half, 0.0F, 0.0F, half),
    });
    // The arrow's right half has an outline of its own, inside the plate. This box paints it
    // over. It starts past the plate's outline, which must stay whole above and below the tail.
    const float over = 0.15F * scale; // past the arrow's edges, to take their soft pixel too
    box(renderer, math::Vec2(plate.x + border, tailBottom - over),
        math::Vec2(half - border + over, tail + (2.0F * over)), kBubbleFill);

    const float left = plate.x + (kBubblePadLeft * scale);
    font.draw(renderer, kSpeaker, math::Vec2(left, plate.y + (kSpeakerBaseline * scale)),
              speakerCap, accent);
    font.draw(renderer, line, math::Vec2(left, plate.y + (kLineBaseline * scale)), lineCap, kCream);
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

    buttons(renderer, font, kResume, kQuit, kTeal);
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

    buttons(renderer, font, kRetry, kQuit, kCoral);
}

void drawRunHud(Renderer& renderer, const Font& font, int meters, int coins) {
    std::array<char, kMaxNumberText> distanceBuffer{};
    std::array<char, kMaxNumberText> coinsBuffer{};
    const std::string_view distance = groupedNumber(distanceBuffer, meters);
    const std::string_view count = groupedNumber(coinsBuffer, coins);

    // Measured before anything is drawn: quads draw in submit order, so the plate goes first,
    // and its width depends on the numbers.
    const float distanceWidth = steadyWidth(font, distance, kRunDistanceCap);
    const float unitWidth = font.width(kMeterUnit, kRunUnitCap);
    const float countWidth = steadyWidth(font, count, kRunCoinsCap);
    const float content = distanceWidth + kRunUnitGap + unitWidth + kRunRuleGap + kRunRuleSize.x +
                          kRunRuleGap + kRunCoinSize + kRunCoinGap + countWidth;
    const float width = std::max(kRunPlateWidth, content + (2.0F * kRunPadding));

    const float right = renderer.canvasWidth() - kRunRight;
    const float bottom = Renderer::kCanvasHeight - kRunTop - kRunPlateHeight;
    const float middle = bottom + (0.5F * kRunPlateHeight);
    const float baseline = bottom + kRunBaseline;

    renderer.submitUi({
        .origin = math::Vec2(right - width, bottom),
        .size = math::Vec2(width, kRunPlateHeight),
        .fill = kPanelColor,
        .fillRight = kPanelColor,
        .border = kNone,
        .cut = math::Vec4(kRunPlateCut, 0.0F, kRunPlateCut, 0.0F),
    });

    // The content, from the plate's right edge to the left: `pen` is where the next piece ends.
    float pen = right - kRunPadding;
    steadyNumber(renderer, font, count, math::Vec2(pen, baseline), kRunCoinsCap, kAmber);
    pen -= countWidth + kRunCoinGap + kRunCoinSize;
    coinMark(renderer, font, math::Vec2(pen, middle - (0.5F * kRunCoinSize)));
    pen -= kRunRuleGap + kRunRuleSize.x;
    box(renderer, math::Vec2(pen, middle - (0.5F * kRunRuleSize.y)), kRunRuleSize, kOutline);
    pen -= kRunRuleGap;
    font.draw(renderer, kMeterUnit, math::Vec2(pen, baseline), kRunUnitCap, kCream,
              Font::Align::Right);
    pen -= unitWidth + kRunUnitGap;
    steadyNumber(renderer, font, distance, math::Vec2(pen, baseline), kRunDistanceCap, kCream);
}

} // namespace game::screens
