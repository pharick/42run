#include "app/options.hpp"

#include "engine/io/parsing.hpp"

#include <cstddef>

namespace app {

OptionsParseResult parseArgs(std::span<const char* const> args) {
    Options options{};

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];
        if (arg == "--help") {
            options.help = true;
        } else if (arg == "--frames") {
            if (i + 1 >= args.size()) {
                return {
                    .options = std::nullopt,
                    .error = "main: missing argument for --frames",
                };
            }
            if (!engine::parseNumber(args[i + 1], options.maxFrames)) {
                return {
                    .options = std::nullopt,
                    .error = "main: invalid --frames argument '" + std::string(args[i + 1]) + "'",
                };
            }
            ++i;
        } else if (arg == "--seed") {
            if (i + 1 >= args.size()) {
                return {
                    .options = std::nullopt,
                    .error = "main: missing argument for --seed",
                };
            }
            std::uint32_t seed{};
            if (!engine::parseNumber(args[i + 1], seed)) {
                return {
                    .options = std::nullopt,
                    .error = "main: invalid --seed argument '" + std::string(args[i + 1]) + "'",
                };
            }
            options.seed = seed;
            ++i;
        } else if (arg == "--tuning") {
            if (i + 1 >= args.size()) {
                return {
                    .options = std::nullopt,
                    .error = "main: missing argument for --tuning",
                };
            }
            options.tuningFile = std::filesystem::path(args[i + 1]);
            ++i;
        } else if (arg == "--ghost") {
            options.ghostMode = true;
        } else {
            return {
                .options = std::nullopt,
                .error = "main: unrecognized argument '" + std::string(arg) + "'",
            };
        }
    }

    return {
        .options = options,
        .error = {},
    };
}

} // namespace app
