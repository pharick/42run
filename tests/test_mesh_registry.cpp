// game/mesh_registry: the whole kit uploaded once through the fake GL table. The registry is in
// kit order, so an asset's index is its mesh, and the kit's cached triangle column agrees with the
// OBJ files, so a stale kit.txt fails here instead of at launch.
#include "game/kit.hpp"
#include "game/mesh_registry.hpp"
#include "platform/fs/fs.hpp"
#include "support/fake_gl.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <string>
#include <utility>

using fakegl::g;
using game::AssetId;
using game::Kit;
using game::MeshRegistry;
namespace fs = std::filesystem;

namespace {

fs::path assetRoot() {
    return {platform::fs::assetRoot()};
}

Kit realKit() {
    Kit kit;
    REQUIRE(kit.load(assetRoot() / "kit.txt"));
    return kit;
}

// A throwaway asset root holding one kit.txt; the models directory stays empty.
struct TempRoot {
    fs::path dir;
    explicit TempRoot(const std::string& kitText)
        : dir{fs::temp_directory_path() / ("42run_registry_" + std::to_string(Catch::rngSeed()))} {
        fs::create_directories(dir / "models");
        std::ofstream(dir / "kit.txt") << kitText;
    }
    ~TempRoot() { fs::remove_all(dir); }
    TempRoot(const TempRoot&) = delete;
    TempRoot& operator=(const TempRoot&) = delete;
    TempRoot(TempRoot&&) = delete;
    TempRoot& operator=(TempRoot&&) = delete;
};

} // namespace

TEST_CASE("MeshRegistry::load uploads every kit asset in kit order", "[game][registry][assets]") {
    fakegl::install();
    const Kit kit = realKit();
    std::optional<MeshRegistry> loaded = MeshRegistry::load(kit, assetRoot());
    REQUIRE(loaded.has_value());
    if (!loaded) {
        return; // clang-tidy does not see through REQUIRE
    }
    const MeshRegistry& registry = *loaded;

    CHECK(registry.size() == kit.assets().size());
    CHECK(g.liveVaos.size() == kit.assets().size());

    SECTION("an asset's index is its mesh: every one is live, and no two share a VAO") {
        std::set<GLuint> vaos;
        for (const game::KitAsset& asset : kit.assets()) {
            INFO(asset.name);
            REQUIRE(asset.index < registry.size());
            const GLuint vao = registry.mesh(asset.index).vao();
            CHECK(g.liveVaos.contains(vao));
            CHECK(vaos.insert(vao).second);
            // The mesh at that index is this asset's file, not a neighbour's.
            CHECK(registry.mesh(asset.index).indexCount() == 3 * asset.triangles);
        }
        CHECK(vaos.size() == kit.assets().size());
    }

    SECTION("the kit's triangle column matches the OBJ files, per asset and in total") {
        std::size_t kitTotal = 0;
        std::size_t i = 0;
        for (const game::KitAsset& asset : kit.assets()) {
            INFO(asset.name << " (" << asset.file << ")");
            // Three indices per triangle; the kit column is what json2kit read from the same file.
            CHECK(registry.mesh(i).indexCount() == 3 * asset.triangles);
            kitTotal += static_cast<std::size_t>(asset.triangles);
            ++i;
        }
        CHECK(registry.triangleCount() == kitTotal);
        CHECK(registry.triangleCount() == 3628); // tools/json2kit.py's total, see test_kit
    }

    SECTION("a moved registry keeps its meshes and ids") {
        const game::KitAsset* boxAsset = kit.find("box");
        REQUIRE(boxAsset != nullptr);
        const AssetId box = boxAsset != nullptr ? boxAsset->index : 0;
        const GLuint vao = registry.mesh(box).vao();
        MeshRegistry moved = std::move(*loaded);
        CHECK(moved.mesh(box).vao() == vao);
        CHECK(moved.size() == kit.assets().size());
    }
}

TEST_CASE("MeshRegistry::load fails when a kit asset's file is missing", "[game][registry]") {
    fakegl::install();
    const TempRoot root("asset ghost models/ghost.obj 12 0 0 0 1 1 1 none\n");
    Kit kit;
    REQUIRE(kit.load(root.dir / "kit.txt"));
    // loadObj prints "<path>: cannot read file (...)"; the registry adds nothing and returns
    // nullopt.
    CHECK_FALSE(MeshRegistry::load(kit, root.dir).has_value());
    CHECK(g.liveVaos.empty()); // nothing leaked from a failed load
}

TEST_CASE("MeshRegistry::load on an empty kit is an empty registry", "[game][registry]") {
    fakegl::install();
    const Kit kit; // never loaded: no assets
    const std::optional<MeshRegistry> loaded = MeshRegistry::load(kit, assetRoot());
    REQUIRE(loaded.has_value());
    if (!loaded) {
        return;
    }
    CHECK(loaded->size() == 0);
    CHECK(loaded->triangleCount() == 0);
}

TEST_CASE("The kit's box bounds are Game::kBoxMeshSize", "[game][registry][assets]") {
    // Game scales the box mesh from these bounds to Player::kSize; the kit column must agree.
    const Kit kit = realKit();
    const game::KitAsset* box = kit.find("box");
    REQUIRE(box != nullptr);
    const math::Vec3 size = box->boundsMax - box->boundsMin;
    CHECK_THAT(size.x, Catch::Matchers::WithinAbs(0.6, 1e-3));
    CHECK_THAT(size.y, Catch::Matchers::WithinAbs(0.606, 1e-3));
    CHECK_THAT(size.z, Catch::Matchers::WithinAbs(0.62, 1e-3));
}
