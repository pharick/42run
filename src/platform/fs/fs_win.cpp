#include "platform/fs/fs.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <array>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <windows.h>

namespace platform::fs {

std::string executablePath() {
    // The longest path Windows knows, in wide characters: MAX_PATH (260) is too short for some.
    constexpr std::size_t kMaxPathSize{32768};
    std::array<wchar_t, kMaxPathSize> buffer{};
    DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0 || length == buffer.size()) {
        std::cerr << "fs: failed to get executable path (error " << GetLastError() << ")\n";
        return {};
    }
    return std::filesystem::path(std::wstring_view(buffer.data(), length))
        .string(); // TODO(M5.2): encoding
}

std::string assetRoot() {
    std::filesystem::path exePath = executablePath();
    if (exePath.empty()) {
        return {};
    }
    return (exePath.parent_path() / "assets").string();
}

} // namespace platform::fs
