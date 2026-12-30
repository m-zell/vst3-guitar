#pragma once

#include <cstdint>

#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
    #include <xmmintrin.h>
    #define GTR_DENORMALS_SSE 1
#elif defined(__aarch64__)
    #define GTR_DENORMALS_ARM64 1
#endif

namespace gtr
{

/** Flushes denormal numbers to zero while it exists. Decaying filters would otherwise become very slow. */
class ScopedNoDenormals
{
public:
#if GTR_DENORMALS_SSE
    ScopedNoDenormals() noexcept : previous(_mm_getcsr()) { _mm_setcsr(previous | 0x8040u); }
    ~ScopedNoDenormals() { _mm_setcsr(previous); }
#elif GTR_DENORMALS_ARM64
    ScopedNoDenormals() noexcept
    {
        asm volatile("mrs %0, fpcr" : "=r"(previous));
        asm volatile("msr fpcr, %0" : : "r"(previous | (uint64_t(1) << 24)));
    }
    ~ScopedNoDenormals() { asm volatile("msr fpcr, %0" : : "r"(previous)); }
#else
    ScopedNoDenormals() noexcept = default;
#endif
    ScopedNoDenormals(const ScopedNoDenormals&) = delete;
    ScopedNoDenormals& operator=(const ScopedNoDenormals&) = delete;

private:
#if GTR_DENORMALS_SSE
    unsigned int previous;
#elif GTR_DENORMALS_ARM64
    uint64_t previous = 0;
#endif
};

} // namespace gtr
