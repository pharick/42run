#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace engine {

struct Image {
    int width{0};
    int height{0};
    std::vector<std::uint8_t> rgb;

    [[nodiscard]] std::array<std::uint8_t, 3> pixel(int x, int yFromBottom) const;
};

[[nodiscard]] std::optional<Image> parseBmp(std::span<const std::uint8_t> bytes,
                                            std::string_view name);
[[nodiscard]] std::optional<Image> loadBmp(const std::filesystem::path& path);

} // namespace engine
