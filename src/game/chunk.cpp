#include "game/chunk.hpp"

#include "engine/io.hpp"
#include "engine/parsing.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace game {

namespace {

// Diagnostics are compiler style, "<name>:<line>: <message>", so a caller can print them as is.
ChunkParseResult fail(std::string_view name, int line, std::string_view message) {
    return ChunkParseResult{
        .data = std::nullopt,
        .error = std::string(name) + ':' + std::to_string(line) + ": " + std::string(message),
    };
}

bool atLineEnd(std::string_view line) {
    return engine::nextToken(line).empty();
}

std::string parseLine(std::string_view line, std::string_view token, ChunkData& chunk) {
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
        Placement placement{};
        placement.assetName = engine::nextToken(line);
        if (placement.assetName.empty() || !engine::parseVec3(line, placement.position) ||
            !engine::parseFloat(engine::nextToken(line), placement.rotY) ||
            !engine::parseFloat(engine::nextToken(line), placement.scale) || !atLineEnd(line)) {
            return "expected 'place <asset> <x> <y> <z> <rotY> <scale>'";
        }
        if (placement.position.z > 0.0F || placement.position.z < -ChunkData::kLength) {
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

bool ChunkData::hasTag(std::string_view tag) const {
    return std::ranges::find(tags, tag) != tags.end();
}

ChunkParseResult parseChunk(std::string_view data, std::string_view name) {
    ChunkData chunk{};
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
        .data = std::move(chunk),
        .error = {},
    };
}

ChunkParseResult loadChunk(const std::filesystem::path& path) {
    auto result = engine::readFile(path);
    if (!result) {
        return ChunkParseResult{
            .data = std::nullopt,
            .error = path.string() + ": failed to read file",
        };
    }
    auto chunk =
        parseChunk(std::string_view(reinterpret_cast<const char*>(result->data()), result->size()),
                   path.string());

    if (chunk.data) {
        chunk.data->name = path.stem().string();
    }
    return chunk;
}

} // namespace game
