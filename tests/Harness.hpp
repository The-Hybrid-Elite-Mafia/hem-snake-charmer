#pragma once
// Small test harness: every check prints what was measured. Also counts heap use.
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>

namespace test {

inline int gChecks = 0, gFails = 0;
inline std::atomic<bool>          gCount{false};
inline std::atomic<std::uint64_t> gMemoryCalls{0};

struct MemoryWatch {   // counts every allocation AND release while alive
    MemoryWatch() { gMemoryCalls = 0; gCount = true; }
    ~MemoryWatch() { gCount = false; }
    static std::uint64_t calls() { return gMemoryCalls; }
};

inline void section(const char* name) { std::printf("\n== %s\n", name); std::fflush(stdout); }

inline bool check(bool ok, const char* fmt, ...) {
    ++gChecks;
    if (!ok) ++gFails;
    std::printf("  %s  ", ok ? "PASS" : "FAIL");
    va_list a;
    va_start(a, fmt);
    std::vprintf(fmt, a);
    va_end(a);
    std::printf("\n");
    std::fflush(stdout);
    return ok;
}

inline int summary(const char* what) {
    std::printf("\n%s: %d checks, %d failed -> %s\n", what, gChecks, gFails, gFails ? "FAIL" : "PASS");
    return gFails ? 1 : 0;
}

} // namespace test
