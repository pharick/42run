// M3.7d: engine::FileWatch, the write-time poll behind the tuning file's hot reload. Write
// times are set explicitly so the test does not sleep for a filesystem's clock to tick.

#include "engine/io/file_watch.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <chrono>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;
using engine::FileWatch;

namespace {

// Moves the file's write time forward by `seconds`, as an editor's save would.
void touch(const fs::path& path, int seconds) {
    std::error_code ec;
    const fs::file_time_type was = fs::last_write_time(path, ec);
    REQUIRE_FALSE(ec);
    fs::last_write_time(path, was + std::chrono::seconds(seconds), ec);
    REQUIRE_FALSE(ec);
}

} // namespace

TEST_CASE("FileWatch answers once per change of an existing file", "[engine][file_watch]") {
    const TempDir tmp;
    const fs::path path = tmp.write("tuning.txt", "player.laneEase 10\n");
    FileWatch watch(path);
    CHECK(watch.path() == path);

    // Nothing changed since the watch was made: the first poll is quiet.
    CHECK_FALSE(watch.changed());
    CHECK_FALSE(watch.changed());

    touch(path, 1);
    CHECK(watch.changed());       // once
    CHECK_FALSE(watch.changed()); // then quiet again

    touch(path, 1);
    CHECK(watch.changed());
    CHECK_FALSE(watch.changed());

    SECTION("a write time moved backwards still counts: it differs from the last answer") {
        touch(path, -5);
        CHECK(watch.changed());
        CHECK_FALSE(watch.changed());
    }
}

TEST_CASE("FileWatch on a missing file is quiet until the file appears", "[engine][file_watch]") {
    const TempDir tmp;
    const fs::path path = tmp.path() / "later.txt";
    FileWatch watch(path);
    CHECK_FALSE(watch.changed());
    CHECK_FALSE(watch.changed());

    (void)tmp.write("later.txt", "spawn.openingMeters 4\n");
    CHECK(watch.changed());
    CHECK_FALSE(watch.changed());

    SECTION("and quiet again when it disappears, until it comes back") {
        std::error_code ec;
        fs::remove(path, ec);
        REQUIRE_FALSE(ec);
        CHECK_FALSE(watch.changed());
        (void)tmp.write("later.txt", "spawn.openingMeters 5\n");
        // The new file's write time may equal the old one on a coarse clock; move it to be sure.
        touch(path, 2);
        CHECK(watch.changed());
    }
}
