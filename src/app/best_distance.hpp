#pragma once

#include <filesystem>

namespace app {

inline constexpr int kMaxBestDistance{999'999'999}; // whole m; Game::kMaxMeters, held in main

/**
 * The best distance stored in `path`, whole metres: one decimal number, white space around it
 * allowed. 0 when the file does not exist. Prints `<path>: ...` on std::cerr and returns 0 when
 * it cannot be read or holds anything else; a larger number reads as kMaxBestDistance.
 */
[[nodiscard]] int loadBestDistance(const std::filesystem::path& path);
/**
 * Replaces `path` with `meters` (clamped to [0, kMaxBestDistance]) and a newline. Prints the
 * reason on std::cerr and returns false on failure.
 */
bool saveBestDistance(const std::filesystem::path& path, int meters);

} // namespace app
