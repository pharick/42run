// M3.7d: game::parseTuning / loadTuning, the `<section>.<key> <value>` file that overrides the
// GameTuning defaults, and the shipped assets/tuning.txt, which must spell out exactly those
// defaults so the file and the structs cannot drift.

#include "engine/io.hpp"
#include "engine/parsing.hpp"
#include "game/tuning.hpp"
#include "platform/fs/fs.hpp"
#include "support/capture_stderr.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace fs = std::filesystem;
using game::GameTuning;

namespace {

// Field by field: the structs have no operator==.
bool same(const GameTuning& a, const GameTuning& b) {
    return a.player.laneEase == b.player.laneEase && a.player.jumpHeight == b.player.jumpHeight &&
           a.player.jumpDuration == b.player.jumpDuration &&
           a.player.jumpClearance == b.player.jumpClearance &&
           a.difficulty.baseSpeed == b.difficulty.baseSpeed &&
           a.difficulty.maxSpeed == b.difficulty.maxSpeed &&
           a.difficulty.rampDistance == b.difficulty.rampDistance &&
           a.difficulty.obstacleDensityStart == b.difficulty.obstacleDensityStart &&
           a.difficulty.obstacleDensityEnd == b.difficulty.obstacleDensityEnd &&
           a.generator.flatStart == b.generator.flatStart &&
           a.generator.lightLevels == b.generator.lightLevels &&
           a.spawn.openingMeters == b.spawn.openingMeters &&
           a.spawn.minGapSeconds == b.spawn.minGapSeconds &&
           a.spawn.minGapCells == b.spawn.minGapCells;
}

// Parses `text` as "t.txt"; on failure returns the stderr line.
struct ParseResult {
    std::optional<GameTuning> tuning;
    std::string err;
};

ParseResult parse(std::string_view text) {
    CaptureStderr capture;
    std::optional<GameTuning> tuning = game::parseTuning(text, "t.txt");
    return {.tuning = tuning, .err = capture.str()};
}

bool mentions(const std::string& err, std::string_view needle) {
    return err.find(needle) != std::string::npos;
}

constexpr std::string_view kEveryKey = "player.laneEase 12\n"
                                       "player.jumpHeight 1.5\n"
                                       "player.jumpDuration 0.7\n"
                                       "player.jumpClearance 0\n"
                                       "difficulty.baseSpeed 9\n"
                                       "difficulty.maxSpeed 20\n"
                                       "difficulty.rampDistance 400\n"
                                       "difficulty.obstacleDensityStart 0.25\n"
                                       "difficulty.obstacleDensityEnd 1\n"
                                       "generator.flatStart 1\n"
                                       "generator.lightLevels 1 0.5 0.2\n"
                                       "spawn.openingMeters 10\n"
                                       "spawn.minGapSeconds 0.5\n"
                                       "spawn.minGapCells 3\n";

} // namespace

// ------------------------------------------------------------------ grammar
TEST_CASE("parseTuning: an empty file is the defaults, every key overrides its field",
          "[game][tuning]") {
    SECTION("nothing to read") {
        const ParseResult r = parse("");
        REQUIRE(r.tuning.has_value());
        CHECK(same(r.tuning.value_or(GameTuning{}), GameTuning{}));
        CHECK(r.err.empty());
    }
    SECTION("blank lines, comments, CRLF and trailing blanks are skipped") {
        const ParseResult r = parse("\n# a comment\r\n   \n  difficulty.baseSpeed 9  \r\n#x\n");
        REQUIRE(r.tuning.has_value());
        const GameTuning t = r.tuning.value_or(GameTuning{});
        CHECK(t.difficulty.baseSpeed == 9.0F);
        CHECK(t.difficulty.maxSpeed == GameTuning{}.difficulty.maxSpeed); // untouched
        CHECK(r.err.empty());
    }
    SECTION("every key, each landing in its own field") {
        const ParseResult r = parse(kEveryKey);
        REQUIRE(r.tuning.has_value());
        const GameTuning t = r.tuning.value_or(GameTuning{});
        CHECK(t.player.laneEase == 12.0F);
        CHECK(t.player.jumpHeight == 1.5F);
        CHECK(t.player.jumpDuration == 0.7F);
        CHECK(t.player.jumpClearance == 0.0F);
        CHECK(t.difficulty.baseSpeed == 9.0F);
        CHECK(t.difficulty.maxSpeed == 20.0F);
        CHECK(t.difficulty.rampDistance == 400.0F);
        CHECK(t.difficulty.obstacleDensityStart == 0.25F);
        CHECK(t.difficulty.obstacleDensityEnd == 1.0F);
        CHECK(t.generator.flatStart == 1);
        CHECK(t.generator.lightLevels == std::array<float, 3>{1.0F, 0.5F, 0.2F});
        CHECK(t.spawn.openingMeters == 10.0F);
        CHECK(t.spawn.minGapSeconds == 0.5F);
        CHECK(t.spawn.minGapCells == 3);
        CHECK_FALSE(same(t, GameTuning{}));
    }
    SECTION("the last line wins when a key repeats") {
        const ParseResult r = parse("player.laneEase 5\nplayer.laneEase 7\n");
        REQUIRE(r.tuning.has_value());
        CHECK(r.tuning.value_or(GameTuning{}).player.laneEase == 7.0F);
    }
    SECTION("zero where it is allowed") {
        const ParseResult r = parse("difficulty.obstacleDensityStart 0\n"
                                    "difficulty.obstacleDensityEnd 0\n"
                                    "player.jumpClearance 0\n"
                                    "generator.flatStart 0\n"
                                    "generator.lightLevels 0 0 0\n"
                                    "spawn.openingMeters 0\n"
                                    "spawn.minGapSeconds 0\n");
        REQUIRE(r.tuning.has_value());
        CHECK(r.tuning.value_or(GameTuning{}).spawn.openingMeters == 0.0F);
    }
}

TEST_CASE("parseTuning rejects a bad line with name:line and leaves nothing behind",
          "[game][tuning]") {
    const auto rejects = [](std::string_view text, std::string_view expectLine) {
        const ParseResult r = parse(text);
        INFO(r.err);
        CHECK_FALSE(r.tuning.has_value());
        CHECK(mentions(r.err, std::string("t.txt:") + std::string(expectLine) + ":"));
    };
    const std::string good = "player.laneEase 10\n";

    SECTION("a key without a section, an unknown section, an unknown key") {
        rejects("laneEase 10\n", "1");
        rejects(good + "camera.height 3\n", "2");
        rejects(good + "player.speed 3\n", "2");
        rejects(good + "spawn.minGapMeters 3\n", "2");
    }
    SECTION("a missing, non-numeric or doubled value") {
        rejects(good + "difficulty.maxSpeed\n", "2");
        rejects(good + "difficulty.maxSpeed fast\n", "2");
        rejects(good + "difficulty.maxSpeed 16 17\n", "2");
        rejects(good + "difficulty.maxSpeed 16x\n", "2");
    }
    SECTION("out of range: what would divide by zero or means nothing") {
        rejects(good + "player.jumpDuration 0\n", "2");     // gravity() divides by it
        rejects(good + "difficulty.rampDistance 0\n", "2"); // progressAt divides by it
        rejects(good + "player.laneEase 0\n", "2");
        rejects(good + "difficulty.baseSpeed -1\n", "2");
        rejects(good + "difficulty.obstacleDensityEnd 1.5\n", "2");
        rejects(good + "generator.flatStart -1\n", "2");
        rejects(good + "generator.lightLevels 1 -0.5 0.25\n", "2");
    }
    SECTION("minGapCells is a count: no sign, no zero, no fraction") {
        rejects(good + "spawn.minGapCells -1\n", "2");
        rejects(good + "spawn.minGapCells 0\n", "2");
        rejects(good + "spawn.minGapCells 2.5\n", "2");
    }
    SECTION("lightLevels takes exactly three numbers") {
        rejects(good + "generator.lightLevels 1 0.5\n", "2");
        rejects(good + "generator.lightLevels 1 0.5 0.25 0.1\n", "2");
        rejects(good + "generator.lightLevels one two three\n", "2");
    }
    SECTION("the line number counts blank and comment lines") {
        rejects("\n\n# three\nplayer.laneEase x\n", "4");
    }
}

// ------------------------------------------------------------------ files
TEST_CASE("loadTuning reads a file and names it in the diagnostic", "[game][tuning]") {
    const TempDir tmp;

    SECTION("a good file") {
        const fs::path path = tmp.write("good.txt", "spawn.minGapCells 9\n");
        CaptureStderr capture;
        const std::optional<GameTuning> t = game::loadTuning(path);
        REQUIRE(t.has_value());
        CHECK(t.value_or(GameTuning{}).spawn.minGapCells == 9);
        CHECK(capture.str().empty());
    }
    SECTION("a bad line names the file and the line") {
        const fs::path path = tmp.write("bad.txt", "ok.ok 1\n");
        CaptureStderr capture;
        CHECK_FALSE(game::loadTuning(path).has_value());
        CHECK(mentions(capture.str(), "bad.txt:1:"));
    }
    SECTION("a missing file names the path") {
        CaptureStderr capture;
        CHECK_FALSE(game::loadTuning(tmp.path() / "nope.txt").has_value());
        CHECK(mentions(capture.str(), "nope.txt"));
    }
}

TEST_CASE("assets/tuning.txt spells out exactly the defaults", "[game][tuning][assets]") {
    // The shipped file is the knob panel: every key present, every value the struct default, so
    // a change in either place shows up here.
    const fs::path path = fs::path(platform::fs::assetRoot()) / "tuning.txt";
    CaptureStderr capture;
    const std::optional<GameTuning> t = game::loadTuning(path);
    REQUIRE(t.has_value());
    CHECK(capture.str().empty());
    CHECK(same(t.value_or(GameTuning{}), GameTuning{}));

    // Every key the parser knows appears in the file, so the panel is complete.
    const std::optional<std::string> text = [&] {
        std::error_code ec;
        return engine::readTextFile(path, ec);
    }();
    REQUIRE(text.has_value());
    const std::string body = text.value_or("");
    std::string_view keys = kEveryKey;
    while (!keys.empty()) {
        std::string_view line = engine::nextLine(keys);
        const std::string_view key = engine::nextToken(line);
        INFO(key);
        CHECK(mentions(body, std::string(key) + " "));
    }
}
