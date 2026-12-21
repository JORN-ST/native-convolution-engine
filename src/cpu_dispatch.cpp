#include "cpu_dispatch.hpp"
#include <cstring>
#include <stdexcept>
#include <string>

#if defined(__x86_64__) || defined(_M_X64)
#define NCE_X64 1
#include <emmintrin.h>
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#elif defined(__aarch64__) || defined(_M_ARM64)
#define NCE_ARM64 1
#if defined(_MSC_VER) && !defined(__clang__)
#include <arm64_neon.h>
#else
#include <arm_neon.h>
#endif
#endif

namespace nce {
void scalar_kernel(const float *xr, const float *xi, const IQ *h, int m, IQ *y,
                   int begin, int end) {
    for (int j = begin; j < end; ++j) {
        float r = 0, i = 0;
        for (int k = 0; k < m; ++k) {
            r += xr[j + k] * h[k].r;
            r -= xi[j + k] * h[k].i;
            i += xr[j + k] * h[k].i;
            i += xi[j + k] * h[k].r;
        }
        y[j] = {r, i};
    }
}

#if defined(NCE_X64)
void sse2_kernel(const float *xr, const float *xi, const IQ *h, int m, IQ *y,
                 int begin, int end) {
    constexpr int L = 4;
    int j = begin;
    for (; end - j >= 2 * L; j += 2 * L) {
        __m128 r0 = _mm_setzero_ps(), r1 = r0, i0 = r0, i1 = r0;
        for (int k = 0; k < m; k++) {
            auto ar = _mm_set1_ps(h[k].r), ai = _mm_set1_ps(h[k].i);
            auto x0 = _mm_loadu_ps(&xr[j + k]), x1 = _mm_loadu_ps(&xr[j + k + L]),
                 z0 = _mm_loadu_ps(&xi[j + k]), z1 = _mm_loadu_ps(&xi[j + k + L]);
            r0 = _mm_sub_ps(_mm_add_ps(r0, _mm_mul_ps(x0, ar)), _mm_mul_ps(z0, ai));
            r1 = _mm_sub_ps(_mm_add_ps(r1, _mm_mul_ps(x1, ar)), _mm_mul_ps(z1, ai));
            i0 = _mm_add_ps(_mm_add_ps(i0, _mm_mul_ps(x0, ai)), _mm_mul_ps(z0, ar));
            i1 = _mm_add_ps(_mm_add_ps(i1, _mm_mul_ps(x1, ai)), _mm_mul_ps(z1, ar));
        }
        alignas(16) float r[2 * L], i[2 * L];
        _mm_store_ps(r, r0);
        _mm_store_ps(r + L, r1);
        _mm_store_ps(i, i0);
        _mm_store_ps(i + L, i1);
        for (int k = 0; k < 2 * L; k++)
            y[j + k] = {r[k], i[k]};
    }
    scalar_kernel(xr, xi, h, m, y, j, end);
}
#elif defined(NCE_ARM64)
void neon_kernel(const float *xr, const float *xi, const IQ *h, int m, IQ *y,
                 int begin, int end) {
    constexpr int L = 4;
    int j = begin;
    for (; end - j >= 2 * L; j += 2 * L) {
        float32x4_t r0 = vdupq_n_f32(0), r1 = r0, i0 = r0, i1 = r0;
        for (int k = 0; k < m; k++) {
            auto ar = vdupq_n_f32(h[k].r), ai = vdupq_n_f32(h[k].i);
            auto x0 = vld1q_f32(&xr[j + k]), x1 = vld1q_f32(&xr[j + k + L]),
                 z0 = vld1q_f32(&xi[j + k]), z1 = vld1q_f32(&xi[j + k + L]);
            r0 = vfmaq_f32(r0, x0, ar);
            r0 = vfmsq_f32(r0, z0, ai);
            r1 = vfmaq_f32(r1, x1, ar);
            r1 = vfmsq_f32(r1, z1, ai);
            i0 = vfmaq_f32(i0, x0, ai);
            i0 = vfmaq_f32(i0, z0, ar);
            i1 = vfmaq_f32(i1, x1, ai);
            i1 = vfmaq_f32(i1, z1, ar);
        }
        float r[2 * L], i[2 * L];
        vst1q_f32(r, r0);
        vst1q_f32(r + L, r1);
        vst1q_f32(i, i0);
        vst1q_f32(i + L, i1);
        for (int k = 0; k < 2 * L; k++)
            y[j + k] = {r[k], i[k]};
    }
    scalar_kernel(xr, xi, h, m, y, j, end);
}
#endif

#if defined(NCE_HAVE_AVX2) && defined(NCE_X64)
void avx2_kernel(const float *, const float *, const IQ *, int, IQ *, int, int);

static bool avx2_available() {
#if defined(_MSC_VER)
    int regs[4];
    __cpuid(regs, 0);
    if (regs[0] < 7)
        return false;
    __cpuidex(regs, 1, 0);
    constexpr int required = (1 << 12) | (1 << 27) | (1 << 28); // FMA, OSXSAVE, AVX
    if ((regs[2] & required) != required || (_xgetbv(0) & 6) != 6)
        return false;
    __cpuidex(regs, 7, 0);
    return (regs[1] & (1 << 5)) != 0;
#elif defined(__GNUC__) || defined(__clang__)
    // Compiler CPU detection accounts for OS support for AVX register state.
    __builtin_cpu_init();
    return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma");
#else
    return false;
#endif
}
#endif

bool supported(Backend backend) {
    switch (backend) {
    case Backend::scalar: return true;
    case Backend::sse2:
#if defined(NCE_X64)
        return true; // x86-64 ABI baseline
#else
        return false;
#endif
    case Backend::neon:
#if defined(NCE_ARM64)
        return true; // AArch64 application ABI baseline
#else
        return false;
#endif
    case Backend::avx2:
#if defined(NCE_HAVE_AVX2) && defined(NCE_X64)
        { static const bool available = avx2_available(); return available; }
#else
        return false;
#endif
    }
    return false;
}

Backend best_backend() {
    for (auto backend : {Backend::avx2, Backend::neon, Backend::sse2})
        if (supported(backend))
            return backend;
    return Backend::scalar;
}

const char *backend_name(Backend backend) {
    switch (backend) {
    case Backend::scalar: return "scalar";
    case Backend::sse2: return "sse2";
    case Backend::avx2: return "avx2";
    case Backend::neon: return "neon";
    }
    return "unknown";
}

Backend select_backend(const char *requested) {
    if (!requested || !*requested || std::strcmp(requested, "auto") == 0)
        return best_backend();
    for (auto backend : {Backend::scalar, Backend::sse2, Backend::avx2, Backend::neon})
        if (std::strcmp(requested, backend_name(backend)) == 0) {
            if (!supported(backend))
                throw std::invalid_argument(std::string("CPU backend unavailable: ") + requested);
            return backend;
        }
    throw std::invalid_argument(std::string("Unknown CPU backend: ") + requested);
}

Kernel kernel_for(Backend backend) {
    if (!supported(backend))
        throw std::invalid_argument("CPU backend unavailable");
    switch (backend) {
    case Backend::scalar: return scalar_kernel;
#if defined(NCE_X64)
    case Backend::sse2: return sse2_kernel;
#if defined(NCE_HAVE_AVX2)
    case Backend::avx2: return avx2_kernel;
#endif
#elif defined(NCE_ARM64)
    case Backend::neon: return neon_kernel;
#endif
    default: throw std::invalid_argument("CPU backend not built");
    }
}
}
