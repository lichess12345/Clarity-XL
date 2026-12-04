#pragma once
// Hot inner loops with CPU vector instructions and runtime dispatch:
//  - baseline SSE2 (every x86-64 CPU), always compiled
//  - AVX2 + FMA (Intel Haswell+, AMD Ryzen+), used only if the CPU reports support
// Intrinsics map 1:1 to machine instructions (assembler level) but, unlike inline asm,
// they also compile in 64-bit MSVC and stay readable.

#include <cstddef>
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
  #define CLARITY_X86 1
  #include <immintrin.h>
  #if defined(_MSC_VER)
    #include <intrin.h>
    #define CLARITY_TARGET_AVX2
  #else
    #define CLARITY_TARGET_AVX2 __attribute__ ((target ("avx2,fma")))
  #endif
#endif

namespace clarity::simd
{

inline void cmacScalar (float* dr, float* di, const float* xr, const float* xi, const float* hr, const float* hi, size_t k, size_t n) noexcept
{
    for (; k < n; ++k)
    {
        dr[k] += xr[k] * hr[k] - xi[k] * hi[k];
        di[k] += xr[k] * hi[k] + xi[k] * hr[k];
    }
}

#if CLARITY_X86
inline void cmacSSE2 (float* __restrict dr, float* __restrict di, const float* __restrict xr, const float* __restrict xi,
                      const float* __restrict hr, const float* __restrict hi, size_t n) noexcept
{
    size_t k = 0;
    for (; k + 4 <= n; k += 4)
    {
        const __m128 a = _mm_loadu_ps (xr + k), b = _mm_loadu_ps (xi + k);
        const __m128 c = _mm_loadu_ps (hr + k), d = _mm_loadu_ps (hi + k);
        __m128 r = _mm_loadu_ps (dr + k), i = _mm_loadu_ps (di + k);
        r = _mm_sub_ps (_mm_add_ps (r, _mm_mul_ps (a, c)), _mm_mul_ps (b, d));
        i = _mm_add_ps (i, _mm_add_ps (_mm_mul_ps (a, d), _mm_mul_ps (b, c)));
        _mm_storeu_ps (dr + k, r); _mm_storeu_ps (di + k, i);
    }
    cmacScalar (dr, di, xr, xi, hr, hi, k, n);
}

CLARITY_TARGET_AVX2
inline void cmacAVX2 (float* __restrict dr, float* __restrict di, const float* __restrict xr, const float* __restrict xi,
                      const float* __restrict hr, const float* __restrict hi, size_t n) noexcept
{
    size_t k = 0;
    for (; k + 8 <= n; k += 8)
    {
        const __m256 a = _mm256_loadu_ps (xr + k), b = _mm256_loadu_ps (xi + k);
        const __m256 c = _mm256_loadu_ps (hr + k), d = _mm256_loadu_ps (hi + k);
        __m256 r = _mm256_loadu_ps (dr + k), i = _mm256_loadu_ps (di + k);
        r = _mm256_fmadd_ps (a, c, r); r = _mm256_fnmadd_ps (b, d, r);
        i = _mm256_fmadd_ps (a, d, i); i = _mm256_fmadd_ps (b, c, i);
        _mm256_storeu_ps (dr + k, r); _mm256_storeu_ps (di + k, i);
    }
    cmacScalar (dr, di, xr, xi, hr, hi, k, n);
}

inline bool cpuHasAvx2Fma() noexcept
{
  #if defined(_MSC_VER)
    int r[4]; __cpuid (r, 0); if (r[0] < 7) return false;
    __cpuid (r, 1);
    const bool fma = (r[2] & (1 << 12)) != 0, osxsave = (r[2] & (1 << 27)) != 0, avx = (r[2] & (1 << 28)) != 0;
    if (! (fma && osxsave && avx)) return false;
    if ((_xgetbv (0) & 6) != 6) return false;          // OS saves the YMM registers
    __cpuidex (r, 7, 0);
    return (r[1] & (1 << 5)) != 0;                     // AVX2
  #else
    __builtin_cpu_init();
    return __builtin_cpu_supports ("avx2") && __builtin_cpu_supports ("fma");
  #endif
}
#endif

// complex multiply-accumulate on split (SoA) arrays: d += x * h
inline void cmac (float* __restrict dr, float* __restrict di, const float* __restrict xr, const float* __restrict xi,
                  const float* __restrict hr, const float* __restrict hi, size_t n) noexcept
{
#if CLARITY_X86
    static const bool avx2 = cpuHasAvx2Fma();
    if (avx2) cmacAVX2 (dr, di, xr, xi, hr, hi, n);
    else      cmacSSE2 (dr, di, xr, xi, hr, hi, n);
#else
    cmacScalar (dr, di, xr, xi, hr, hi, 0, n);
#endif
}

} // namespace clarity::simd
