// engine/io/parsing.hpp: the text primitives the OBJ, kit and chunk parsers and the command line
// share. The parsers' own tests cover them indirectly; this pins each contract on its own.
#include "engine/io/parsing.hpp"
#include "engine/math/vec.hpp"
#include "support/capture_stderr.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

TEST_CASE("nextLine splits on \\n, strips \\r, keeps blank lines", "[engine][parsing]") {
    std::string_view data = "a\r\n\nb\nc";
    CHECK(engine::nextLine(data) == "a");
    CHECK(engine::nextLine(data).empty());
    CHECK(engine::nextLine(data) == "b");
    CHECK(engine::nextLine(data) == "c"); // last line without a terminator
    CHECK(data.empty());
    CHECK(engine::nextLine(data).empty()); // and stays empty
}

TEST_CASE("nextToken skips blanks and tabs, empty at the end", "[engine][parsing]") {
    std::string_view rest = "  v \t1.0\t-2  ";
    CHECK(engine::nextToken(rest) == "v");
    CHECK(engine::nextToken(rest) == "1.0");
    CHECK(engine::nextToken(rest) == "-2");
    CHECK(engine::nextToken(rest).empty());
    CHECK(rest.empty());
    std::string_view blank = " \t";
    CHECK(engine::nextToken(blank).empty());
}

TEST_CASE("parseNumber accepts the whole token or nothing", "[engine][parsing]") {
    SECTION("int") {
        int v{};
        CHECK(engine::parseNumber("42", v));
        CHECK(v == 42);
        CHECK(engine::parseNumber("-7", v));
        CHECK(v == -7);
        CHECK_FALSE(engine::parseNumber("12abc", v));
        CHECK_FALSE(engine::parseNumber("", v));
        CHECK_FALSE(engine::parseNumber(" 1", v));
        CHECK_FALSE(engine::parseNumber("+5", v)); // from_chars takes no plus sign
        CHECK_FALSE(engine::parseNumber("1.5", v));
        CHECK_FALSE(engine::parseNumber("99999999999", v)); // out of range
    }
    SECTION("unsigned rejects a minus sign and overflow") {
        std::uint32_t v{};
        CHECK(engine::parseNumber("4294967295", v));
        CHECK(v == UINT32_MAX);
        CHECK_FALSE(engine::parseNumber("-1", v));
        CHECK_FALSE(engine::parseNumber("4294967296", v));
    }
    SECTION("float") {
        float v{};
        CHECK(engine::parseNumber("1.5", v));
        CHECK(v == 1.5F);
        CHECK(engine::parseNumber("-2", v));
        CHECK(v == -2.0F);
        CHECK(engine::parseNumber("1e3", v));
        CHECK(v == 1000.0F);
        CHECK_FALSE(engine::parseNumber("1.5x", v));
        CHECK_FALSE(engine::parseNumber("", v));
    }
    SECTION("a float must be finite: from_chars would take inf and nan") {
        // A nan slips through every range check after it, since each comparison with it is
        // false: `value < low || value > high` lets it pass. So the parser refuses it here.
        for (const std::string_view token :
             {"inf", "-inf", "INF", "infinity", "-infinity", "nan", "NaN", "-nan", "nan(1)"}) {
            INFO(token);
            float f{1.0F};
            double d{1.0};
            CHECK_FALSE(engine::parseNumber(token, f));
            CHECK_FALSE(engine::parseNumber(token, d));
        }
        // Too large for the type is refused too: from_chars reports the range error itself.
        float f{};
        CHECK_FALSE(engine::parseNumber("1e39", f));
        CHECK_FALSE(engine::parseNumber("-1e39", f));
        double d{};
        CHECK(engine::parseNumber("1e39", d)); // fits a double
        CHECK(d == 1e39);
        // The largest finite float still parses.
        CHECK(engine::parseNumber("3.4028235e38", f));
        CHECK(f == 3.4028235e38F);
    }
    SECTION("an integer has no such words") {
        int v{};
        CHECK_FALSE(engine::parseNumber("inf", v));
        CHECK_FALSE(engine::parseNumber("nan", v));
    }
}

TEST_CASE("atLineEnd is true when only blanks are left", "[engine][parsing]") {
    CHECK(engine::atLineEnd(""));
    CHECK(engine::atLineEnd(" "));
    CHECK(engine::atLineEnd(" \t \t"));
    CHECK_FALSE(engine::atLineEnd("x"));
    CHECK_FALSE(engine::atLineEnd("  x"));
    CHECK_FALSE(engine::atLineEnd("\t# a comment is not blank")); // comments are the caller's rule

    SECTION("it looks and does not consume: the view is the caller's") {
        std::string_view rest = "  1 2";
        CHECK_FALSE(engine::atLineEnd(rest));
        CHECK(rest == "  1 2");
        CHECK(engine::nextToken(rest) == "1");
        CHECK_FALSE(engine::atLineEnd(rest));
        CHECK(engine::nextToken(rest) == "2");
        CHECK(engine::atLineEnd(rest));
    }
    SECTION("it agrees with nextToken on every rest") {
        for (const std::string_view text : {"", " ", "\t", "a", " a ", "\ta\tb", "  \t  "}) {
            INFO("'" << text << "'");
            std::string_view copy = text;
            CHECK(engine::atLineEnd(text) == engine::nextToken(copy).empty());
        }
    }
}

TEST_CASE("parseVec3 / parseVec2 consume their tokens and leave the rest", "[engine][parsing]") {
    SECTION("three floats, trailing text untouched") {
        std::string_view rest = "1 2.5 -3 tail";
        math::Vec3 v{};
        REQUIRE(engine::parseVec3(rest, v));
        CHECK(v == math::Vec3(1.0F, 2.5F, -3.0F));
        CHECK(engine::nextToken(rest) == "tail");
    }
    SECTION("too few or bad tokens fail") {
        std::string_view two = "1 2";
        math::Vec3 v{};
        CHECK_FALSE(engine::parseVec3(two, v));
        std::string_view bad = "1 x 3";
        CHECK_FALSE(engine::parseVec3(bad, v));
    }
    SECTION("two floats") {
        std::string_view rest = "0.25\t0.75";
        math::Vec2 uv{};
        REQUIRE(engine::parseVec2(rest, uv));
        CHECK(uv == math::Vec2(0.25F, 0.75F));
        CHECK(rest.empty());
        std::string_view one = "0.5";
        CHECK_FALSE(engine::parseVec2(one, uv));
    }
}

TEST_CASE("parseError spells the compiler-style diagnostic", "[engine][parsing]") {
    CHECK(engine::parseError("assets/kit.txt", "empty file") == "assets/kit.txt: empty file");
    CHECK(engine::parseError("cube_wall.chunk", 12, "unknown token 'foo'") ==
          "cube_wall.chunk:12: unknown token 'foo'");
    CHECK(engine::parseError("main", "missing argument for --frames") ==
          "main: missing argument for --frames");
}

TEST_CASE("fail prints the diagnostic and is nullopt for any optional", "[engine][parsing]") {
    SECTION("with a line number") {
        const CaptureStderr err;
        const std::optional<int> number = engine::fail("kit.txt", 12, "unknown token 'foo'");
        CHECK_FALSE(number.has_value());
        CHECK(err.str() == "kit.txt:12: unknown token 'foo'\n");
    }
    SECTION("for the file as a whole") {
        const CaptureStderr err;
        const std::optional<std::string> text = engine::fail("kit.txt", "no assets");
        CHECK_FALSE(text.has_value());
        CHECK(err.str() == "kit.txt: no assets\n");
    }
}
