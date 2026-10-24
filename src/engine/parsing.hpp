#pragma once

#include "engine/math/vec.hpp"

#include <charconv>
#include <string_view>
#include <system_error>

namespace engine {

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

[[nodiscard]] inline bool parseFloat(std::string_view token, float& out) {
    const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), out);
    return ec == std::errc{} && ptr == token.data() + token.size();
}

[[nodiscard]] inline bool parseInt(std::string_view token, int& out) {
    const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), out);
    return ec == std::errc{} && ptr == token.data() + token.size();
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

} // namespace engine
