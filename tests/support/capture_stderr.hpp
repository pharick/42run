// Redirects std::cerr into a buffer for the lifetime of the object, so a test can check what a
// loader printed (the diagnostics rule: one compiler-style line per failure) or that it printed
// nothing. Not thread-safe; tests are single-threaded.
#pragma once

#include <iostream>
#include <sstream>
#include <streambuf>
#include <string>

class CaptureStderr {
public:
    CaptureStderr() : old_{std::cerr.rdbuf(buffer_.rdbuf())} {}
    ~CaptureStderr() { std::cerr.rdbuf(old_); }
    CaptureStderr(const CaptureStderr&) = delete;
    CaptureStderr& operator=(const CaptureStderr&) = delete;
    CaptureStderr(CaptureStderr&&) = delete;
    CaptureStderr& operator=(CaptureStderr&&) = delete;

    /** Everything written to std::cerr since construction. */
    [[nodiscard]] std::string str() const { return buffer_.str(); }

private:
    std::ostringstream buffer_;
    std::streambuf* old_;
};
