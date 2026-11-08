#pragma once

#include "game/difficulty.hpp"
#include "game/generator.hpp"
#include "game/obstacles.hpp"
#include "game/player.hpp"

#include <filesystem>
#include <optional>
#include <string_view>

namespace game {

/** Every number that shapes a run. The defaults are the shipped game. */
struct GameTuning {
    PlayerTuning player;
    DifficultyTuning difficulty;
    GeneratorTuning generator;
    SpawnTuning spawn;
};

/**
 * Parses `<section>.<key> <value>` lines over the defaults: player.laneEase, player.jumpHeight,
 * player.jumpDuration, player.jumpClearance, difficulty.baseSpeed, difficulty.maxSpeed,
 * difficulty.rampDistance, difficulty.obstacleDensityStart, difficulty.obstacleDensityEnd,
 * generator.flatStart, generator.lightLevels (three numbers), spawn.openingMeters,
 * spawn.minGapSeconds, spawn.minGapCells. Blank lines and `#` comments are skipped. On error
 * prints "<name>:<line>: <reason>" and returns nullopt.
 */
[[nodiscard]] std::optional<GameTuning> parseTuning(std::string_view data, std::string_view name);
/** readTextFile + parseTuning; prints the reason and returns nullopt on error. */
[[nodiscard]] std::optional<GameTuning> loadTuning(const std::filesystem::path& path);

} // namespace game
