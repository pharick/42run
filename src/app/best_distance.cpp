#include "app/best_distance.hpp"

#include "engine/io/io.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace app {

namespace {

constexpr std::string_view kWhiteSpace{" \t\r\n"};

/** `text` without leading and trailing white space. */
std::string_view trimmed(std::string_view text) noexcept {
    const std::size_t first = text.find_first_not_of(kWhiteSpace);
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(kWhiteSpace) - first + 1);
}

} // namespace

int loadBestDistance(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return 0; // no run finished yet: not an error
    }
    const std::optional<std::string> text = engine::readTextFile(path, ec);
    if (!text) {
        std::cerr << engine::readFileError(path, ec) << "\n";
        return 0;
    }

    const std::string_view number = trimmed(*text);
    const bool digitsOnly =
        !number.empty() && std::ranges::all_of(number, [](char c) { return c >= '0' && c <= '9'; });
    if (!digitsOnly) {
        std::cerr << path.string() << ":1: expected a distance in whole metres\n";
        return 0;
    }
    int meters = 0;
    const std::from_chars_result parsed =
        std::from_chars(number.data(), number.data() + number.size(), meters);
    if (parsed.ec != std::errc{}) {
        return kMaxBestDistance; // all digits, so the only failure is a number too large
    }
    return std::min(meters, kMaxBestDistance);
}

bool saveBestDistance(const std::filesystem::path& path, int meters) {
    std::ofstream file(path, std::ios::out | std::ios::trunc);
    if (file) {
        file << std::clamp(meters, 0, kMaxBestDistance) << "\n";
        file.flush();
    }
    if (!file) {
        std::cerr << path.string() << ": cannot write file\n";
        return false;
    }
    return true;
}

} // namespace app
