#pragma once

#include "engine/renderer.hpp"
#include "game/hud.hpp"

#include <array>
#include <string_view>

/**
 * The three full-screen texts over the scene: menu, pause and game over. Lines are centred on the
 * HUD canvas; heights and rows are canvas units, y up from the bottom edge.
 */
namespace game::screens {

inline constexpr std::string_view kTitle{"42RUN"};
inline constexpr std::string_view kStartPrompt{"PRESS ENTER"};
inline constexpr std::string_view kQuitPrompt{"ESC TO QUIT"};
inline constexpr std::string_view kPaused{"PAUSED"};
inline constexpr std::string_view kResumePrompt{"ENTER TO RESUME"};
inline constexpr std::string_view kMenuPrompt{"ESC FOR MENU"};
inline constexpr std::string_view kGameOver{"GAME OVER"};
inline constexpr std::string_view kRetryPrompt{"ENTER TO RETRY"};
inline constexpr std::string_view kNewBest{"NEW BEST"};
inline constexpr std::string_view kBestLabel{"BEST"};

inline constexpr float kTitleHeight{16.0F};   // the game's name
inline constexpr float kHeadingHeight{12.0F}; // PAUSED, GAME OVER
inline constexpr float kValueHeight{8.0F};    // the run's distance on game over
inline constexpr float kLineHeight{6.0F};     // the best distance
inline constexpr float kPromptHeight{4.0F};   // what the keys do

inline constexpr float kHeadingRow{68.0F}; // title or heading centre
inline constexpr float kValueRow{52.0F};   // the run's distance
inline constexpr float kBestRow{42.0F};    // the best distance, or NEW BEST
inline constexpr float kPromptRow{26.0F};  // the confirm prompt
inline constexpr float kBackRow{19.0F};    // the back prompt

/**
 * Submits the title, "BEST <bestMeters> M" when there is a best, and the start and quit
 * prompts. Never allocates.
 */
void drawMenu(engine::Renderer& renderer, const Hud& hud, int bestMeters);
/** Submits PAUSED and the resume and menu prompts. Never allocates. */
void drawPause(engine::Renderer& renderer, const Hud& hud);
/**
 * Submits GAME OVER, "<meters> M", then NEW BEST when `newBest`, else "BEST <bestMeters> M",
 * and the retry and menu prompts. Never allocates.
 */
void drawGameOver(engine::Renderer& renderer, const Hud& hud, int meters, int bestMeters,
                  bool newBest);

/**
 * Writes "<label> <meters> M", or "<meters> M" for an empty `label`, into `buffer` and returns
 * the written part. `meters` is clamped to [0, Hud::kMaxValue]; a label too long to leave room
 * for the number is cut. Never allocates.
 */
[[nodiscard]] std::string_view metersLine(std::array<char, Hud::kMaxTextLength>& buffer,
                                          std::string_view label, int meters) noexcept;

} // namespace game::screens
