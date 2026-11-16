#include "engine/io/file_watch.hpp"

#include <system_error>
#include <utility>

namespace engine {

FileWatch::FileWatch(std::filesystem::path path) : path_{std::move(path)} {
    std::error_code ec;
    lastWriteTime_ = std::filesystem::last_write_time(path_, ec);
    if (ec) {
        lastWriteTime_ = std::filesystem::file_time_type::min();
    }
}

bool FileWatch::changed() {
    std::error_code ec;
    const std::filesystem::file_time_type writeTime = std::filesystem::last_write_time(path_, ec);
    if (ec) {
        return false; // cannot stat
    }
    if (writeTime != lastWriteTime_) {
        lastWriteTime_ = writeTime;
        return true;
    }
    return false;
}

const std::filesystem::path& FileWatch::path() const noexcept {
    return path_;
}

} // namespace engine
