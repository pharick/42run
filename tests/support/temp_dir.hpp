// A scratch directory under the system temp dir, unique per object, removed on destruction.
// Tests write inline fixtures into it (a kit.txt, a .chunk, a shader pair) and hand the paths to
// the loaders under test.
#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <system_error>

class TempDir {
public:
    TempDir() {
        static std::atomic<int> counter{0};
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dir_ = std::filesystem::temp_directory_path() /
               ("42run-test-" + std::to_string(stamp) + "-" + std::to_string(counter++));
        std::filesystem::create_directories(dir_);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&&) = delete;
    TempDir& operator=(TempDir&&) = delete;

    /** The directory itself. */
    [[nodiscard]] const std::filesystem::path& path() const noexcept { return dir_; }

    /** Writes `text` to `name` inside the directory and returns the file's path. */
    [[nodiscard]] std::filesystem::path write(std::string_view name, std::string_view text) const {
        const std::filesystem::path file = dir_ / name;
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << text;
        return file;
    }

private:
    std::filesystem::path dir_;
};
