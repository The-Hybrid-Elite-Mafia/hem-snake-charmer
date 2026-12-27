// Replaces the memory functions for the test program, so a single grab on the audio path is caught.
#include "Harness.hpp"

#include <cstdlib>
#include <new>

namespace {
void note() noexcept { if (test::gCount.load(std::memory_order_relaxed)) test::gMemoryCalls.fetch_add(1, std::memory_order_relaxed); }
void* grab(std::size_t n) { note(); if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc{}; }
void  drop(void* p) noexcept { if (p) note(); std::free(p); }
}
void* operator new(std::size_t n) { return grab(n); }
void* operator new[](std::size_t n) { return grab(n); }
void  operator delete(void* p) noexcept { drop(p); }
void  operator delete[](void* p) noexcept { drop(p); }
void  operator delete(void* p, std::size_t) noexcept { drop(p); }
void  operator delete[](void* p, std::size_t) noexcept { drop(p); }
