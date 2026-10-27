#include "game/kit.hpp"

#include "engine/io.hpp"
#include "engine/parsing.hpp"

#include <algorithm>
#include <iostream>
#include <system_error>
#include <utility>

namespace {

bool fail(std::string_view name, int line, std::string_view message) {
    std::cerr << engine::parseError(name, line, message) << "\n";
    return false;
}

std::string parseLine(std::string_view line, std::vector<game::KitAsset>& assets) {
    // asset <name> <file> <tris> <min x y z> <max x y z> <none|box|sphere [radius]>

    std::string_view token = engine::nextToken(line);
    if (token.empty() || token[0] == '#') {
        return {};
    }

    if (token != "asset") {
        return "unknown keyword '" + std::string(token) + "'";
    }

    game::KitAsset asset{};
    token = engine::nextToken(line);

    if (token.empty()) {
        return "expected asset name";
    }
    asset.name = std::string(token);
    if (std::ranges::find_if(assets, [&](const game::KitAsset& a) {
            return a.name == asset.name;
        }) != assets.end()) {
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
    if (!engine::parseInt(token, asset.triangles) || asset.triangles <= 0) {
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
        asset.collider = game::ColliderKind::None;
    } else if (token == "box") {
        asset.collider = game::ColliderKind::Box;
    } else if (token == "sphere") {
        asset.collider = game::ColliderKind::Sphere;
        token = engine::nextToken(line);
        if (token.empty()) {
            return "expected sphere radius";
        }
        if (!engine::parseFloat(token, asset.radius) || asset.radius <= 0.0F) {
            return "bad sphere radius";
        }
    } else {
        return "bad asset collider kind";
    }

    token = engine::nextToken(line);
    if (!token.empty()) {
        return "unexpected extra tokens";
    }

    assets.push_back(std::move(asset));
    return {};
}

} // namespace

namespace game {

bool Kit::parseKit(std::string_view data, std::string_view name) {
    assets_.clear();

    int lineNumber{0};
    while (!data.empty()) {
        ++lineNumber;
        if (std::string reason = parseLine(engine::nextLine(data), assets_); !reason.empty()) {
            assets_.clear();
            return fail(name, lineNumber, reason);
        }
    }
    if (assets_.empty()) {
        assets_.clear();
        return fail(name, lineNumber, "no assets");
    }
    return true;
}

bool Kit::load(const std::filesystem::path& path) {
    std::error_code ec;
    const std::optional<std::string> data = engine::readTextFile(path, ec);
    if (!data) {
        std::cerr << engine::readFileError(path, ec) << "\n";
        return false;
    }
    return parseKit(*data, path.string());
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

} // namespace game
