// Where the test-only data lives: tests/fixtures/ in the source tree, handed to every test by
// tests/CMakeLists.txt as RUN_FIXTURE_DIR. The game never reads it; the three cube chunks, which
// block lanes as no kit chunk may, are the first tenants.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#ifndef RUN_FIXTURE_DIR
#error "RUN_FIXTURE_DIR is set by run_add_test in tests/CMakeLists.txt"
#endif

namespace fixtures {

/** The fixtures directory, absolute. */
inline std::filesystem::path root() {
    return std::filesystem::path{RUN_FIXTURE_DIR};
}

/** `tests/fixtures/chunks/<name>.chunk`. */
inline std::filesystem::path chunk(std::string_view name) {
    return root() / "chunks" / (std::string(name) + ".chunk");
}

} // namespace fixtures
