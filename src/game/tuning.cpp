#include "game/tuning.hpp"

#include "engine/io/io.hpp"
#include "engine/io/parsing.hpp"

#include <algorithm>
#include <iostream>
#include <limits>
#include <string>
#include <system_error>
#include <vector>

namespace game {

namespace {

constexpr float kPositive =
    std::numeric_limits<float>::min(); // the smallest float above 0: a strictly positive minimum

std::optional<GameTuning> fail(std::string_view name, int line, std::string_view message) {
    std::cerr << engine::parseError(name, line, message) << "\n";
    return std::nullopt;
}

template <typename T>
std::string parseValue(std::string_view& line, T& out, std::string_view key,
                       T minValue = std::numeric_limits<T>::lowest(),
                       T maxValue = std::numeric_limits<T>::max()) {
    if (!engine::parseNumber(engine::nextToken(line), out) || out < minValue || out > maxValue) {
        return "bad " + std::string(key);
    }
    return engine::atLineEnd(line) ? std::string{} : "unexpected extra tokens";
}

std::string parsePlayerField(std::string_view field, std::string_view line, PlayerTuning& tuning) {
    if (field == "laneEase") {
        return parseValue(line, tuning.laneEase, "player.laneEase", kPositive);
    }
    if (field == "jumpHeight") {
        return parseValue(line, tuning.jumpHeight, "player.jumpHeight", kPositive);
    }
    if (field == "jumpDuration") {
        return parseValue(line, tuning.jumpDuration, "player.jumpDuration", kPositive);
    }
    if (field == "jumpClearance") {
        return parseValue(line, tuning.jumpClearance, "player.jumpClearance", 0.0F);
    }

    return "unknown player field '" + std::string(field) + "'";
}

std::string parseDifficultyField(std::string_view field, std::string_view line,
                                 DifficultyTuning& tuning) {
    if (field == "baseSpeed") {
        return parseValue(line, tuning.baseSpeed, "difficulty.baseSpeed", kPositive);
    }
    if (field == "maxSpeed") {
        return parseValue(line, tuning.maxSpeed, "difficulty.maxSpeed", kPositive);
    }
    if (field == "rampDistance") {
        return parseValue(line, tuning.rampDistance, "difficulty.rampDistance", kPositive);
    }
    if (field == "obstacleDensityStart") {
        return parseValue(line, tuning.obstacleDensityStart, "difficulty.obstacleDensityStart",
                          0.0F, 1.0F);
    }
    if (field == "obstacleDensityEnd") {
        return parseValue(line, tuning.obstacleDensityEnd, "difficulty.obstacleDensityEnd", 0.0F,
                          1.0F);
    }

    return "unknown difficulty field '" + std::string(field) + "'";
}

std::string parseGeneratorField(std::string_view field, std::string_view line,
                                GeneratorTuning& tuning) {
    if (field == "flatStart") {
        return parseValue(line, tuning.flatStart, "generator.flatStart", 0);
    }

    return "unknown generator field '" + std::string(field) + "'";
}

std::string parseLightField(std::string_view field, std::string_view line, LightTuning& tuning) {
    if (field == "outside") {
        return parseValue(line, tuning.outside, "light.outside", 0.0F, 1.0F);
    }
    if (field == "floor") {
        return parseValue(line, tuning.floor, "light.floor", 0.0F, 1.0F);
    }

    return "unknown light field '" + std::string(field) + "'";
}

std::string parseSpawnField(std::string_view field, std::string_view line, SpawnTuning& tuning) {
    if (field == "openingMeters") {
        return parseValue(line, tuning.openingMeters, "spawn.openingMeters", 0.0F);
    }
    if (field == "difficultyWindow") {
        return parseValue(line, tuning.difficultyWindow, "spawn.difficultyWindow", kPositive, 1.0F);
    }

    return "unknown spawn field '" + std::string(field) + "'";
}

std::string parsePostField(std::string_view field, std::string_view line,
                           engine::PostSettings& post) {
    // Saturation and contrast have no natural top; 2 is far past any look and catches a typo.
    if (field == "vignette") {
        return parseValue(line, post.vignette, "post.vignette", 0.0F, 1.0F);
    }
    if (field == "saturation") {
        return parseValue(line, post.saturation, "post.saturation", 0.0F, 2.0F);
    }
    if (field == "contrast") {
        return parseValue(line, post.contrast, "post.contrast", 0.0F, 2.0F);
    }
    if (field == "outline") {
        return parseValue(line, post.outline, "post.outline", 0.0F, 1.0F);
    }
    if (field == "outlineStart") {
        return parseValue(line, post.outlineStart, "post.outlineStart", 0.0F);
    }
    if (field == "outlineEnd") {
        return parseValue(line, post.outlineEnd, "post.outlineEnd", 0.0F);
    }

    return "unknown post field '" + std::string(field) + "'";
}

std::string parseSkyField(std::string_view field, std::string_view line, SkyTuning& tuning) {
    if (field == "startTime") {
        return parseValue(line, tuning.startTime, "sky.startTime", 0.0F, 1.0F);
    }
    if (field == "dayLength") {
        return parseValue(line, tuning.dayLength, "sky.dayLength", 0.0F);
    }

    return "unknown sky field '" + std::string(field) + "'";
}

std::string parsePatternLine(std::string_view line, PatternSet& set,
                             std::vector<std::string>& names) {
    // pattern <name> <weight> <difficulty> <gap seconds> <row> <row> ...
    const std::string_view name = engine::nextToken(line);
    if (name.empty()) {
        return "expected pattern name";
    }
    if (std::ranges::find(names, name) != names.end()) {
        return "duplicate pattern '" + std::string(name) + "'";
    }
    if (set.count >= kMaxPatterns) {
        return "too many patterns (max " + std::to_string(kMaxPatterns) + ")";
    }
    Pattern pattern;
    if (!engine::parseNumber(engine::nextToken(line), pattern.weight) || pattern.weight < 0) {
        return "bad weight for pattern '" + std::string(name) + "'";
    }
    if (!engine::parseNumber(engine::nextToken(line), pattern.difficulty) ||
        pattern.difficulty < 0.0F || pattern.difficulty > 1.0F) {
        return "bad difficulty for pattern '" + std::string(name) + "'";
    }
    if (!engine::parseNumber(engine::nextToken(line), pattern.gapSeconds) ||
        pattern.gapSeconds < 0.0F) {
        return "bad gap for pattern '" + std::string(name) + "'";
    }
    for (std::string_view token = engine::nextToken(line); !token.empty();
         token = engine::nextToken(line)) {
        if (pattern.rowCount >= kMaxPatternRows) {
            return "too many rows for pattern '" + std::string(name) + "' (max " +
                   std::to_string(kMaxPatternRows) + ")";
        }
        if (!parsePatternRow(token, pattern.rows[pattern.rowCount])) {
            return "bad row '" + std::string(token) + "' for pattern '" + std::string(name) +
                   "': three of . j J D";
        }
        ++pattern.rowCount;
    }
    if (pattern.rowCount == 0) {
        return "pattern '" + std::string(name) + "' has no rows";
    }
    if (placesNothing(pattern)) {
        return "pattern '" + std::string(name) + "' places nothing";
    }
    if (!hasPassableLane(pattern)) {
        return "pattern '" + std::string(name) + "' has no lane passable through every row";
    }
    names.emplace_back(name);
    set.items[set.count++] = pattern;
    return {};
}

std::string parseLine(std::string_view line, GameTuning& tuning,
                      std::vector<std::string>& patternNames) {
    std::string_view token = engine::nextToken(line);

    if (token.empty() || token[0] == '#') {
        return {};
    }
    if (token == "pattern") {
        return parsePatternLine(line, tuning.spawn.patterns, patternNames);
    }

    std::size_t dot = token.find('.');
    if (dot == std::string_view::npos) {
        return "expected <section>.<key>, got '" + std::string(token) + "'";
    }
    std::string_view section = token.substr(0, dot);
    std::string_view field = token.substr(dot + 1);

    if (section == "player") {
        return parsePlayerField(field, line, tuning.player);
    }
    if (section == "difficulty") {
        return parseDifficultyField(field, line, tuning.difficulty);
    }
    if (section == "generator") {
        return parseGeneratorField(field, line, tuning.generator);
    }
    if (section == "spawn") {
        return parseSpawnField(field, line, tuning.spawn);
    }
    if (section == "light") {
        return parseLightField(field, line, tuning.light);
    }
    if (section == "sky") {
        return parseSkyField(field, line, tuning.sky);
    }
    if (section == "post") {
        return parsePostField(field, line, tuning.post);
    }

    return "unknown section '" + std::string(section) + "'";
}

} // namespace

std::optional<GameTuning> parseTuning(std::string_view data, std::string_view name) {
    GameTuning tuning{};
    std::vector<std::string> patternNames; // parse-time only: the duplicate check
    int lineNumber{0};
    while (!data.empty()) {
        ++lineNumber;
        if (std::string reason = parseLine(engine::nextLine(data), tuning, patternNames);
            !reason.empty()) {
            return fail(name, lineNumber, reason);
        }
    }
    // The one rule across two lines, so it waits for the whole file: the shader fades the
    // outline with a smoothstep over this range, which is undefined when it is empty.
    if (tuning.post.outlineEnd <= tuning.post.outlineStart) {
        return fail(name, lineNumber, "post.outlineEnd must be above post.outlineStart");
    }
    return tuning;
}

std::optional<GameTuning> loadTuning(const std::filesystem::path& path) {
    std::error_code ec;
    const std::optional<std::string> data = engine::readTextFile(path, ec);
    if (!data) {
        std::cerr << engine::readFileError(path, ec) << "\n";
        return std::nullopt;
    }
    return parseTuning(data.value(), path.string());
}

} // namespace game
