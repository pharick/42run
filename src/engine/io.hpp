#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace engine {

// Read a file into a vector of bytes. Returns std::nullopt on error, and sets ec to the error code.
[[nodiscard]] std::optional<std::vector<std::uint8_t>> readFile(const std::filesystem::path& path,
                                                                std::error_code& ec);

// Read a text file into a string. Returns std::nullopt on error, and sets ec to the error code.
[[nodiscard]] std::optional<std::string> readTextFile(const std::filesystem::path& path,
                                                      std::error_code& ec);

// Return a human-readable error message for a file read error.
[[nodiscard]] std::string readFileError(const std::filesystem::path& path,
                                        const std::error_code& ec);

} // namespace engine
