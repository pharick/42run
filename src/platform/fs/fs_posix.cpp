#include "platform/fs/fs.hpp"

#include <array>
#include <cerrno>  // IWYU pragma: keep
#include <climits> // IWYU pragma: keep
#include <cstdint>
#include <cstring> // IWYU pragma: keep
#include <filesystem>
#include <iostream>
#include <system_error>

#ifdef __APPLE__
#include <mach-o/dyld.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

namespace platform::fs {

std::string executablePath() {
    std::string pathStr;

#ifdef __APPLE__

    std::array<char, PATH_MAX> path{};
    auto size = static_cast<std::uint32_t>(path.size());
    if (_NSGetExecutablePath(path.data(), &size) != 0) {
        std::cerr << "fs: failed to get executable path (buffer too small)\n";
        return {};
    }
    pathStr = std::string(path.data());
#elif defined(__linux__)

    std::array<char, PATH_MAX> path{};
    auto count = readlink("/proc/self/exe", path.data(), path.size());
    if (count == -1) {
        std::cerr << "fs: failed to read /proc/self/exe (" << std::strerror(errno) << ")\n";
        return {};
    }
    pathStr = std::string(path.data(), static_cast<std::size_t>(count));

#else

    std::cerr << "fs: executable path lookup not implemented for this platform\n";
    return {};

#endif

    std::error_code ec;
    auto canonicalPath = std::filesystem::canonical(pathStr, ec);
    if (ec) {
        std::cerr << "fs: failed to canonicalize executable path (" << ec.message() << ")\n";
        return {};
    }
    return canonicalPath.string();
}

std::string assetRoot() {
    std::filesystem::path exePath = executablePath();
    if (exePath.empty()) {
        return {};
    }

#ifdef __APPLE__
    auto dir = exePath.parent_path();
    if (dir.filename() == "MacOS" && dir.parent_path().filename() == "Contents") {
        return (dir.parent_path() / "Resources" / "assets").string();
    }
#endif

    return (exePath.parent_path() / "assets").string();
}

} // namespace platform::fs
