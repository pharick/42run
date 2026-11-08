#include "game/tuning.hpp"

#include "engine/io.hpp"
#include "engine/parsing.hpp"

#include <iostream>
#include <limits>
#include <string>
#include <system_error>

namespace game {

namespace {

constexpr float kPositive =
    std::numeric_limits<float>::min(); // the smallest float above 0: a strictly positive minimum

std::optional<GameTuning> fail(std::string_view name, int line, std::string_view message) {
    std::cerr << engine::parseError(name, line, message) << "\n";
    return std::nullopt;
}

std::string checkExtraTokens(std::string_view line) {
    if (!engine::nextToken(line).empty()) {
        return "unexpected extra tokens";
    }
    return {};
}

template <typename T>
std::string parseValue(std::string_view& line, T& out, std::string_view key,
                       T minValue = std::numeric_limits<T>::lowest(),
                       T maxValue = std::numeric_limits<T>::max()) {
    if (!engine::parseNumber(engine::nextToken(line), out) || out < minValue || out > maxValue) {
        return "bad " + std::string(key);
    }
    return checkExtraTokens(line);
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

std::string parseGeneratorLightLevels(std::string_view line, GeneratorTuning& tuning) {
    for (float& level : tuning.lightLevels) {
        if (!engine::parseNumber(engine::nextToken(line), level) || level < 0.0F) {
            return "bad generator.lightLevels";
        }
    }
    return checkExtraTokens(line);
}

std::string parseGeneratorField(std::string_view field, std::string_view line,
                                GeneratorTuning& tuning) {
    if (field == "flatStart") {
        return parseValue(line, tuning.flatStart, "generator.flatStart", 0);
    }
    if (field == "lightLevels") {
        return parseGeneratorLightLevels(line, tuning);
    }

    return "unknown generator field '" + std::string(field) + "'";
}

std::string parseSpawnField(std::string_view field, std::string_view line, SpawnTuning& tuning) {
    if (field == "openingMeters") {
        return parseValue(line, tuning.openingMeters, "spawn.openingMeters", 0.0F);
    }
    if (field == "minGapSeconds") {
        return parseValue(line, tuning.minGapSeconds, "spawn.minGapSeconds", 0.0F);
    }
    if (field == "minGapCells") {
        return parseValue<std::size_t>(line, tuning.minGapCells, "spawn.minGapCells", 1);
    }

    return "unknown spawn field '" + std::string(field) + "'";
}

std::string parseLine(std::string_view line, GameTuning& tuning) {
    std::string_view token = engine::nextToken(line);

    if (token.empty() || token[0] == '#') {
        return {};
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

    return "unknown section '" + std::string(section) + "'";
}

} // namespace

std::optional<GameTuning> parseTuning(std::string_view data, std::string_view name) {
    GameTuning tuning{};
    int lineNumber{0};
    while (!data.empty()) {
        ++lineNumber;
        if (std::string reason = parseLine(engine::nextLine(data), tuning); !reason.empty()) {
            return fail(name, lineNumber, reason);
        }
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
