# Copies the contents of FROM into TO: cmake -DFROM=<dir> -DTO=<dir> -P copy_assets.cmake.
# file(COPY) keeps each file's timestamp and skips a file whose copy already carries it, so an
# untouched shader keeps its mtime and the Release game's watch stays quiet. It does the job of
# `cmake -E copy_directory_if_different`, which needs CMake 3.26; Ubuntu 22.04 ships 3.22.
file(COPY "${FROM}/" DESTINATION "${TO}")
