// M4.7: app/best_distance - the one number kept between launches. Round trips through a file in
// the system temp directory; a missing file is a first launch, anything unreadable is a line on
// std::cerr and 0.

#include "app/best_distance.hpp"
#include "support/capture_stderr.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace fs = std::filesystem;
using app::kMaxBestDistance;
using app::loadBestDistance;
using app::saveBestDistance;

namespace {

// A file of the test's scratch directory: the best-distance file unless named.
fs::path fileIn(const TempDir& dir, std::string_view name = "best.txt") {
    return dir.path() / name;
}

void write(const fs::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    REQUIRE(out.good());
}

// The file as text: saveBestDistance writes in text mode, so on Windows the newline is CR LF on
// disk and this read gives it back as the one '\n' the checks compare against. Through rdbuf:
// GCC 12 at -O2 calls a string built from istreambuf_iterator a null dereference.
std::string read(const fs::path& path) {
    std::ifstream in(path);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

} // namespace

TEST_CASE("loadBestDistance: a missing file is a first launch, silently 0", "[app][best]") {
    const TempDir dir;
    const CaptureStderr capture;
    CHECK(loadBestDistance(fileIn(dir)) == 0);
    CHECK(loadBestDistance(fileIn(dir, "no_such_dir/best.txt")) == 0);
    CHECK(capture.str().empty());
}

TEST_CASE("saveBestDistance then loadBestDistance gives the number back", "[app][best]") {
    const TempDir dir;
    const CaptureStderr capture;
    for (const int meters : {0, 1, 42, 1234, 480, 999'999'999}) {
        INFO(meters);
        REQUIRE(saveBestDistance(fileIn(dir), meters));
        CHECK(loadBestDistance(fileIn(dir)) == meters);
    }
    CHECK(capture.str().empty());

    SECTION("the file is the number and a newline, nothing else") {
        REQUIRE(saveBestDistance(fileIn(dir), 1234));
        CHECK(read(fileIn(dir)) == "1234\n");
        // On disk that is 5 bytes, or 6 where the platform's text newline is CR LF.
        const std::uintmax_t bytes = fs::file_size(fileIn(dir));
        CHECK((bytes == 5 || bytes == 6));
    }
    SECTION("a shorter number replaces a longer one whole") {
        REQUIRE(saveBestDistance(fileIn(dir), 123456));
        REQUIRE(saveBestDistance(fileIn(dir), 7));
        CHECK(read(fileIn(dir)) == "7\n");
        CHECK(loadBestDistance(fileIn(dir)) == 7);
    }
    SECTION("out of range is clamped on the way in") {
        REQUIRE(saveBestDistance(fileIn(dir), -5));
        CHECK(loadBestDistance(fileIn(dir)) == 0);
        REQUIRE(saveBestDistance(fileIn(dir), 2'000'000'000));
        CHECK(loadBestDistance(fileIn(dir)) == kMaxBestDistance);
    }
}

TEST_CASE("loadBestDistance reads one whole number, white space around it allowed", "[app][best]") {
    const TempDir dir;
    const CaptureStderr capture;
    const auto loaded = [&](std::string_view text) {
        write(fileIn(dir), text);
        return loadBestDistance(fileIn(dir));
    };
    CHECK(loaded("1234") == 1234);
    CHECK(loaded("1234\n") == 1234);
    CHECK(loaded("  1234\r\n") == 1234);
    CHECK(loaded("\t7 \n\n") == 7);
    CHECK(loaded("0007") == 7);
    CHECK(loaded("0") == 0);
    // Too large for the HUD, or for an int at all: the most it can show.
    CHECK(loaded("1000000000") == kMaxBestDistance);
    CHECK(loaded("99999999999999999999") == kMaxBestDistance);
    CHECK(capture.str().empty());
}

TEST_CASE("loadBestDistance: anything else is one diagnostic line and 0", "[app][best]") {
    const TempDir dir;
    for (const std::string_view text :
         {"", "\n", "   ", "abc", "12x", "x12", "-5", "+5", "1.5", "12 34", "1234 m", "0x10"}) {
        INFO("'" << text << "'");
        write(fileIn(dir), text);
        const CaptureStderr capture;
        CHECK(loadBestDistance(fileIn(dir)) == 0);
        CHECK(capture.str() == fileIn(dir).string() + ":1: expected a distance in whole metres\n");
    }
}

TEST_CASE("saveBestDistance: a path that cannot be written is a line and false", "[app][best]") {
    const TempDir dir;
    const fs::path nowhere = fileIn(dir, "no_such_dir/best.txt");
    const CaptureStderr capture;
    CHECK_FALSE(saveBestDistance(nowhere, 12));
    CHECK(capture.str() == nowhere.string() + ": cannot write file\n");
    CHECK_FALSE(fs::exists(nowhere));
}
