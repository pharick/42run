// M3.7d: game::parseTuning / loadTuning, the `<section>.<key> <value>` file that overrides the
// GameTuning defaults, and the shipped assets/tuning.txt, which must spell out exactly those
// defaults so the file and the structs cannot drift.

#include "engine/io/io.hpp"
#include "engine/io/parsing.hpp"
#include "engine/math/vec.hpp"
#include "game/play/pattern.hpp"
#include "game/tuning.hpp"
#include "support/assets.hpp"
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

// Field by field, the scalars only: the structs have no operator==, and the pattern set lives
// in the file alone (a GameTuning{} has none).
bool same(const GameTuning& a, const GameTuning& b) {
    return a.player.laneEase == b.player.laneEase && a.player.jumpHeight == b.player.jumpHeight &&
           a.player.jumpDuration == b.player.jumpDuration &&
           a.player.jumpClearance == b.player.jumpClearance &&
           a.difficulty.baseSpeed == b.difficulty.baseSpeed &&
           a.difficulty.maxSpeed == b.difficulty.maxSpeed &&
           a.difficulty.rampDistance == b.difficulty.rampDistance &&
           a.difficulty.obstacleDensityStart == b.difficulty.obstacleDensityStart &&
           a.difficulty.obstacleDensityEnd == b.difficulty.obstacleDensityEnd &&
           a.generator.flatStart == b.generator.flatStart && a.light.outside == b.light.outside &&
           a.light.floor == b.light.floor && a.sky.dayLength == b.sky.dayLength &&
           a.sky.startTime == b.sky.startTime && a.spawn.openingMeters == b.spawn.openingMeters &&
           a.spawn.difficultyWindow == b.spawn.difficultyWindow &&
           a.post.vignette == b.post.vignette && a.post.saturation == b.post.saturation &&
           a.post.contrast == b.post.contrast && a.post.tint == b.post.tint &&
           a.post.outline == b.post.outline && a.post.outlineStart == b.post.outlineStart &&
           a.post.outlineEnd == b.post.outlineEnd;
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
                                       "light.outside 0.5\n"
                                       "light.floor 0.25\n"
                                       "sky.dayLength 90\n"
                                       "sky.startTime 0.5\n"
                                       "spawn.openingMeters 10\n"
                                       "spawn.difficultyWindow 0.25\n"
                                       "post.vignette 0.25\n"
                                       "post.saturation 1.5\n"
                                       "post.contrast 0.75\n"
                                       "post.outline 1\n"
                                       "post.outlineStart 8\n"
                                       "post.outlineEnd 32\n";

// The row glyphs of a parsed pattern, one token per row, as the file wrote them.
std::string rowsOf(const game::Pattern& p) {
    std::string out;
    for (std::size_t r = 0; r < p.rowCount; ++r) {
        if (r > 0) {
            out += ' ';
        }
        for (const game::CellKind kind : p.rows[r]) {
            out += game::cellGlyph(kind);
        }
    }
    return out;
}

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
        CHECK(t.light.outside == 0.5F);
        CHECK(t.light.floor == 0.25F);
        CHECK(t.sky.dayLength == 90.0F);
        CHECK(t.sky.startTime == 0.5F);
        CHECK(t.spawn.openingMeters == 10.0F);
        CHECK(t.spawn.difficultyWindow == 0.25F);
        CHECK(t.post.vignette == 0.25F);
        CHECK(t.post.saturation == 1.5F);
        CHECK(t.post.contrast == 0.75F);
        CHECK(t.post.outline == 1.0F);
        CHECK(t.post.outlineStart == 8.0F);
        CHECK(t.post.outlineEnd == 32.0F);
        CHECK(t.post.tint == math::Vec3(1.0F, 1.0F, 1.0F)); // no key: a run has no tint
        CHECK(t.spawn.patterns.count == 0);                 // no pattern line, no pattern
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
                                    "light.outside 0\n" // night
                                    "light.floor 0\n"   // closed rooms lit by lamps alone
                                    "sky.dayLength 0\n" // the clock stopped
                                    "sky.startTime 0\n" // at midnight
                                    "spawn.openingMeters 0\n"
                                    "post.vignette 0\n"     // no vignette
                                    "post.saturation 0\n"   // gray
                                    "post.contrast 0\n"     // flat
                                    "post.outline 0\n"      // no line
                                    "post.outlineStart 0\n" // fading from the eye on
                                    "pattern off 0 0 0 .J.\n");
        REQUIRE(r.tuning.has_value());
        CHECK(r.tuning.value_or(GameTuning{}).post.vignette == 0.0F);
        CHECK(r.tuning.value_or(GameTuning{}).post.saturation == 0.0F);
        CHECK(r.tuning.value_or(GameTuning{}).post.contrast == 0.0F);
        CHECK(r.tuning.value_or(GameTuning{}).post.outline == 0.0F);
        CHECK(r.tuning.value_or(GameTuning{}).post.outlineStart == 0.0F);
        CHECK(r.tuning.value_or(GameTuning{}).spawn.openingMeters == 0.0F);
        CHECK(r.tuning.value_or(GameTuning{}).spawn.patterns.items[0].weight == 0);
        CHECK(r.tuning.value_or(GameTuning{}).light.outside == 0.0F);
        CHECK(r.tuning.value_or(GameTuning{}).light.floor == 0.0F);
        CHECK(r.tuning.value_or(GameTuning{}).sky.dayLength == 0.0F);
        CHECK(r.tuning.value_or(GameTuning{}).sky.startTime == 0.0F);
    }
}

// ------------------------------------------------------------------ pattern lines
TEST_CASE("parseTuning: a pattern line is name, weight, difficulty, gap, then rows near to far",
          "[game][tuning]") {
    SECTION("the shipped six, each read back as written") {
        const ParseResult r = parse("pattern single_jump      40 0.0 0.6  .J.\n"
                                    "pattern single_dodge     25 0.1 0.6  .D.\n"
                                    "pattern dodge_pair       25 0.3 0.6  D.D\n"
                                    "pattern hurdle_wall      15 0.5 0.8  DJD\n"
                                    "pattern gate_then_hurdle 12 0.8 0.8  D.D ... ... ... .J.\n"
                                    "pattern corridor         10 0.6 0   D.D D.D D.D\n");
        REQUIRE(r.tuning.has_value());
        const game::PatternSet& set = r.tuning.value_or(GameTuning{}).spawn.patterns;
        REQUIRE(set.count == 6);
        CHECK(rowsOf(set.items[0]) == ".J.");
        CHECK(set.items[0].weight == 40);
        CHECK(set.items[0].difficulty == 0.0F);
        CHECK(set.items[0].gapSeconds == 0.6F);
        CHECK(rowsOf(set.items[2]) == "D.D");
        CHECK(set.items[2].difficulty == 0.3F);
        CHECK(rowsOf(set.items[3]) == "DJD");
        CHECK(set.items[3].gapSeconds == 0.8F);
        CHECK(rowsOf(set.items[4]) == "D.D ... ... ... .J.");
        CHECK(set.items[4].rowCount == 5);
        CHECK(set.items[4].weight == 12);
        CHECK(set.items[4].difficulty == 0.8F);
        CHECK(rowsOf(set.items[5]) == "D.D D.D D.D");
        CHECK(set.items[5].gapSeconds == 0.0F); // gap 0: back to back is the author's call
        // The scalars stay at their defaults: a pattern line touches nothing else.
        CHECK(same(r.tuning.value_or(GameTuning{}), GameTuning{}));
    }
    SECTION("the lines in the file are the whole set, in file order, up to kMaxPatterns") {
        std::string text;
        for (std::size_t i = 0; i < game::kMaxPatterns; ++i) {
            text += "pattern p" + std::to_string(i) + " 1 0 0.5 .J.\n";
        }
        const ParseResult r = parse(text);
        REQUIRE(r.tuning.has_value());
        CHECK(r.tuning.value_or(GameTuning{}).spawn.patterns.count == game::kMaxPatterns);
        const ParseResult tooMany = parse(text + "pattern p16 1 0 0.5 .J.\n");
        CHECK_FALSE(tooMany.tuning.has_value());
        CHECK(mentions(tooMany.err, "t.txt:17: too many patterns (max 16)"));
    }
    SECTION("weight 0, difficulty 1 and gap 0 are allowed; the row limit is kMaxPatternRows") {
        const ParseResult r =
            parse("pattern a 0 1 0 .J.\npattern b 1 0 0.3 .J. .J. .J. .J. .J. .J. .J. .J.\n");
        REQUIRE(r.tuning.has_value());
        CHECK(r.tuning.value_or(GameTuning{}).spawn.patterns.items[1].rowCount == 8);
    }
    SECTION("rejections, each naming the line") {
        const auto rejects = [](std::string_view text, std::string_view reason) {
            const ParseResult r = parse(text);
            INFO(text);
            CHECK_FALSE(r.tuning.has_value());
            CHECK(mentions(r.err, "t.txt:1: " + std::string(reason)));
        };
        rejects("pattern\n", "expected pattern name");
        rejects("pattern a\n", "bad weight for pattern 'a'");
        rejects("pattern a -1 0 0 .J.\n", "bad weight for pattern 'a'");
        rejects("pattern a 1.5 0 0 .J.\n", "bad weight for pattern 'a'");
        rejects("pattern a 1\n", "bad difficulty for pattern 'a'");
        rejects("pattern a 1 1.5 0 .J.\n", "bad difficulty for pattern 'a'");
        rejects("pattern a 1 -0.1 0 .J.\n", "bad difficulty for pattern 'a'");
        rejects("pattern a 1 0\n", "bad gap for pattern 'a'");
        rejects("pattern a 1 0 -0.5 .J.\n", "bad gap for pattern 'a'");
        rejects("pattern a 1 0 soon .J.\n", "bad gap for pattern 'a'");
        rejects("pattern a 1 0 0.5\n", "pattern 'a' has no rows");
        rejects("pattern a 1 0 0.5 DXD\n", "bad row 'DXD' for pattern 'a': three of . j J D");
        rejects("pattern a 1 0 0.5 .J.D\n", "bad row '.J.D' for pattern 'a'");
        rejects("pattern a 1 0 0.5 .J\n", "bad row '.J' for pattern 'a'");
        rejects("pattern a 1 0 0.5 .J. .J. .J. .J. .J. .J. .J. .J. .J.\n",
                "too many rows for pattern 'a' (max 8)");
        rejects("pattern a 1 0 0.5 ... ...\n", "pattern 'a' places nothing");
        rejects("pattern a 1 0 0.5 DDD\n", "pattern 'a' has no lane passable through every row");
        rejects("pattern a 1 0 0.5 D.. .D. ..D\n",
                "pattern 'a' has no lane passable through every row");
    }
    SECTION("a duplicate name is an error on the second line") {
        const ParseResult r = parse("pattern a 1 0 0 .J.\n\npattern a 2 0 0 .D.\n");
        CHECK_FALSE(r.tuning.has_value());
        CHECK(mentions(r.err, "t.txt:3: duplicate pattern 'a'"));
    }
    SECTION("the old keyed grammar for patterns is gone") {
        CHECK(mentions(parse("patterns.single_jump.weight 1\n").err,
                       "t.txt:1: unknown section 'patterns'"));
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
        rejects(good + "spawn.minGapSeconds 1\n", "2"); // the global gap is gone (M3.7f)
        rejects(good + "spawn.minGapCells 6\n", "2");
        rejects(good + "generator.lightLevels 1 0.55 0.25\n", "2"); // room levels are gone (M4.10)
        rejects(good + "generator.lampLevels 1 0.55 0.25\n", "2");
        rejects(good + "light.exposure 1\n", "2");
        rejects(good + "sky.color 1\n", "2");
    }
    SECTION("a missing, non-numeric or doubled value") {
        rejects(good + "difficulty.maxSpeed\n", "2");
        rejects(good + "difficulty.maxSpeed fast\n", "2");
        rejects(good + "difficulty.maxSpeed 16 17\n", "2");
        rejects(good + "difficulty.maxSpeed 16x\n", "2");
    }
    SECTION("a value that is not finite: nan used to pass every range check") {
        // `value < low || value > high` is false for a nan on both sides.
        rejects(good + "difficulty.maxSpeed nan\n", "2");
        rejects(good + "difficulty.maxSpeed inf\n", "2");
        rejects(good + "difficulty.maxSpeed -inf\n", "2");
        rejects("player.laneEase nan\n", "1");
        rejects("player.laneEase infinity\n", "1");
    }
    SECTION("out of range: what would divide by zero or means nothing") {
        rejects(good + "player.jumpDuration 0\n", "2");     // gravity() divides by it
        rejects(good + "difficulty.rampDistance 0\n", "2"); // progressAt divides by it
        rejects(good + "player.laneEase 0\n", "2");
        rejects(good + "difficulty.baseSpeed -1\n", "2");
        rejects(good + "difficulty.obstacleDensityEnd 1.5\n", "2");
        rejects(good + "generator.flatStart -1\n", "2");
    }
    SECTION("the day: a length of 0 or more seconds, a start time of day in 0 to 1") {
        rejects(good + "sky.dayLength -1\n", "2");
        rejects(good + "sky.dayLength\n", "2");
        rejects(good + "sky.dayLength long\n", "2");
        rejects(good + "sky.dayLength 240 480\n", "2");
        rejects(good + "sky.startTime -0.1\n", "2");
        rejects(good + "sky.startTime 1.5\n", "2");
        rejects(good + "sky.startTime noon\n", "2");
        const ParseResult r = parse("sky.dayLength 86400\nsky.startTime 1\n");
        REQUIRE(r.tuning.has_value());
        CHECK(r.tuning.value_or(GameTuning{}).sky.dayLength == 86400.0F);
        CHECK(r.tuning.value_or(GameTuning{}).sky.startTime == 1.0F);
    }
    SECTION("the look (M4.6d): shares in 0 to 1, grades in 0 to 2, distances of 0 or more") {
        rejects(good + "post.vignette -0.1\n", "2");
        rejects(good + "post.vignette 1.5\n", "2");
        rejects(good + "post.vignette soft\n", "2");
        rejects(good + "post.vignette\n", "2");
        rejects(good + "post.vignette 0.5 0.6\n", "2");
        rejects(good + "post.outline -0.1\n", "2");
        rejects(good + "post.outline 1.1\n", "2");
        rejects(good + "post.saturation -1\n", "2");
        rejects(good + "post.saturation 13.5\n", "2"); // a slip of 1.35
        rejects(good + "post.contrast -1\n", "2");
        rejects(good + "post.contrast 11.5\n", "2");
        rejects(good + "post.outlineStart -1\n", "2");
        rejects(good + "post.outlineEnd -1\n", "2");
        // A run has no tint, so there is no key for one; nor for anything else.
        rejects(good + "post.tint 1 1 1\n", "2");
        rejects(good + "post.blur 1\n", "2");
        const ParseResult r = parse("post.vignette 1\npost.saturation 2\npost.contrast 2\n");
        REQUIRE(r.tuning.has_value());
        CHECK(r.tuning.value_or(GameTuning{}).post.vignette == 1.0F);
        CHECK(r.tuning.value_or(GameTuning{}).post.saturation == 2.0F);
        CHECK(r.tuning.value_or(GameTuning{}).post.contrast == 2.0F);
    }
    SECTION("the outline's range: the end above the start, judged on the whole file") {
        const auto refuses = [](std::string_view text, std::string_view lastLine) {
            const ParseResult r = parse(text);
            INFO(r.err);
            CHECK_FALSE(r.tuning.has_value());
            CHECK(mentions(r.err, std::string("t.txt:") + std::string(lastLine) +
                                      ": post.outlineEnd must be above post.outlineStart"));
        };
        // Against the default of the other one: the start is 20 and the end 45.
        refuses("post.outlineStart 50\n", "1");
        refuses("post.outlineEnd 10\n", "1");
        refuses("post.outlineStart 45\n", "1"); // equal is an empty range too
        refuses("post.outlineStart 30\npost.outlineEnd 30\n", "2");
        refuses("post.outlineStart 30\npost.outlineEnd 12\n", "2");
        // Reported at the file's last line, wherever the two keys are.
        refuses("post.outlineStart 50\nplayer.laneEase 9\n# the end\n", "3");
        // The order of the two lines does not matter: only what the file ends up with.
        for (const std::string_view text : {"post.outlineStart 50\npost.outlineEnd 60\n",
                                            "post.outlineEnd 60\npost.outlineStart 50\n",
                                            "post.outlineEnd 10\npost.outlineStart 5\n",
                                            "post.outlineStart 5\npost.outlineEnd 10\n"}) {
            const ParseResult r = parse(text);
            INFO(text);
            CHECK(r.tuning.has_value());
            CHECK(r.err.empty());
        }
        // A line with another fault is reported first, at its own line.
        CHECK(mentions(parse("post.outlineStart 50\nplayer.laneEase 0\n").err, "t.txt:2: bad"));
    }
    SECTION("the light levels are shares: 0 to 1, one number each") {
        rejects(good + "light.outside -0.1\n", "2");
        rejects(good + "light.outside 1.5\n", "2");
        rejects(good + "light.floor -0.1\n", "2");
        rejects(good + "light.floor 1.5\n", "2");
        rejects(good + "light.floor\n", "2");
        rejects(good + "light.floor dark\n", "2");
        rejects(good + "light.outside 1 1\n", "2");
        const ParseResult r = parse("light.outside 1\nlight.floor 1\n");
        REQUIRE(r.tuning.has_value());
        CHECK(r.tuning.value_or(GameTuning{}).light.outside == 1.0F);
        CHECK(r.tuning.value_or(GameTuning{}).light.floor == 1.0F);
    }
    SECTION("difficultyWindow is a reach: above 0, at most 1") {
        rejects(good + "spawn.difficultyWindow 0\n", "2");
        rejects(good + "spawn.difficultyWindow -0.5\n", "2");
        rejects(good + "spawn.difficultyWindow 1.5\n", "2");
        const ParseResult r = parse("spawn.difficultyWindow 1\n");
        REQUIRE(r.tuning.has_value());
        CHECK(r.tuning.value_or(GameTuning{}).spawn.difficultyWindow == 1.0F);
    }
    SECTION("the line number counts blank and comment lines") {
        rejects("\n\n# three\nplayer.laneEase x\n", "4");
    }
}

// ------------------------------------------------------------------ files
TEST_CASE("loadTuning reads a file and names it in the diagnostic", "[game][tuning]") {
    const TempDir tmp;

    SECTION("a good file") {
        const fs::path path = tmp.write("good.txt", "spawn.openingMeters 9\n");
        CaptureStderr capture;
        const std::optional<GameTuning> t = game::loadTuning(path);
        REQUIRE(t.has_value());
        CHECK(t.value_or(GameTuning{}).spawn.openingMeters == 9.0F);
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

TEST_CASE("assets/tuning.txt spells out exactly the defaults and carries the patterns",
          "[game][tuning][assets]") {
    // The shipped file is the knob panel: every key present, every scalar the struct default, so
    // a change in either place shows up here; and it is the only home of the pattern set.
    const fs::path path = assets::tuningPath();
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
    // The pattern set: at least one entry, every entry valid and something at home at the start.
    const game::PatternSet& set = t.value_or(GameTuning{}).spawn.patterns;
    REQUIRE(set.count > 0);
    bool fromTheStart = false;
    for (std::size_t i = 0; i < set.count; ++i) {
        INFO("pattern " << i << ": " << rowsOf(set.items[i]));
        CHECK(set.items[i].rowCount > 0);
        CHECK(set.items[i].weight >= 0);
        CHECK(game::hasPassableLane(set.items[i]));
        CHECK_FALSE(game::placesNothing(set.items[i]));
        CHECK(set.items[i].gapSeconds >= 0.0F);
        fromTheStart = fromTheStart ||
                       (set.items[i].weight > 0 &&
                        set.items[i].difficulty < t.value_or(GameTuning{}).spawn.difficultyWindow);
    }
    CHECK(fromTheStart);
    CHECK(mentions(body, "\npattern "));
}
