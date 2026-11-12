#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace app {

/** The parsed command line. */
struct Options {
    bool help{false};
    int maxFrames{-1};                               // -1: no limit
    std::optional<std::uint32_t> seed;               // nullopt: draw one from std::random_device
    std::optional<std::filesystem::path> tuningFile; // nullopt: <assets>/tuning.txt
    bool ghostMode{false};
};

inline constexpr std::string_view kUsage =
    "usage: 42run [--frames N] [--seed N] [--tuning FILE] [--ghost] [--help]\n"
    "  --frames N     render N frames, then exit (smoke tests)\n"
    "  --seed N       chunk generator seed (printed at start; reuse to replay)\n"
    "  --tuning FILE  tuning file instead of assets/tuning.txt (either reloads on save)\n"
    "  --ghost        run through obstacles (collisions off; F1 inspect still outlines them)\n";

/** Either the options or the diagnostic, never both; the caller prints `error` then kUsage. */
struct OptionsParseResult {
    std::optional<Options> options;
    std::string error; // "main: <message>"
};

/**
 * Parses argv[1..]: "--frames N", "--seed N", "--tuning FILE", "--ghost", "--help". Unknown
 * arguments and missing or non-numeric values fail. Never prints.
 */
[[nodiscard]] OptionsParseResult parseArgs(std::span<const char* const> args);

} // namespace app
