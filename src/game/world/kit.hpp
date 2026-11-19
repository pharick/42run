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

/** Position of an asset in the Kit; also the index of its mesh in the MeshRegistry. */
using AssetId = std::size_t;

/** How an asset collides: not at all, by its bounds box, or by a sphere of `radius`. */
enum class ColliderKind : std::uint8_t {
    None,
    Box,
    Sphere,
};

/** A point light an asset carries, model space; one `light` line of kit.txt. */
struct KitLight {
    math::Vec3 offset;  // model space, m
    math::Vec3 color;   // linear rgb, intensity folded in
    float radius{0.0F}; // m, reach; no contribution beyond; > 0
};

/** One line of assets/kit.txt: an asset's model file, its triangle count, bounds and collider. */
struct KitAsset {
    std::string name;
    std::string file;     // model path relative to the asset root
    int triangles{0};     // > 0
    math::Vec3 boundsMin; // model space, m
    math::Vec3 boundsMax; // model space, m
    ColliderKind collider{ColliderKind::None};
    float radius{0.0F};            // m, sphere collider only
    AssetId index{0};              // position in the kit
    std::optional<KitLight> light; // set by a `light` line following the asset line
};

/** A named socket of an asset, model space: where a child part's pivot goes. */
struct KitAttachment {
    std::string asset;
    std::string point;
    math::Vec3 offset; // model space, m
};

/** Where an obstacle may be spawned, matched against a chunk's tags. */
enum class ObstacleContext : std::uint8_t {
    Any,
    Indoor,
    Outdoor,
};

/** One `obstacle` line of kit.txt: an asset the spawner may place, and how. */
struct KitObstacle {
    std::string asset;
    ObstacleContext context{ObstacleContext::Any}; // one lane wide; where it may spawn
};

/** The asset table from assets/kit.txt. Owns the KitAsset records that Placements point at. */
class Kit {
public:
    /**
     * Parses the text of kit.txt: `asset <name> <file> <triangles> <min xyz> <max xyz>
     * <none|box|sphere [radius]>`, `light <asset> <offset xyz> <color rgb> <radius>`,
     * `attach <asset> <point> <offset xyz>` and `obstacle <asset> <any|indoor|outdoor>` lines,
     * ignoring blank lines and `#` comments. Names must be unique, and an attach, light or
     * obstacle line must follow its asset's line. `name` labels diagnostics. Prints
     * "<name>:<line>: <reason>", or "<name>: no assets" for a file without any, and returns
     * nullopt.
     */
    [[nodiscard]] static std::optional<Kit> parse(std::string_view data, std::string_view name);
    /** readTextFile + parse; prints the reason and returns nullopt on error. */
    [[nodiscard]] static std::optional<Kit> load(const std::filesystem::path& path);

    Kit() = default; // an empty kit: no assets

    // Move-only: Placements point at the KitAsset records, and a move keeps them where they
    // are. A copy would leave every pointer in the kit it was copied from.
    Kit(const Kit&) = delete;
    Kit(Kit&&) noexcept = default;

    Kit& operator=(const Kit&) = delete;
    Kit& operator=(Kit&&) noexcept = default;

    ~Kit() = default;

    [[nodiscard]] std::span<const KitAsset> assets() const noexcept;
    /** The asset called `name`, or null. Valid as long as the Kit lives. */
    [[nodiscard]] const KitAsset* find(std::string_view name) const noexcept;

    /** The spawnable obstacles in file order. */
    [[nodiscard]] std::span<const KitObstacle> obstacles() const noexcept;

    /** The socket `point` of `asset`, or nullopt. Linear scan: resolve once, not per frame. */
    [[nodiscard]] std::optional<math::Vec3> attach(std::string_view asset,
                                                   std::string_view point) const noexcept;
    [[nodiscard]] std::span<const KitAttachment> attachments() const noexcept;
    /**
     * attach(), for a socket that must be there: a missing one prints "game: <asset> has no
     * '<point>' attach line", which names the kit line to add, and returns nullopt.
     */
    [[nodiscard]] std::optional<math::Vec3> socket(std::string_view asset,
                                                   std::string_view point) const;

    /**
     * The AssetId of the asset called `name`. For an unknown name prints "game: kit has no asset
     * called '<name>' for the <owner>" and returns nullopt.
     */
    [[nodiscard]] std::optional<AssetId> resolve(std::string_view name,
                                                 std::string_view owner) const;
    /**
     * Writes the AssetId of each of `names` into `out` (same length, same order). Stops at the
     * first unknown name, which is printed as above, and returns false.
     */
    [[nodiscard]] bool resolve(std::span<const std::string_view> names, std::span<AssetId> out,
                               std::string_view owner) const;

private:
    /** Parses one line; returns the error reason, empty on success or for blanks and comments. */
    [[nodiscard]] std::string parseLine(std::string_view line);
    /** Parses rest of an 'asset' line into assets_; returns error reason or empty string. */
    [[nodiscard]] std::string parseAsset(std::string_view line);
    /** Parses rest of an 'attach' line into attachments_; returns error reason or empty string. */
    [[nodiscard]] std::string parseAttachment(std::string_view line);
    /** Parses rest of an 'obstacle' line into obstacles_; returns error reason or empty string. */
    [[nodiscard]] std::string parseObstacle(std::string_view line);
    /** Parses rest of a 'light' line onto the last asset; returns error reason or empty string. */
    [[nodiscard]] std::string parseLight(std::string_view line);

    std::vector<KitAsset> assets_;
    std::vector<KitAttachment> attachments_;
    std::vector<KitObstacle> obstacles_;
};

} // namespace game
