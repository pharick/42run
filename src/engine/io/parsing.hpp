#pragma once

#include "engine/math/vec.hpp"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace engine {

/* binary data parsing */

/** The little-endian uint16 at `offset`. Assumes a little-endian host; the caller checks bounds. */
[[nodiscard]] inline std::uint16_t readU16(std::span<const std::uint8_t> bytes,
                                           std::size_t offset) {
    std::uint16_t value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

/** The little-endian uint32 at `offset`; see readU16. */
[[nodiscard]] inline std::uint32_t readU32(std::span<const std::uint8_t> bytes,
                                           std::size_t offset) {
    std::uint32_t value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

/** The little-endian int32 at `offset`; see readU16. */
[[nodiscard]] inline std::int32_t readI32(std::span<const std::uint8_t> bytes, std::size_t offset) {
    std::int32_t value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

/* text parsing */

/**
 * Returns the next line of `data` without its terminator ("\n" or "\r\n") and advances past it.
 * Blank lines come back empty rather than being skipped, so the caller's line counter stays in
 * step with the file.
 */
[[nodiscard]] inline std::string_view nextLine(std::string_view& data) {
    const std::size_t end = data.find('\n');
    std::string_view line = data.substr(0, end);
    data.remove_prefix(end == std::string_view::npos ? data.size() : end + 1);
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    return line;
}

/**
 * Returns the next space- or tab-separated token of `rest` and advances past it; empty when only
 * blanks remain.
 */
[[nodiscard]] inline std::string_view nextToken(std::string_view& rest) {
    const auto start = rest.find_first_not_of(" \t");
    if (start == std::string_view::npos) {
        rest = {};
        return {};
    }
    rest.remove_prefix(start);
    const auto len = rest.find_first_of(" \t");
    const std::string_view token = rest.substr(0, len);
    rest.remove_prefix(token.size());
    return token;
}

/** True when only blanks are left of `rest`. Never allocates. */
[[nodiscard]] inline bool atLineEnd(std::string_view rest) noexcept {
    return rest.find_first_not_of(" \t") == std::string_view::npos;
}

/**
 * Parses the whole token as a number: from_chars with no trailing characters. Integers reject a
 * sign the type cannot hold, so an unsigned T fails on "-1". A float must be finite: "inf" and
 * "nan" fail. `out` is unspecified on failure.
 */
template <typename T>
[[nodiscard]] bool parseNumber(std::string_view token, T& out) {
    const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), out);
    if (ec != std::errc{} || ptr != token.data() + token.size()) {
        return false;
    }
    if constexpr (std::is_floating_point_v<T>) {
        if (!std::isfinite(out)) {
            return false;
        }
    }
    return true;
}

/** Parses the next three tokens of `rest` as floats; false on failure, `rest` partly consumed. */
[[nodiscard]] inline bool parseVec3(std::string_view& rest, math::Vec3& out) {
    std::string_view token = nextToken(rest);
    if (!parseNumber(token, out.x)) {
        return false;
    }
    token = nextToken(rest);
    if (!parseNumber(token, out.y)) {
        return false;
    }
    token = nextToken(rest);
    return parseNumber(token, out.z);
}

/** Parses the next two tokens of `rest` as floats; false on failure, `rest` partly consumed. */
[[nodiscard]] inline bool parseVec2(std::string_view& rest, math::Vec2& out) {
    std::string_view token = nextToken(rest);
    if (!parseNumber(token, out.x)) {
        return false;
    }
    token = nextToken(rest);
    return parseNumber(token, out.y);
}

/** The compiler-style diagnostic "<source>: <message>". */
[[nodiscard]] inline std::string parseError(std::string_view source, std::string_view message) {
    return std::string(source) + ": " + std::string(message);
}

/** The compiler-style diagnostic "<source>:<line>: <message>". */
[[nodiscard]] inline std::string parseError(std::string_view source, int line,
                                            std::string_view message) {
    return std::string(source) + ':' + std::to_string(line) + ": " + std::string(message);
}

/**
 * Prints parseError(source, message) on std::cerr and returns nullopt, which converts to any
 * std::optional: `return fail(name, "empty file");`.
 */
inline std::nullopt_t fail(std::string_view source, std::string_view message) {
    std::cerr << parseError(source, message) << "\n";
    return std::nullopt;
}

/** Prints parseError(source, line, message) on std::cerr and returns nullopt. */
inline std::nullopt_t fail(std::string_view source, int line, std::string_view message) {
    std::cerr << parseError(source, line, message) << "\n";
    return std::nullopt;
}

} // namespace engine
