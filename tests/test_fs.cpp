// M0.7: executable-relative asset root (platform::fs) + engine::readFile / readTextFile.

#include "engine/io/io.hpp"
#include "platform/fs/fs.hpp"
#include "support/capture_stderr.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <optional>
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

TEST_CASE("assetRoot is the assets/ directory next to the binary", "[platform][fs][assets]") {
    const fs::path root = platform::fs::assetRoot();
    INFO("asset root: " << root);
    REQUIRE_FALSE(root.empty());
    CHECK(root.is_absolute());
    CHECK(root.filename() == "assets");
    CHECK(fs::is_directory(root)); // copied next to the binaries by CMake
}

TEST_CASE("readFile / readTextFile", "[engine][io][assets]") {
    std::error_code ec;

    SECTION("reads kit.json completely") {
        const fs::path path = fs::path(platform::fs::assetRoot()) / "kit.json";
        const auto result = engine::readFile(path, ec);
        REQUIRE(result.has_value());
        CHECK_FALSE(ec);
        // value_or: clang-tidy's unchecked-optional-access does not see REQUIRE as a guard
        const Bytes bytes = result.value_or(Bytes{});
        REQUIRE_FALSE(bytes.empty());
        CHECK(bytes.front() == '{');
        CHECK(bytes.size() == fs::file_size(path, ec));
    }

    SECTION("readTextFile is the same bytes as a string") {
        const fs::path path = fs::path(platform::fs::assetRoot()) / "kit.json";
        const std::optional<std::string> text = engine::readTextFile(path, ec);
        REQUIRE(text.has_value());
        CHECK_FALSE(ec);
        const std::string s = text.value_or(std::string{});
        const Bytes bytes = engine::readFile(path, ec).value_or(Bytes{});
        REQUIRE(s.size() == bytes.size());
        CHECK(std::equal(bytes.begin(), bytes.end(), s.begin(),
                         [](std::uint8_t b, char c) { return b == static_cast<std::uint8_t>(c); }));
    }

    SECTION("missing file is nullopt and sets the code") {
        CHECK_FALSE(engine::readFile("/definitely/not/here/nothing.bin", ec).has_value());
        CHECK(ec);
        CHECK(ec == std::errc::no_such_file_or_directory);
        ec.clear();
        CHECK_FALSE(engine::readTextFile("/definitely/not/here/nothing.txt", ec).has_value());
        CHECK(ec);
    }

    SECTION("directory is nullopt and sets the code") {
        CHECK_FALSE(engine::readFile(platform::fs::assetRoot(), ec).has_value());
        CHECK(ec);
    }

    SECTION("empty file is an empty vector, not an error") {
        const TempDir tmp;
        const fs::path path = tmp.write("empty.bin", "");
        REQUIRE(fs::is_regular_file(path));
        const auto result = engine::readFile(path, ec);
        REQUIRE(result.has_value());
        CHECK(result.value_or(Bytes{1}).empty()); // the fallback is non-empty on purpose
    }
}

TEST_CASE("loadFile / loadTextFile are the readers that print", "[engine][io]") {
    const TempDir tmp;

    SECTION("a file that is there: its content, and nothing printed") {
        const fs::path path = tmp.write("note.txt", "abc\n");
        const CaptureStderr err;
        CHECK(engine::loadTextFile(path) == std::string("abc\n"));
        CHECK(engine::loadFile(path) == Bytes{'a', 'b', 'c', '\n'});
        CHECK(err.str().empty());
    }
    SECTION("a missing file: nullopt, and one line that is readFileError's") {
        const fs::path path = tmp.path() / "missing.txt";
        std::error_code ec;
        REQUIRE_FALSE(engine::readTextFile(path, ec).has_value());
        const std::string line = engine::readFileError(path, ec) + "\n";
        {
            const CaptureStderr err;
            CHECK_FALSE(engine::loadTextFile(path).has_value());
            CHECK(err.str() == line);
        }
        {
            const CaptureStderr err;
            CHECK_FALSE(engine::loadFile(path).has_value());
            CHECK(err.str() == line);
        }
    }
}

TEST_CASE("readFileError is the compiler-style diagnostic", "[engine][io]") {
    const std::error_code ec = std::make_error_code(std::errc::no_such_file_or_directory);
    const std::string message = engine::readFileError("assets/kit.txt", ec);
    CHECK(message == "assets/kit.txt: cannot read file (" + ec.message() + ")");
    CHECK_FALSE(message.ends_with(' '));
    CHECK_FALSE(message.ends_with('.'));
}
