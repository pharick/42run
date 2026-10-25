#pragma once

#include "engine/math/vec.hpp"

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace game {

enum class ColliderKind : std::uint8_t {
    None,
    Box,
    Sphere,
};

struct KitAsset {
    std::string name;
    std::string file;
    int triangles{0};
    math::Vec3 boundsMin;
    math::Vec3 boundsMax;
    ColliderKind collider{ColliderKind::None};
    float radius{0.0F}; // for sphere collider only
};

class Kit {
public:
    [[nodiscard]] bool load(const std::filesystem::path& path);

    [[nodiscard]] std::span<const KitAsset> assets() const noexcept;
    [[nodiscard]] const KitAsset* find(std::string_view name) const noexcept;

private:
    [[nodiscard]] bool parseKit(std::string_view data, std::string_view name);

    std::vector<KitAsset> assets_;
};

} // namespace game
