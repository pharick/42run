#include "game/chunk.hpp"

#include "engine/io.hpp"
#include "engine/parsing.hpp"

#include <algorithm>
#include <string>
#include <system_error>
#include <utility>

namespace {

/** The failed result; `error` is compiler style, "<name>:<line>: <message>", printable as is. */
game::ChunkParseResult fail(std::string_view name, int line, std::string_view message) {
    return game::ChunkParseResult{
        .prefab = std::nullopt,
        .error = engine::parseError(name, line, message),
    };
}

bool atLineEnd(std::string_view line) {
    return engine::nextToken(line).empty();
}

std::string parseLine(std::string_view line, std::string_view token, game::ChunkPrefab& chunk) {
    if (token.empty() || token[0] == '#') {
        return {};
    }
    if (token == "tag") {
        const std::string_view tag = engine::nextToken(line);
        if (tag.empty() || !atLineEnd(line)) {
            return "'tag' needs one word";
        }
        chunk.tags.emplace_back(tag);
    } else if (token == "exitY") {
        if (!engine::parseFloat(engine::nextToken(line), chunk.exitY) || !atLineEnd(line)) {
            return "'exitY' needs one number";
        }
    } else if (token == "ceilingY") {
        if (!engine::parseFloat(engine::nextToken(line), chunk.ceilingY) || !atLineEnd(line)) {
            return "'ceilingY' needs one number";
        }
    } else if (token == "place") {
        game::Placement placement{};
        placement.assetName = engine::nextToken(line);
        if (placement.assetName.empty() || !engine::parseVec3(line, placement.position) ||
            !engine::parseFloat(engine::nextToken(line), placement.rotY) ||
            !engine::parseFloat(engine::nextToken(line), placement.scale) || !atLineEnd(line)) {
            return "expected 'place <asset> <x> <y> <z> <rotY> <scale>'";
        }
        if (placement.position.z > 0.0F || placement.position.z < -game::ChunkPrefab::kLength) {
            return "z outside [-12, 0]";
        }
        if (placement.scale <= 0.0F) {
            return "scale must be positive";
        }
        chunk.placements.push_back(placement);
    } else {
        return "unknown keyword '" + std::string(token) + "'";
    }
    return {};
}

} // namespace

namespace game {

bool ChunkPrefab::hasTag(std::string_view tag) const {
    return std::ranges::find(tags, tag) != tags.end();
}

ChunkParseResult parseChunk(std::string_view data, std::string_view name) {
    ChunkPrefab chunk{};
    chunk.name = name;

    int lineNumber{0};
    while (!data.empty()) {
        ++lineNumber;
        std::string_view line = engine::nextLine(data);
        const std::string_view token = engine::nextToken(line);
        if (const std::string error = parseLine(line, token, chunk); !error.empty()) {
            return fail(name, lineNumber, error);
        }
    }

    if (chunk.tags.empty()) {
        return fail(name, lineNumber, "no 'tag' line");
    }
    if (chunk.placements.empty()) {
        return fail(name, lineNumber, "no 'place' line");
    }

    return ChunkParseResult{
        .prefab = std::move(chunk),
        .error = {},
    };
}

ChunkParseResult loadChunk(const std::filesystem::path& path) {
    std::error_code ec;
    const std::optional<std::string> result = engine::readTextFile(path, ec);
    if (!result) {
        return ChunkParseResult{
            .prefab = std::nullopt,
            .error = engine::readFileError(path, ec),
        };
    }
    ChunkParseResult chunk = parseChunk(*result, path.string());

    if (chunk.prefab) {
        chunk.prefab->name = path.stem().string();
    }
    return chunk;
}

} // namespace game
