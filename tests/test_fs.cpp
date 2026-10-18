// M0.7: executable-relative asset root (platform::fs) + engine::readFile.

#include "engine/io/io.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

TEST_CASE("executablePath is absolute and names this test binary", "[platform][fs]") {
    const fs::path exe = platform::fs::executablePath();
    REQUIRE_FALSE(exe.empty());
    CHECK(exe.is_absolute());
    CHECK(fs::exists(exe));
    CHECK(exe.filename().string().starts_with("test_fs")); // "test_fs" or "test_fs.exe"
}

TEST_CASE("assetRoot is the assets/ directory next to the binary", "[platform][fs]") {
    const fs::path root = platform::fs::assetRoot();
    INFO("asset root: " << root);
    REQUIRE_FALSE(root.empty());
    CHECK(root.is_absolute());
    CHECK(root.filename() == "assets");
    CHECK(fs::is_directory(root)); // copied next to the binaries by CMake
}

TEST_CASE("readFile", "[engine][io]") {
    SECTION("reads kit.json completely") {
        const fs::path path = fs::path(platform::fs::assetRoot()) / "kit.json";
        const auto result = engine::readFile(path);
        REQUIRE(result.has_value());
        // value_or: clang-tidy's unchecked-optional-access does not see REQUIRE as a guard
        const Bytes bytes = result.value_or(Bytes{});
        REQUIRE_FALSE(bytes.empty());
        CHECK(bytes.front() == '{');
        std::error_code ec;
        CHECK(bytes.size() == fs::file_size(path, ec));
    }

    SECTION("missing file is nullopt") {
        CHECK_FALSE(engine::readFile("/definitely/not/here/nothing.bin").has_value());
    }

    SECTION("directory is nullopt") {
        CHECK_FALSE(engine::readFile(platform::fs::assetRoot()).has_value());
    }

    SECTION("empty file is an empty vector, not an error") {
        std::error_code ec;
        const fs::path path = fs::temp_directory_path(ec) / "42run_test_fs_empty.bin";
        REQUIRE_FALSE(ec);
        {
            std::ofstream touch(path, std::ios::binary);
        }
        const auto result = engine::readFile(path);
        fs::remove(path, ec);
        REQUIRE(result.has_value());
        CHECK(result.value_or(Bytes{1}).empty()); // the fallback is non-empty on purpose
    }
}
