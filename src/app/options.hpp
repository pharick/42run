#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace app {

struct Options {
    int maxFrames{-1};                 // -1: run until the window closes
    std::optional<std::uint32_t> seed; // nullopt: draw one from std::random_device
    bool help{false};
};

inline constexpr std::string_view kUsage =
    "usage: 42run [--frames N] [--seed N] [--help]\n"
    "  --frames N   render N frames, then exit (smoke tests)\n"
    "  --seed N     chunk generator seed (printed at start; reuse to replay)\n";

struct OptionsParseResult {
    std::optional<Options> options;
    std::string error; // "main: <message>" when options is empty; the caller adds kUsage
};

// Parses argv[1..]: "--frames N", "--seed N", "--help". Unknown arguments, missing or
// non-numeric values fail. Pure: prints nothing.
[[nodiscard]] OptionsParseResult parseArgs(std::span<const char* const> args);

} // namespace app
