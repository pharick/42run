#include "game/world/kit.hpp"

#include "engine/io/io.hpp"
#include "engine/io/parsing.hpp"

#include <algorithm>
#include <iostream>
#include <system_error>
#include <utility>

namespace game {

namespace {

/** Prints "<name>:<line>: <message>" for a bad line and returns nullopt. */
std::optional<Kit> fail(std::string_view name, int line, std::string_view message) {
    std::cerr << engine::parseError(name, line, message) << "\n";
    return std::nullopt;
}

/** Prints "<name>: <message>" for something wrong with the file as a whole and returns nullopt. */
std::optional<Kit> fail(std::string_view name, std::string_view message) {
    std::cerr << engine::parseError(name, message) << "\n";
    return std::nullopt;
}

} // namespace

std::string Kit::parseAsset(std::string_view line) {
    // asset <name> <file> <tris> <min x y z> <max x y z> <none|box|sphere [radius]>
    KitAsset asset{};
    std::string_view token = engine::nextToken(line);

    if (token.empty()) {
        return "expected asset name";
    }
    asset.name = std::string(token);
    if (std::ranges::find_if(assets_, [&](const KitAsset& a) { return a.name == asset.name; }) !=
        assets_.end()) {
        return "duplicate asset name";
    }

    token = engine::nextToken(line);
    if (token.empty()) {
        return "expected asset file";
    }
    asset.file = std::string(token);

    token = engine::nextToken(line);
    if (token.empty()) {
        return "expected asset triangles";
    }
    if (!engine::parseNumber(token, asset.triangles) || asset.triangles <= 0) {
        return "bad asset triangles";
    }

    if (!engine::parseVec3(line, asset.boundsMin)) {
        return "bad asset bounds min";
    }
    if (!engine::parseVec3(line, asset.boundsMax)) {
        return "bad asset bounds max";
    }
    if (asset.boundsMin.x > asset.boundsMax.x || asset.boundsMin.y > asset.boundsMax.y ||
        asset.boundsMin.z > asset.boundsMax.z) {
        return "bad asset bounds min/max";
    }

    token = engine::nextToken(line);
    if (token.empty()) {
        return "expected asset collider kind";
    }
    if (token == "none") {
        asset.collider = ColliderKind::None;
    } else if (token == "box") {
        asset.collider = ColliderKind::Box;
    } else if (token == "sphere") {
        asset.collider = ColliderKind::Sphere;
        token = engine::nextToken(line);
        if (token.empty()) {
            return "expected sphere radius";
        }
        if (!engine::parseNumber(token, asset.radius) || asset.radius <= 0.0F) {
            return "bad sphere radius";
        }
    } else {
        return "bad asset collider kind";
    }

    if (!engine::atLineEnd(line)) {
        return "unexpected extra tokens";
    }

    asset.index = assets_.size(); // its AssetId is its position in the kit
    assets_.push_back(std::move(asset));
    return {};
}

std::string Kit::parseAttachment(std::string_view line) {
    // attach <asset> <point> <x> <y> <z>

    KitAttachment attachment{};
    std::string_view token = engine::nextToken(line);

    if (token.empty()) {
        return "expected attachment asset name";
    }
    attachment.asset = std::string(token);
    if (!find(attachment.asset)) {
        return "unknown attachment asset";
    }

    token = engine::nextToken(line);
    if (token.empty()) {
        return "expected attachment point name";
    }
    attachment.point = std::string(token);

    if (std::ranges::find_if(attachments_, [&](const KitAttachment& a) {
            return a.asset == attachment.asset && a.point == attachment.point;
        }) != attachments_.end()) {
        return "duplicate attachment point";
    }

    if (!engine::parseVec3(line, attachment.offset)) {
        return "bad attachment offset";
    }

    if (!engine::atLineEnd(line)) {
        return "unexpected extra tokens";
    }

    attachments_.push_back(std::move(attachment));
    return {};
}

std::string Kit::parseObstacle(std::string_view line) {
    // obstacle <asset> <context>
    KitObstacle obstacle{};
    std::string_view token = engine::nextToken(line);

    if (token.empty()) {
        return "expected obstacle asset name";
    }
    obstacle.asset = std::string(token);
    const KitAsset* asset = find(obstacle.asset);
    if (!asset) {
        return "unknown obstacle asset";
    }
    if (asset->collider != ColliderKind::Box) {
        return "obstacle asset needs a box collider";
    }
    if (std::ranges::find_if(obstacles_, [&](const KitObstacle& o) {
            return o.asset == obstacle.asset;
        }) != obstacles_.end()) {
        return "duplicate obstacle asset";
    }

    token = engine::nextToken(line);
    if (token.empty()) {
        return "expected obstacle context";
    }
    if (token == "any") {
        obstacle.context = ObstacleContext::Any;
    } else if (token == "indoor") {
        obstacle.context = ObstacleContext::Indoor;
    } else if (token == "outdoor") {
        obstacle.context = ObstacleContext::Outdoor;
    } else {
        return "bad obstacle context";
    }

    if (!engine::atLineEnd(line)) {
        return "unexpected extra tokens";
    }

    obstacles_.push_back(std::move(obstacle));
    return {};
}

std::string Kit::parseLight(std::string_view line) {
    // light <asset> <x> <y> <z> <r> <g> <b> <radius>
    if (assets_.empty()) {
        return "light line must follow an asset line";
    }
    KitLight light{};
    std::string_view token = engine::nextToken(line);

    if (token.empty()) {
        return "expected light asset name";
    }
    const std::string assetName(token);
    const KitAsset* asset = find(assetName);
    if (!asset) {
        return "unknown light asset";
    }
    if (asset != &assets_.back()) {
        return "light line must follow its asset line";
    }
    if (asset->light) {
        return "duplicate light for asset";
    }

    if (!engine::parseVec3(line, light.offset)) {
        return "bad light offset";
    }
    if (!engine::parseVec3(line, light.color)) {
        return "bad light color";
    }
    token = engine::nextToken(line);
    if (token.empty()) {
        return "expected light radius";
    }
    if (!engine::parseNumber(token, light.radius) || light.radius <= 0.0F) {
        return "bad light radius";
    }

    if (!engine::atLineEnd(line)) {
        return "unexpected extra tokens";
    }

    assets_.back().light = light;
    return {};
}

std::string Kit::parseLine(std::string_view line) {
    std::string_view token = engine::nextToken(line);

    if (token.empty() || token[0] == '#') {
        return {};
    }
    if (token == "asset") {
        return parseAsset(line);
    }
    if (token == "attach") {
        return parseAttachment(line);
    }
    if (token == "obstacle") {
        return parseObstacle(line);
    }
    if (token == "light") {
        return parseLight(line);
    }

    return "unknown keyword '" + std::string(token) + "'";
}

std::optional<Kit> Kit::parse(std::string_view data, std::string_view name) {
    // Built in a local kit: a bad line returns nothing, so no half-read table can get out.
    Kit kit;
    int lineNumber{0};
    while (!data.empty()) {
        ++lineNumber;
        if (std::string reason = kit.parseLine(engine::nextLine(data)); !reason.empty()) {
            return fail(name, lineNumber, reason);
        }
    }

    if (kit.assets_.empty()) {
        return fail(name, "no assets");
    }

    return kit;
}

std::optional<Kit> Kit::load(const std::filesystem::path& path) {
    std::error_code ec;
    const std::optional<std::string> data = engine::readTextFile(path, ec);
    if (!data) {
        std::cerr << engine::readFileError(path, ec) << "\n";
        return std::nullopt;
    }
    return parse(*data, path.string());
}

std::span<const KitAsset> Kit::assets() const noexcept {
    return {assets_.data(), assets_.size()};
}

const KitAsset* Kit::find(std::string_view name) const noexcept {
    for (const auto& asset : assets_) {
        if (asset.name == name) {
            return &asset;
        }
    }
    return nullptr;
}

std::span<const KitObstacle> Kit::obstacles() const noexcept {
    return {obstacles_.data(), obstacles_.size()};
}

std::optional<math::Vec3> Kit::attach(std::string_view asset,
                                      std::string_view point) const noexcept {
    for (const auto& attachment : attachments_) {
        if (attachment.asset == asset && attachment.point == point) {
            return attachment.offset;
        }
    }
    return std::nullopt;
}

std::span<const KitAttachment> Kit::attachments() const noexcept {
    return {attachments_.data(), attachments_.size()};
}

std::optional<AssetId> Kit::resolve(std::string_view name, std::string_view owner) const {
    const KitAsset* asset = find(name);
    if (!asset) {
        std::cerr << "game: kit has no asset called '" << name << "' for the " << owner << "\n";
        return std::nullopt;
    }
    return asset->index;
}

bool Kit::resolve(std::span<const std::string_view> names, std::span<AssetId> out,
                  std::string_view owner) const {
    if (names.size() != out.size()) {
        return false;
    }
    for (std::size_t i = 0; i < names.size(); ++i) {
        const std::optional<AssetId> id = resolve(names[i], owner);
        if (!id) {
            return false; // the one-name resolve printed the reason
        }
        out[i] = *id;
    }
    return true;
}

} // namespace game
