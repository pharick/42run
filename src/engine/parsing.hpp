#pragma once

#include "engine/math/vec.hpp"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace engine {

/* binary data parsing */

// assume little-endian host architecture
[[nodiscard]] inline std::uint16_t readU16(std::span<const std::uint8_t> bytes,
                                           std::size_t offset) {
    std::uint16_t value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

[[nodiscard]] inline std::uint32_t readU32(std::span<const std::uint8_t> bytes,
                                           std::size_t offset) {
    std::uint32_t value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

[[nodiscard]] inline std::int32_t readI32(std::span<const std::uint8_t> bytes, std::size_t offset) {
    std::int32_t value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

/* text parsing */

// One line without its terminator ("\n" or "\r\n"). Blank lines come back empty rather than
// being skipped, so the caller's line counter stays in step with the file.
[[nodiscard]] inline std::string_view nextLine(std::string_view& data) {
    const std::size_t end = data.find('\n');
    std::string_view line = data.substr(0, end);
    data.remove_prefix(end == std::string_view::npos ? data.size() : end + 1);
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    return line;
}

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

// Whole-token number: from_chars with no trailing characters. Integers reject a sign the type
// cannot hold, so an unsigned T fails on "-1".
template <typename T>
[[nodiscard]] bool parseNumber(std::string_view token, T& out) {
    const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), out);
    return ec == std::errc{} && ptr == token.data() + token.size();
}

[[nodiscard]] inline bool parseFloat(std::string_view token, float& out) {
    return parseNumber(token, out);
}

[[nodiscard]] inline bool parseInt(std::string_view token, int& out) {
    return parseNumber(token, out);
}

[[nodiscard]] inline bool parseVec3(std::string_view& rest, math::Vec3& out) {
    std::string_view token = nextToken(rest);
    if (!parseFloat(token, out.x)) {
        return false;
    }
    token = nextToken(rest);
    if (!parseFloat(token, out.y)) {
        return false;
    }
    token = nextToken(rest);
    return parseFloat(token, out.z);
}

[[nodiscard]] inline bool parseVec2(std::string_view& rest, math::Vec2& out) {
    std::string_view token = nextToken(rest);
    if (!parseFloat(token, out.x)) {
        return false;
    }
    token = nextToken(rest);
    return parseFloat(token, out.y);
}

[[nodiscard]] inline std::string parseError(std::string_view source, std::string_view message) {
    return std::string(source) + ": " + std::string(message);
}

[[nodiscard]] inline std::string parseError(std::string_view source, int line,
                                            std::string_view message) {
    return std::string(source) + ':' + std::to_string(line) + ": " + std::string(message);
}

} // namespace engine
