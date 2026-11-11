// M4.7: app/best_distance - the one number kept between launches. Round trips through a file in
// the system temp directory; a missing file is a first launch, anything unreadable is a line on
// std::cerr and 0.

#include "app/best_distance.hpp"
#include "support/capture_stderr.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

namespace fs = std::filesystem;
using app::kMaxBestDistance;
using app::loadBestDistance;
using app::saveBestDistance;

namespace {

// A directory of its own under the system temp directory, removed with everything in it.
class TempDir {
public:
    TempDir() : path_{fs::temp_directory_path() / "42run_test_best_distance"} {
        std::error_code ec;
        fs::remove_all(path_, ec);
        fs::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&&) = delete;
    TempDir& operator=(TempDir&&) = delete;

    [[nodiscard]] fs::path file(std::string_view name = "best.txt") const { return path_ / name; }

private:
    fs::path path_;
};

void write(const fs::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    REQUIRE(out.good());
}

// The file as text: saveBestDistance writes in text mode, so on Windows the newline is CR LF on
// disk and this read gives it back as the one '\n' the checks compare against.
std::string read(const fs::path& path) {
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace

TEST_CASE("loadBestDistance: a missing file is a first launch, silently 0", "[app][best]") {
    const TempDir dir;
    const CaptureStderr capture;
    CHECK(loadBestDistance(dir.file()) == 0);
    CHECK(loadBestDistance(dir.file("no_such_dir/best.txt")) == 0);
    CHECK(capture.str().empty());
}

TEST_CASE("saveBestDistance then loadBestDistance gives the number back", "[app][best]") {
    const TempDir dir;
    const CaptureStderr capture;
    for (const int meters : {0, 1, 42, 1234, 480, 999'999'999}) {
        INFO(meters);
        REQUIRE(saveBestDistance(dir.file(), meters));
        CHECK(loadBestDistance(dir.file()) == meters);
    }
    CHECK(capture.str().empty());

    SECTION("the file is the number and a newline, nothing else") {
        REQUIRE(saveBestDistance(dir.file(), 1234));
        CHECK(read(dir.file()) == "1234\n");
        // On disk that is 5 bytes, or 6 where the platform's text newline is CR LF.
        const std::uintmax_t bytes = fs::file_size(dir.file());
        CHECK((bytes == 5 || bytes == 6));
    }
    SECTION("a shorter number replaces a longer one whole") {
        REQUIRE(saveBestDistance(dir.file(), 123456));
        REQUIRE(saveBestDistance(dir.file(), 7));
        CHECK(read(dir.file()) == "7\n");
        CHECK(loadBestDistance(dir.file()) == 7);
    }
    SECTION("out of range is clamped on the way in") {
        REQUIRE(saveBestDistance(dir.file(), -5));
        CHECK(loadBestDistance(dir.file()) == 0);
        REQUIRE(saveBestDistance(dir.file(), 2'000'000'000));
        CHECK(loadBestDistance(dir.file()) == kMaxBestDistance);
    }
}

TEST_CASE("loadBestDistance reads one whole number, white space around it allowed", "[app][best]") {
    const TempDir dir;
    const CaptureStderr capture;
    const auto loaded = [&](std::string_view text) {
        write(dir.file(), text);
        return loadBestDistance(dir.file());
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
        write(dir.file(), text);
        const CaptureStderr capture;
        CHECK(loadBestDistance(dir.file()) == 0);
        CHECK(capture.str() == dir.file().string() + ":1: expected a distance in whole metres\n");
    }
}

TEST_CASE("saveBestDistance: a path that cannot be written is a line and false", "[app][best]") {
    const TempDir dir;
    const fs::path nowhere = dir.file("no_such_dir/best.txt");
    const CaptureStderr capture;
    CHECK_FALSE(saveBestDistance(nowhere, 12));
    CHECK(capture.str() == nowhere.string() + ": cannot write file\n");
    CHECK_FALSE(fs::exists(nowhere));
}
