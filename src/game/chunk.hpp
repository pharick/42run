#pragma once

#include "engine/math/vec.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace game {

struct KitAsset;

struct Placement {
    std::string assetName;
    math::Vec3 position;
    float rotY{0.0F};
    float scale{1.0F};
    const KitAsset* kitAsset{nullptr};
};

struct ChunkPrefab {
    static constexpr float kLength{12.0F};

    std::string name;
    std::vector<std::string> tags;
    float exitY{0.0F};
    float ceilingY{3.0F};
    std::vector<Placement> placements;

    [[nodiscard]] bool hasTag(std::string_view tag) const;
};

struct ChunkParseResult {
    std::optional<ChunkPrefab> prefab;
    std::string error;
};

[[nodiscard]] ChunkParseResult parseChunk(std::string_view data, std::string_view name);
[[nodiscard]] ChunkParseResult loadChunk(const std::filesystem::path& path);

} // namespace game
