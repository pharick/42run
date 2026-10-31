#pragma once

#include "engine/math/vec.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace game {

/** How an asset collides: not at all, by its bounds box, or by a sphere of `radius`. */
enum class ColliderKind : std::uint8_t {
    None,
    Box,
    Sphere,
};

/** One line of assets/kit.txt: an asset's model file, its triangle count, bounds and collider. */
struct KitAsset {
    std::string name;
    std::string file;     // model path relative to the asset root
    int triangles{0};     // > 0
    math::Vec3 boundsMin; // model space, m
    math::Vec3 boundsMax; // model space, m
    ColliderKind collider{ColliderKind::None};
    float radius{0.0F}; // m, sphere collider only
};

/** A named socket of an asset, model space: where a child part's pivot goes. */
struct KitAttachment {
    std::string asset;
    std::string point;
    math::Vec3 offset; // model space, m
};

/** The asset table from assets/kit.txt. Owns the KitAsset records that Placements point at. */
class Kit {
public:
    /** Reads and parses the kit file; prints the reason and returns false on failure. */
    [[nodiscard]] bool load(const std::filesystem::path& path);

    [[nodiscard]] std::span<const KitAsset> assets() const noexcept;
    /** The asset called `name`, or null. Valid as long as the Kit lives. */
    [[nodiscard]] const KitAsset* find(std::string_view name) const noexcept;

    /** The socket `point` of `asset`, or nullopt. Linear scan: resolve once, not per frame. */
    [[nodiscard]] std::optional<math::Vec3> attach(std::string_view asset,
                                                   std::string_view point) const noexcept;
    [[nodiscard]] std::span<const KitAttachment> attachments() const noexcept;

private:
    /**
     * Parses `asset <name> <file> <triangles> <min xyz> <max xyz> <none|box|sphere [radius]>`
     * lines, and `attach <asset> <point> <offset xyz>` lines, ignoring blank lines and `#`
     * comments; names must be unique. Prints "<name>:<line>: <reason>" and returns false on error.
     * An attach line must follow its asset's line.
     */
    [[nodiscard]] bool parseKit(std::string_view data, std::string_view name);
    /** Parses one line; returns the error reason, empty on success or for blanks and comments. */
    [[nodiscard]] std::string parseLine(std::string_view line);
    /** Parses rest of an 'asset' line into assets_; returns error reason or empty string. */
    [[nodiscard]] std::string parseAsset(std::string_view line);
    /** Parses rest of an 'attach' line into attachments_; returns error reason or empty string. */
    [[nodiscard]] std::string parseAttachment(std::string_view line);

    std::vector<KitAsset> assets_;
    std::vector<KitAttachment> attachments_;
};

} // namespace game
