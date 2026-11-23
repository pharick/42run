// Replaces the global allocation functions so a test can count every heap allocation this
// executable makes: "no per-frame allocation" is then checked, not assumed. Read
// `g_allocations` before and after the code under test.
//
// Include from exactly one translation unit per test executable (each test is a single TU).
// Replacement allocation functions may not be declared inline ([replacement.functions]), so the
// definitions below are ordinary ones and a second include in the same executable would be a
// duplicate-symbol link error.
//
// MSVC declares these with reserved parameter names (_Block, _Size), which cannot be repeated
// here; hence the first suppression.
#pragma once

#include <cstddef>
#include <cstdlib>
#include <new>

// NOLINTBEGIN(readability-inconsistent-declaration-parameter-name)
// NOLINTBEGIN(cppcoreguidelines-no-malloc)
// NOLINTBEGIN(cppcoreguidelines-owning-memory)
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(misc-use-anonymous-namespace)
// NOLINTBEGIN(readability-redundant-declaration)
// GCC 12 at -O2 inlines a delete below into its caller, sees a pointer from operator new reach
// std::free and calls it a mismatch. This operator new is malloc, so free is its pair.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
inline std::size_t g_allocations = 0;

void* operator new(std::size_t size) {
    ++g_allocations;
    if (void* p = std::malloc(size == 0 ? 1 : size)) {
        return p;
    }
    throw std::bad_alloc{};
}
void* operator new[](std::size_t size) {
    return operator new(size);
}
void operator delete(void* p) noexcept {
    std::free(p);
}
void operator delete[](void* p) noexcept {
    std::free(p);
}
void operator delete(void* p, std::size_t /*size*/) noexcept {
    std::free(p);
}
void operator delete[](void* p, std::size_t /*size*/) noexcept {
    std::free(p);
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
// NOLINTEND(readability-redundant-declaration)
// NOLINTEND(misc-use-anonymous-namespace)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTEND(cppcoreguidelines-owning-memory)
// NOLINTEND(cppcoreguidelines-no-malloc)
// NOLINTEND(readability-inconsistent-declaration-parameter-name)
