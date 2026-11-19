#pragma once

#include "engine/render/scene.hpp"
#include "game/play/difficulty.hpp"
#include "game/play/obstacles.hpp"
#include "game/play/player.hpp"
#include "game/world/daylight.hpp"
#include "game/world/generator.hpp"
#include "game/world/sky.hpp"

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
    LightTuning light;
    SkyTuning sky;
    /**
     * The run's look: a soft vignette, a little more color and contrast, a depth outline that
     * fades out between outlineStart and outlineEnd. No tint. A screen's look is a constant of
     * the view with this one's outline.
     */
    engine::PostSettings post{
        .vignette = 0.6F,
        .saturation = 1.35F,
        .contrast = 1.15F,
        .outline = 1.0F,
    };
};

/**
 * Parses `<section>.<key> <value>` lines over the defaults: player.laneEase, player.jumpHeight,
 * player.jumpDuration, player.jumpClearance, difficulty.baseSpeed, difficulty.maxSpeed,
 * difficulty.rampDistance, difficulty.obstacleDensityStart, difficulty.obstacleDensityEnd,
 * generator.flatStart, sky.startTime, sky.dayLength, light.outside, light.floor,
 * spawn.openingMeters, spawn.difficultyWindow, post.vignette, post.saturation, post.contrast,
 * post.outline, post.outlineStart, post.outlineEnd (the end above the start, checked once the
 * whole file is read and reported at its last line). A line `pattern <name> <weight> <difficulty>
 * <gap> <row>...` adds one spawn pattern (rows near to far, each three of `.` `j` `J` `D` for lanes
 * -1 0 +1; unique name, weight >= 0, difficulty 0..1, gap in seconds >= 0, 1 to kMaxPatternRows
 * rows, something placed, one lane passable through every row, at most kMaxPatterns lines); the
 * file's lines are the whole set. Blank lines and `#` comments are skipped. On error prints
 * "<name>:<line>: <reason>" and returns nullopt.
 */
[[nodiscard]] std::optional<GameTuning> parseTuning(std::string_view data, std::string_view name);
/** readTextFile + parseTuning; prints the reason and returns nullopt on error. */
[[nodiscard]] std::optional<GameTuning> loadTuning(const std::filesystem::path& path);

} // namespace game
