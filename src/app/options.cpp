#include "app/options.hpp"

#include "engine/io/parsing.hpp"

#include <cstddef>

namespace app {

namespace {

/** The failed result, its diagnostic "main: <message>". */
OptionsParseResult fail(std::string_view message) {
    return {.options = std::nullopt, .error = engine::parseError("main", message)};
}

OptionsParseResult missingValue(std::string_view flag) {
    return fail("missing argument for " + std::string(flag));
}

OptionsParseResult invalidValue(std::string_view flag, std::string_view value) {
    return fail("invalid " + std::string(flag) + " argument '" + std::string(value) + "'");
}

/** The argument after the flag at `i`, with `i` moved onto it; null when the flag is the last. */
const char* valueAfter(std::span<const char* const> args, std::size_t& i) noexcept {
    return i + 1 < args.size() ? args[++i] : nullptr;
}

} // namespace

OptionsParseResult parseArgs(std::span<const char* const> args) {
    Options options{};

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];
        if (arg == "--help") {
            options.help = true;
        } else if (arg == "--ghost") {
            options.ghostMode = true;
        } else if (arg == "--frames") {
            const char* value = valueAfter(args, i);
            if (value == nullptr) {
                return missingValue(arg);
            }
            if (!engine::parseNumber(value, options.maxFrames)) {
                return invalidValue(arg, value);
            }
        } else if (arg == "--seed") {
            const char* value = valueAfter(args, i);
            if (value == nullptr) {
                return missingValue(arg);
            }
            std::uint32_t seed{};
            if (!engine::parseNumber(value, seed)) {
                return invalidValue(arg, value);
            }
            options.seed = seed;
        } else if (arg == "--tuning") {
            const char* value = valueAfter(args, i);
            if (value == nullptr) {
                return missingValue(arg);
            }
            options.tuningFile = std::filesystem::path(value);
        } else {
            return fail("unrecognized argument '" + std::string(arg) + "'");
        }
    }

    return {.options = options, .error = {}};
}

} // namespace app
