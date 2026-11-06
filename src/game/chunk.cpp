#include "game/chunk.hpp"

#include "engine/io.hpp"
#include "engine/parsing.hpp"
#include "game/lane_occupancy.hpp"

#include <algorithm>
#include <iostream>
#include <string>
#include <system_error>
#include <utility>

namespace game {

namespace {

/** The failed result; `error` is compiler style, "<name>:<line>: <message>", printable as is. */
ChunkParseResult fail(std::string_view name, int line, std::string_view message) {
    return ChunkParseResult{
        .prefab = std::nullopt,
        .error = engine::parseError(name, line, message),
    };
}

bool atLineEnd(std::string_view line) {
    return engine::nextToken(line).empty();
}

/** Parses the rest of a 'ramp' line into chunk; returns the error message, empty on success. */
std::string parseRamp(std::string_view line, ChunkPrefab& chunk) {
    float rampZ{};
    float rampLength{};
    if (!engine::parseNumber(engine::nextToken(line), rampZ) ||
        !engine::parseNumber(engine::nextToken(line), rampLength) || !atLineEnd(line)) {
        return "'ramp' needs two numbers";
    }
    if (rampZ < -ChunkPrefab::kLength || rampZ > 0.0F) {
        return "ramp z outside [-12, 0]";
    }
    if (rampLength <= 0.0F) {
        return "ramp length must be positive";
    }
    if (rampZ - rampLength < -ChunkPrefab::kLength) {
        return "ramp runs past the far edge";
    }
    chunk.rampZ = rampZ;
    chunk.rampLength = rampLength;
    return {};
}

std::string parseLine(std::string_view line, std::string_view token, ChunkPrefab& chunk) {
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
        if (!engine::parseNumber(engine::nextToken(line), chunk.exitY) || !atLineEnd(line)) {
            return "'exitY' needs one number";
        }
    } else if (token == "ramp") {
        return parseRamp(line, chunk);
    } else if (token == "ceilingY") {
        if (!engine::parseNumber(engine::nextToken(line), chunk.ceilingY) || !atLineEnd(line)) {
            return "'ceilingY' needs one number";
        }
    } else if (token == "place") {
        Placement placement{};
        placement.assetName = engine::nextToken(line);
        if (placement.assetName.empty() || !engine::parseVec3(line, placement.position) ||
            !engine::parseNumber(engine::nextToken(line), placement.rotY) ||
            !engine::parseNumber(engine::nextToken(line), placement.scale) || !atLineEnd(line)) {
            return "expected 'place <asset> <x> <y> <z> <rotY> <scale>'";
        }
        if (placement.position.z > 0.0F || placement.position.z < -ChunkPrefab::kLength) {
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

/* ChunkPrefab */

bool ChunkPrefab::hasTag(std::string_view tag) const {
    return std::ranges::find(tags, tag) != tags.end();
}

float ChunkPrefab::floorAt(float z) const noexcept {
    if (rampLength <= 0.0F || z >= rampZ) {
        return 0.0F;
    }
    if (z <= rampZ - rampLength) {
        return exitY;
    }
    return ((rampZ - z) / rampLength) * exitY;
}

/* ChunkLibrary */

bool ChunkLibrary::loadDirectory(const std::filesystem::path& dir) {
    std::error_code ec;
    std::vector<std::filesystem::directory_entry> entries{
        std::filesystem::directory_iterator(dir, ec), {}};
    if (ec) {
        std::cerr << dir.string() << ": failed to read directory (" << ec.message() << ")\n";
        return false;
    }

    std::ranges::sort(entries, {}, [](const auto& entry) { return entry.path().filename(); });

    int chunksLoaded{0};
    for (const auto& entry : entries) {
        if (!entry.is_regular_file()) {
            continue;
        }
        const auto& path = entry.path();
        if (path.extension() != ".chunk") {
            continue;
        }
        auto result = loadChunk(path);
        if (!result.prefab) {
            std::cerr << result.error << "\n";
            return false;
        }
        add(std::move(*result.prefab));
        ++chunksLoaded;
    }

    if (chunksLoaded == 0) {
        std::cerr << dir.string() << ": no .chunk files found\n";
        return false;
    }
    return true;
}

void ChunkLibrary::add(ChunkPrefab chunk) {
    chunks_.push_back(std::move(chunk));
}

int ChunkLibrary::resolveAssets(const Kit& kit) {
    int unresolved{0};
    for (auto& chunk : chunks_) {
        for (auto& placement : chunk.placements) {
            placement.kitAsset = kit.find(placement.assetName);
            if (placement.kitAsset == nullptr) {
                std::cerr << chunk.name << ": unknown asset '" << placement.assetName << "'\n";
                ++unresolved;
                continue;
            }
        }

        if (chunk.hasTag("kit")) {
            const auto occupancy = LaneOccupancy::of(chunk);
            if (!occupancy.allFree()) {
                std::cerr << chunk.name << ": kit chunk must have no obstacles\n";
                ++unresolved;
            }
        }
    }

    return unresolved;
}

std::span<const ChunkPrefab> ChunkLibrary::chunks() const noexcept {
    return chunks_;
}

const ChunkPrefab* ChunkLibrary::find(std::string_view name) const noexcept {
    for (const auto& chunk : chunks_) {
        if (chunk.name == name) {
            return &chunk;
        }
    }
    return nullptr;
}

std::vector<const ChunkPrefab*> ChunkLibrary::withTag(std::string_view tag) const {
    std::vector<const ChunkPrefab*> result;
    for (const auto& chunk : chunks_) {
        if (chunk.hasTag(tag)) {
            result.push_back(&chunk);
        }
    }
    return result;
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
