#pragma once

#include <filesystem>

namespace engine {

/** Watches one file's write time; answers once per change. Never prints. */
class FileWatch {
public:
    explicit FileWatch(std::filesystem::path path);

    /**
     * True once when the file's write time differs from the last answer; false while unchanged
     * or while the file cannot be stat'ed.
     */
    [[nodiscard]] bool changed();
    [[nodiscard]] const std::filesystem::path& path() const noexcept;

private:
    std::filesystem::path path_;
    std::filesystem::file_time_type lastWriteTime_;
};

} // namespace engine
