#pragma once

#include "engine/math/vec.hpp"
#include "engine/render/font.hpp"
#include "engine/render/renderer.hpp"
#include "game/story/face.hpp"

#include <array>
#include <cstddef>
#include <string_view>

/**
 * The interface over the scene, after docs/ui_*.png: the three screens (menu, pause and game
 * over) and the run hud. A screen is a dark panel on the left, fading into the scene, with a
 * heading, a separator, the run's numbers and two buttons; it hangs from the canvas' left edge
 * and does not depend on the canvas' width. The run hud is a plate in the top-right corner and
 * hangs from the right edge. Lengths are interface canvas units, y up from the bottom edge.
 * Each screen has one accent: teal on the menu and the pause, coral on game over. A screen
 * comes and goes by sliding off its edge, kPanelSlide to the left and the run hud kRunSlide
 * up; the view moves them, the draw calls here always write the resting place. The top-left
 * corner is Mint's: her face in a frame and a speech bubble beside it (M4.18). What she says
 * is the narrator's choice, so the view draws that corner, not the screens.
 */
namespace game::screens {

/* Words */

inline constexpr std::string_view kTitleLead{"42"};  // the title's first half, cream
inline constexpr std::string_view kTitleTail{"RUN"}; // its second half, in the accent
inline constexpr std::string_view kEdition{"BANGKOK EDITION"};
inline constexpr std::string_view kPaused{"PAUSED"};
inline constexpr std::string_view kGameOver{"GAME OVER"};
inline constexpr std::string_view kBestLabel{"PERSONAL BEST"};
inline constexpr std::string_view kDistanceLabel{"DISTANCE"};
inline constexpr std::string_view kCoinsLabel{"COINS"};
inline constexpr std::string_view kBestPrefix{"BEST"}; // before the best distance on game over
inline constexpr std::string_view kNewBest{"NEW BEST"};
inline constexpr std::string_view kStart{"Start run"};
inline constexpr std::string_view kResume{"Resume run"};
inline constexpr std::string_view kRetry{"Retry run"};
inline constexpr std::string_view kQuit{"Quit game"};
inline constexpr std::string_view kConfirmKey{"Space"};
inline constexpr std::string_view kBackKey{"Q"};
inline constexpr std::string_view kMeterUnit{"m"};  // after every distance
inline constexpr std::string_view kCoinMark{"42"};  // on the coin mark of the run hud
inline constexpr std::string_view kSpeaker{"MINT"}; // over every line of the speech bubble

/* Colors: rgba, straight alpha */

inline constexpr math::Vec4 kPanelColor{math::Vec4(0.065F, 0.105F, 0.13F, 0.97F)};
inline constexpr math::Vec4 kTeal{math::Vec4(0.31F, 0.88F, 0.84F, 1.0F)}; // menu and pause
inline constexpr math::Vec4 kCoral{math::Vec4(1.0F, 0.39F, 0.42F, 1.0F)}; // game over
inline constexpr math::Vec4 kCream{math::Vec4(1.0F, 0.96F, 0.87F, 1.0F)}; // headings, numbers
inline constexpr math::Vec4 kAmber{math::Vec4(0.95F, 0.79F, 0.3F, 1.0F)}; // coins, the edition
inline constexpr math::Vec4 kLabelColor{math::Vec4(0.63F, 0.69F, 0.71F, 1.0F)};
inline constexpr math::Vec4 kInk{math::Vec4(0.065F, 0.105F, 0.13F, 1.0F)};     // text on an accent
inline constexpr math::Vec4 kLineColor{math::Vec4(0.27F, 0.38F, 0.42F, 1.0F)}; // the separator's
inline constexpr math::Vec4 kOutline{math::Vec4(0.34F, 0.44F, 0.47F, 1.0F)};
inline constexpr math::Vec4 kPlainFill{math::Vec4(0.11F, 0.17F, 0.2F, 1.0F)}; // outlined button
inline constexpr math::Vec4 kPlainChip{math::Vec4(0.2F, 0.28F, 0.32F, 1.0F)}; // its key chip
inline constexpr float kChipShade{0.3F}; // a filled button's chip: its accent times this
/** The speech bubble's plate. Opaque: its tail lies over it, and two blends would show. */
inline constexpr math::Vec4 kBubbleFill{math::Vec4(0.078F, 0.137F, 0.173F, 1.0F)};

/* The panel */

inline constexpr float kPanelSolid{58.0F};  // x where the solid part ends
inline constexpr float kPanelFade{31.0F};   // width of the fade after it
inline constexpr float kPanelOverlap{0.2F}; // the two share this much, so no seam shows
inline constexpr float kMargin{10.4F};      // x of every left-aligned text
/** How far a screen slides to be off the canvas' left edge: the panel's whole width. */
inline constexpr float kPanelSlide{kPanelSolid + kPanelFade};

/* Headings: capital height and baseline */

inline constexpr float kTitleCap{14.3F}; // 42RUN
inline constexpr float kTitleBaseline{61.3F};
inline constexpr float kEditionCap{2.1F}; // the line under the title
inline constexpr float kEditionBaseline{57.1F};
inline constexpr float kPausedCap{10.0F};
inline constexpr float kGameOverCap{8.2F};      // nine letters: smaller, to stay on the panel
inline constexpr float kHeadingBaseline{55.5F}; // PAUSED and GAME OVER
inline constexpr float kHeadingWeight{0.01F};   // em, a little bolder than the font

/* The separator */

inline constexpr float kSeparatorRow{50.5F}; // bottom of the accent
inline constexpr float kAccentX{9.4F};
inline constexpr math::Vec2 kAccentSize{math::Vec2(10.0F, 0.9F)}; // its two ends slant
inline constexpr float kLineX{20.5F};
inline constexpr float kLineWidth{37.0F};
inline constexpr float kLineThickness{0.11F};

/* The numbers: a small label over a value */

inline constexpr float kLabelCap{1.6F};
inline constexpr float kLabelBaseline{45.5F};
inline constexpr float kHeroLabelBaseline{47.3F}; // game over: the labels clear the hero number
inline constexpr float kLabelWeight{-0.012F};     // em, lighter than the font
inline constexpr float kValueBaseline{39.0F};
inline constexpr float kValueCap{4.2F};     // the menu's best, the pause's numbers, coins
inline constexpr float kHeroCap{6.8F};      // the distance on game over
inline constexpr float kValueWeight{0.01F}; // em
inline constexpr float kColumn{32.6F};      // x of the second column, at the least
inline constexpr float kColumnGap{4.0F};    // and this far right of the first number's end
inline constexpr float kBestCap{1.9F};      // BEST 1,782 m, under the coins on game over
inline constexpr float kBestBaseline{36.9F};
inline constexpr float kCoinsBaseline{41.6F}; // the coins on game over, above that line

/* The buttons */

inline constexpr float kButtonX{10.3F};
inline constexpr math::Vec2 kButtonSize{math::Vec2(45.7F, 7.4F)};
inline constexpr float kConfirmRow{24.2F}; // bottom of the filled button
inline constexpr float kBackRow{15.3F};    // bottom of the outlined one
inline constexpr float kButtonCut{1.3F};   // its bottom-right corner
inline constexpr float kButtonBorder{0.15F};
inline constexpr float kButtonLabelX{12.9F};
inline constexpr float kButtonLabelCap{2.2F};
inline constexpr math::Vec2 kChipSize{math::Vec2(9.6F, 3.8F)};
inline constexpr float kChipInset{1.9F}; // from the button's right edge
inline constexpr float kChipRadius{0.4F};
inline constexpr float kChipCap{1.6F};

/* The face: Mint's portrait in a cut-corner frame, top left, after docs/ui_pause.png */

inline constexpr float kFaceSize{11.7F};    // the square frame's side on a screen
inline constexpr float kFaceLeft{6.1F};     // from the canvas' left edge to the frame
inline constexpr float kFaceTop{5.1F};      // from the canvas' top edge to the frame
inline constexpr float kFaceCut{0.155F};    // its top-left and bottom-right corners, of its side
inline constexpr float kFaceBorder{0.047F}; // the outline in the accent, of its side

/* The speech bubble: right of the face, after docs/ui_pause.png and docs/ui_game_over.png */

inline constexpr float kBubbleGap{1.8F};        // from the frame's right edge to the plate
inline constexpr float kBubbleHeight{9.4F};     // the plate; centered on the frame
inline constexpr float kBubbleBorder{0.22F};    // the outline in the accent
inline constexpr float kBubbleCut{1.3F};        // the plate's bottom-right corner
inline constexpr float kBubblePadLeft{2.45F};   // from the plate's left edge to the text
inline constexpr float kBubblePadRight{3.4F};   // from the longer line's end to the right edge
inline constexpr float kBubbleTail{2.4F};       // the tail's height; it reaches half of it out
inline constexpr float kBubblePatchOver{0.15F}; // the patch past the tail's edges: their soft pixel
inline constexpr float kSpeakerCap{1.2F};       // the name, in the accent
inline constexpr float kSpeakerBaseline{6.8F};  // above the plate's bottom
inline constexpr float kLineCap{2.25F};         // what she says, cream
inline constexpr float kLineBaseline{3.2F};     // above the plate's bottom

/* The run hud: a plate in the top-right corner, after docs/ui_hud.png */

inline constexpr float kRunRight{6.0F}; // from the canvas' right edge to the plate
inline constexpr float kRunTop{5.0F};   // from the canvas' top edge to the plate
inline constexpr float kRunPlateHeight{9.0F};
/** How far the run hud slides to be off the canvas' top edge. */
inline constexpr float kRunSlide{kRunTop + kRunPlateHeight};
inline constexpr float kRunPlateWidth{44.0F}; // at the least; it grows left with the numbers
inline constexpr float kRunPlateCut{1.3F};    // its top-left and bottom-right corners
inline constexpr float kRunPadding{2.7F};     // from the plate's side edges to the content
inline constexpr float kRunBaseline{2.4F};    // above the plate's bottom, both numbers
inline constexpr float kRunDistanceCap{4.9F};
inline constexpr float kRunUnitCap{2.4F}; // the "m"
inline constexpr float kRunUnitGap{1.4F}; // between the distance and its "m"
inline constexpr float kRunCoinsCap{4.2F};
inline constexpr math::Vec2 kRunRuleSize{math::Vec2(0.2F, 6.0F)}; // the vertical rule
inline constexpr float kRunRuleGap{3.0F};                         // on each side of the rule
inline constexpr float kRunCoinSize{3.6F};                        // the coin mark, an octagon
inline constexpr float kRunCoinGap{2.0F};                         // between the mark and the coins
inline constexpr float kRunCoinCap{1.2F};                         // the "42" on the mark
inline constexpr float kRunCoinShade{0.55F};    // the mark's ring and its "42": amber times this
inline constexpr float kCoinRingInset{0.4F};    // from the mark's edge to its ring
inline constexpr float kCoinRingWidth{0.25F};   // the ring's line
inline constexpr float kCoinTextWeight{0.012F}; // em, bolder: the "42" is a few pixels high

inline constexpr int kMaxNumber{999'999'999};    // larger values clamp to it
inline constexpr std::size_t kMaxNumberText{16}; // "999,999,999 m" fits

/**
 * Writes `value` with a comma between thousands, "1,782", into `buffer` and returns the written
 * part. `value` is clamped to [0, kMaxNumber]. Never allocates.
 */
[[nodiscard]] std::string_view groupedNumber(std::array<char, kMaxNumberText>& buffer,
                                             int value) noexcept;
/** groupedNumber followed by " m": "1,782 m". */
[[nodiscard]] std::string_view metersText(std::array<char, kMaxNumberText>& buffer,
                                          int meters) noexcept;

/**
 * Submits `face` in a square frame `size` canvas units wide with its bottom-left corner at
 * `origin`: the picture inside an outline in `accent`, the top-left and the bottom-right corner
 * cut. The cuts and the outline grow with `size`. One quad. Never allocates.
 */
void drawFace(engine::Renderer& renderer, Face face, math::Vec2 origin, float size,
              math::Vec4 accent);

/**
 * Submits Mint's corner: `face` in its frame at the top left, and right of it a speech bubble
 * with kSpeaker over `line`, both outlined in `accent`. The bubble is as wide as its text and
 * its tail points at the frame. Three shapes after the face, then the text. Never allocates.
 */
void drawSpeech(engine::Renderer& renderer, const engine::Font& font, Face face,
                std::string_view line, math::Vec4 accent);

/**
 * Submits the panel, the title, the best distance when `bestMeters` is above 0, and the start
 * and quit buttons. Never allocates.
 */
void drawMenu(engine::Renderer& renderer, const engine::Font& font, int bestMeters);
/**
 * Submits the panel, PAUSED, the run's distance and coins so far, and the resume and quit
 * buttons. Never allocates.
 */
void drawPause(engine::Renderer& renderer, const engine::Font& font, int meters, int coins);
/**
 * Submits the panel, GAME OVER, the run's distance and coins, then NEW BEST when `newBest`, else
 * "BEST <bestMeters> m", and the retry and quit buttons. Never allocates.
 */
void drawGameOver(engine::Renderer& renderer, const engine::Font& font, int meters, int coins,
                  int bestMeters, bool newBest);
/**
 * Submits the run hud in the top-right corner: a plate with the distance, "1,782 m", a rule,
 * the coin mark and the coins. Digits sit in cells of one width, so the line holds still while
 * it counts; the plate grows to the left when the numbers need more than kRunPlateWidth. Never
 * allocates.
 */
void drawRunHud(engine::Renderer& renderer, const engine::Font& font, int meters, int coins);

} // namespace game::screens
