// engine/parsing.hpp: the text primitives the OBJ, kit and chunk parsers and the command line
// share. The parsers' own tests cover them indirectly; this pins each contract on its own.
#include "engine/math/vec.hpp"
#include "engine/parsing.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstdint>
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
    SECTION("parseInt and parseFloat are the named forms") {
        int i{};
        float f{};
        CHECK(engine::parseInt("3", i));
        CHECK(i == 3);
        CHECK_FALSE(engine::parseInt("3.0", i));
        CHECK(engine::parseFloat("3.0", f));
        CHECK(f == 3.0F);
        CHECK_FALSE(engine::parseFloat("three", f));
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
