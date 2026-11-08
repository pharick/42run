// app/options: the command line, parsed without printing. Every flag, every failure, and the
// exact error text main prints before the usage.
#include "app/options.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <span>
#include <string>
#include <vector>

using app::Options;
using app::OptionsParseResult;

namespace {

OptionsParseResult parse(std::initializer_list<const char*> args) {
    const std::vector<const char*> argv(args);
    return app::parseArgs(std::span<const char* const>(argv.data(), argv.size()));
}

// clang-tidy does not see through REQUIRE(has_value()); read through value_or instead.
Options opts(const OptionsParseResult& r) {
    return r.options.value_or(Options{});
}

} // namespace

TEST_CASE("parseArgs: no arguments gives the defaults", "[app][options]") {
    const OptionsParseResult r = parse({});
    REQUIRE(r.options.has_value());
    CHECK(r.error.empty());
    CHECK(opts(r).maxFrames == -1);
    CHECK_FALSE(opts(r).seed.has_value());
    CHECK_FALSE(opts(r).help);
    CHECK_FALSE(opts(r).ghostMode);
    CHECK_FALSE(opts(r).tuningFile.has_value());
}

TEST_CASE("parseArgs: --frames N", "[app][options]") {
    SECTION("a count") {
        const OptionsParseResult r = parse({"--frames", "120"});
        REQUIRE(r.options.has_value());
        CHECK(opts(r).maxFrames == 120);
    }
    SECTION("zero and negative are accepted (negative means no limit)") {
        CHECK(parse({"--frames", "0"}).options.value_or(Options{}).maxFrames == 0);
        CHECK(parse({"--frames", "-1"}).options.value_or(Options{}).maxFrames == -1);
    }
    SECTION("missing value") {
        const OptionsParseResult r = parse({"--frames"});
        CHECK_FALSE(r.options.has_value());
        CHECK(r.error == "main: missing argument for --frames");
    }
    SECTION("not a number, or not only a number") {
        CHECK(parse({"--frames", "abc"}).error == "main: invalid --frames argument 'abc'");
        CHECK(parse({"--frames", "12abc"}).error == "main: invalid --frames argument '12abc'");
        CHECK(parse({"--frames", ""}).error == "main: invalid --frames argument ''");
        CHECK(parse({"--frames", "1.5"}).error == "main: invalid --frames argument '1.5'");
    }
}

TEST_CASE("parseArgs: --seed N", "[app][options]") {
    SECTION("a seed") {
        const OptionsParseResult r = parse({"--seed", "5489"});
        REQUIRE(r.options.has_value());
        REQUIRE(opts(r).seed.has_value());
        CHECK(opts(r).seed.value_or(0) == 5489U);
    }
    SECTION("the full 32-bit range") {
        const OptionsParseResult r = parse({"--seed", "4294967295"});
        REQUIRE(r.options.has_value());
        CHECK(opts(r).seed.value_or(0) == UINT32_MAX);
    }
    SECTION("out of range and negative fail: the seed is unsigned") {
        CHECK(parse({"--seed", "4294967296"}).error ==
              "main: invalid --seed argument '4294967296'");
        CHECK(parse({"--seed", "-1"}).error == "main: invalid --seed argument '-1'");
    }
    SECTION("missing value") {
        const OptionsParseResult r = parse({"--seed"});
        CHECK_FALSE(r.options.has_value());
        CHECK(r.error == "main: missing argument for --seed");
    }
    SECTION("a failed --seed leaves no options behind") {
        CHECK_FALSE(parse({"--seed", "x"}).options.has_value());
    }
}

TEST_CASE("parseArgs: --help, combinations, order", "[app][options]") {
    SECTION("--help alone") {
        const OptionsParseResult r = parse({"--help"});
        REQUIRE(r.options.has_value());
        CHECK(opts(r).help);
    }
    SECTION("flags combine in any order") {
        const OptionsParseResult r = parse({"--seed", "7", "--help", "--frames", "3"});
        REQUIRE(r.options.has_value());
        CHECK(opts(r).help);
        CHECK(opts(r).maxFrames == 3);
        CHECK(opts(r).seed.value_or(0) == 7U);
    }
    SECTION("the last occurrence wins") {
        const OptionsParseResult r = parse({"--frames", "1", "--frames", "2"});
        REQUIRE(r.options.has_value());
        CHECK(opts(r).maxFrames == 2);
    }
    SECTION("a bad flag after good ones still fails") {
        const OptionsParseResult r = parse({"--frames", "1", "--seed", "x"});
        CHECK_FALSE(r.options.has_value());
    }
}

TEST_CASE("parseArgs: --ghost", "[app][options]") {
    SECTION("alone") {
        const OptionsParseResult r = parse({"--ghost"});
        REQUIRE(r.options.has_value());
        CHECK(opts(r).ghostMode);
        CHECK(opts(r).maxFrames == -1); // nothing else changes
        CHECK_FALSE(opts(r).help);
    }
    SECTION("with the other flags, anywhere") {
        const OptionsParseResult r = parse({"--seed", "9", "--ghost", "--frames", "2"});
        REQUIRE(r.options.has_value());
        CHECK(opts(r).ghostMode);
        CHECK(opts(r).seed.value_or(0) == 9U);
        CHECK(opts(r).maxFrames == 2);
    }
    SECTION("takes no value: a word after it is an unknown argument") {
        const OptionsParseResult r = parse({"--ghost", "on"});
        CHECK_FALSE(r.options.has_value());
        CHECK(r.error == "main: unrecognized argument 'on'");
    }
}

TEST_CASE("parseArgs: --tuning FILE", "[app][options]") {
    SECTION("the path, taken as given") {
        const OptionsParseResult r = parse({"--tuning", "assets/tuning.txt"});
        REQUIRE(r.options.has_value());
        REQUIRE(opts(r).tuningFile.has_value());
        CHECK(opts(r).tuningFile.value_or(std::filesystem::path{}) ==
              std::filesystem::path("assets/tuning.txt"));
    }
    SECTION("any word is a path: existence is checked when the file is loaded, not here") {
        const OptionsParseResult r = parse({"--tuning", "--ghost"});
        REQUIRE(r.options.has_value());
        CHECK(opts(r).tuningFile.value_or(std::filesystem::path{}) ==
              std::filesystem::path("--ghost"));
        CHECK_FALSE(opts(r).ghostMode);
    }
    SECTION("missing value") {
        const OptionsParseResult r = parse({"--tuning"});
        CHECK_FALSE(r.options.has_value());
        CHECK(r.error == "main: missing argument for --tuning");
    }
    SECTION("with the other flags, anywhere; the last one wins") {
        const OptionsParseResult r =
            parse({"--tuning", "a.txt", "--seed", "9", "--tuning", "b.txt", "--frames", "2"});
        REQUIRE(r.options.has_value());
        CHECK(opts(r).tuningFile.value_or(std::filesystem::path{}) ==
              std::filesystem::path("b.txt"));
        CHECK(opts(r).seed.value_or(0) == 9U);
        CHECK(opts(r).maxFrames == 2);
    }
}

TEST_CASE("parseArgs: unknown arguments fail with the offending word", "[app][options]") {
    CHECK(parse({"--bogus"}).error == "main: unrecognized argument '--bogus'");
    CHECK(parse({"42"}).error == "main: unrecognized argument '42'");
    CHECK(parse({"--frames=3"}).error == "main: unrecognized argument '--frames=3'");
    CHECK_FALSE(parse({"--bogus"}).options.has_value());
}

TEST_CASE("kUsage names every flag and ends with a newline", "[app][options]") {
    const std::string usage(app::kUsage);
    CHECK(usage.starts_with("usage: 42run"));
    CHECK(usage.find("--frames") != std::string::npos);
    CHECK(usage.find("--seed") != std::string::npos);
    CHECK(usage.find("--help") != std::string::npos);
    CHECK(usage.find("--ghost") != std::string::npos);
    CHECK(usage.find("--tuning FILE") != std::string::npos);
    CHECK(usage.ends_with('\n'));
}
