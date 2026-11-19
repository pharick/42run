#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace engine {

/**
 * Reads a whole file as bytes. Returns nullopt and sets `ec` on failure (an open failure or a short
 * read reports std::errc::io_error). Never prints.
 */
[[nodiscard]] std::optional<std::vector<std::uint8_t>> readFile(const std::filesystem::path& path,
                                                                std::error_code& ec);

/** Reads a whole file as a string; same contract as readFile. Never prints. */
[[nodiscard]] std::optional<std::string> readTextFile(const std::filesystem::path& path,
                                                      std::error_code& ec);

/** readFile that prints readFileError on std::cerr when it fails. */
[[nodiscard]] std::optional<std::vector<std::uint8_t>> loadFile(const std::filesystem::path& path);

/** readTextFile that prints readFileError on std::cerr when it fails. */
[[nodiscard]] std::optional<std::string> loadTextFile(const std::filesystem::path& path);

/** The diagnostic for a failed read: "<path>: cannot read file (<reason>)". */
[[nodiscard]] std::string readFileError(const std::filesystem::path& path,
                                        const std::error_code& ec);

} // namespace engine
