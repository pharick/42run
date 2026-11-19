#include "engine/io/io.hpp"

#include <cstddef>
#include <fstream>
#include <ios>
#include <iostream>
#include <system_error>

namespace engine {

namespace {

template <typename Container>
std::optional<Container> readInto(const std::filesystem::path& path, std::error_code& ec) {
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) {
        return std::nullopt;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        ec = std::make_error_code(std::errc::io_error);
        return std::nullopt;
    }
    Container data(static_cast<std::size_t>(size), typename Container::value_type{});
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size));
    if (in.gcount() != static_cast<std::streamsize>(size)) {
        ec = std::make_error_code(std::errc::io_error);
        return std::nullopt;
    }
    return data;
}

/** `read(path, ec)`, with readFileError printed when it fails. */
template <typename Read>
auto loadWith(Read read, const std::filesystem::path& path) {
    std::error_code ec;
    auto data = read(path, ec);
    if (!data) {
        std::cerr << readFileError(path, ec) << "\n";
    }
    return data;
}

} // namespace

std::optional<std::vector<std::uint8_t>> readFile(const std::filesystem::path& path,
                                                  std::error_code& ec) {
    return readInto<std::vector<std::uint8_t>>(path, ec);
}

std::optional<std::string> readTextFile(const std::filesystem::path& path, std::error_code& ec) {
    return readInto<std::string>(path, ec);
}

std::optional<std::vector<std::uint8_t>> loadFile(const std::filesystem::path& path) {
    return loadWith(readFile, path);
}

std::optional<std::string> loadTextFile(const std::filesystem::path& path) {
    return loadWith(readTextFile, path);
}

std::string readFileError(const std::filesystem::path& path, const std::error_code& ec) {
    return path.string() + ": cannot read file (" + ec.message() + ")";
}

} // namespace engine
