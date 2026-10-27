#pragma once

#include <string>

namespace platform::fs {

/** The canonical path of the running executable; prints the reason and returns empty on failure. */
std::string executablePath();
/**
 * The assets/ directory: <bundle>/Contents/Resources/assets on macOS, else next to the executable;
 * empty on failure.
 */
std::string assetRoot();

} // namespace platform::fs
