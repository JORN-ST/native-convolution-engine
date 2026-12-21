#include "cpu_dispatch.h"
#include <stddef.h>
#include <string.h>

#if defined(__x86_64__)
#define NCE_X64 1
#include <emmintrin.h>
#elif defined(__aarch64__)
#define NCE_ARM64 1
#include <arm_neon.h>
#endif

void nce_scalar_kernel(const float *xr, const float *xi, const IQ *h, int m, IQ *y,
                       int begin, int end) {
    for (int j = begin; j < end; ++j) {
        float r = 0, i = 0;
        for (int k = 0; k < m; ++k) {
            r += xr[j + k] * h[k].r;
            r -= xi[j + k] * h[k].i;
            i += xr[j + k] * h[k].i;
            i += xi[j + k] * h[k].r;
        }
        y[j] = (IQ){r, i};
    }
}

#if defined(NCE_X64)
void nce_sse2_kernel(const float *xr, const float *xi, const IQ *h, int m, IQ *y,
                     int begin, int end) {
    enum { L = 4 };
    int j = begin;
    for (; end - j >= 2 * L; j += 2 * L) {
        __m128 r0 = _mm_setzero_ps(), r1 = r0, i0 = r0, i1 = r0;
        for (int k = 0; k < m; k++) {
            __m128 a = _mm_set1_ps(h[k].r), b = _mm_set1_ps(h[k].i),
                   x0 = _mm_loadu_ps(xr + j + k), x1 = _mm_loadu_ps(xr + j + k + L),
                   z0 = _mm_loadu_ps(xi + j + k), z1 = _mm_loadu_ps(xi + j + k + L);
            r0 = _mm_sub_ps(_mm_add_ps(r0, _mm_mul_ps(x0, a)), _mm_mul_ps(z0, b));
            r1 = _mm_sub_ps(_mm_add_ps(r1, _mm_mul_ps(x1, a)), _mm_mul_ps(z1, b));
            i0 = _mm_add_ps(_mm_add_ps(i0, _mm_mul_ps(x0, b)), _mm_mul_ps(z0, a));
            i1 = _mm_add_ps(_mm_add_ps(i1, _mm_mul_ps(x1, b)), _mm_mul_ps(z1, a));
        }
        float r[2 * L], i[2 * L];
        _mm_storeu_ps(r, r0);
        _mm_storeu_ps(r + L, r1);
        _mm_storeu_ps(i, i0);
        _mm_storeu_ps(i + L, i1);
        for (int k = 0; k < 2 * L; k++)
            y[j + k] = (IQ){r[k], i[k]};
    }
    nce_scalar_kernel(xr, xi, h, m, y, j, end);
}
#elif defined(NCE_ARM64)
void nce_neon_kernel(const float *xr, const float *xi, const IQ *h, int m, IQ *y,
                     int begin, int end) {
    enum { L = 4 };
    int j = begin;
    for (; end - j >= 2 * L; j += 2 * L) {
        float32x4_t r0 = vdupq_n_f32(0), r1 = r0, i0 = r0, i1 = r0;
        for (int k = 0; k < m; k++) {
            float32x4_t a = vdupq_n_f32(h[k].r), b = vdupq_n_f32(h[k].i),
                        x0 = vld1q_f32(xr + j + k), x1 = vld1q_f32(xr + j + k + L),
                        z0 = vld1q_f32(xi + j + k), z1 = vld1q_f32(xi + j + k + L);
            r0 = vfmsq_f32(vfmaq_f32(r0, x0, a), z0, b);
            r1 = vfmsq_f32(vfmaq_f32(r1, x1, a), z1, b);
            i0 = vfmaq_f32(vfmaq_f32(i0, x0, b), z0, a);
            i1 = vfmaq_f32(vfmaq_f32(i1, x1, b), z1, a);
        }
        float r[2 * L], i[2 * L];
        vst1q_f32(r, r0);
        vst1q_f32(r + L, r1);
        vst1q_f32(i, i0);
        vst1q_f32(i + L, i1);
        for (int k = 0; k < 2 * L; k++)
            y[j + k] = (IQ){r[k], i[k]};
    }
    nce_scalar_kernel(xr, xi, h, m, y, j, end);
}
#endif

#if defined(NCE_HAVE_AVX2) && defined(NCE_X64)
void nce_avx2_kernel(const float *, const float *, const IQ *, int, IQ *, int, int);
static int avx2_available(void) {
#if defined(__GNUC__) || defined(__clang__)
    // Compiler CPU detection also checks OS support for AVX register state.
    // The compiler initializes its CPU feature table before main().
    return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma");
#else
    return 0;
#endif
}
#endif

int nce_supported(NceBackend backend) {
    switch (backend) {
    case NCE_SCALAR: return 1;
    case NCE_SSE2:
#if defined(NCE_X64)
        return 1;
#else
        return 0;
#endif
    case NCE_NEON:
#if defined(NCE_ARM64)
        return 1;
#else
        return 0;
#endif
    case NCE_AVX2:
#if defined(NCE_HAVE_AVX2) && defined(NCE_X64)
        return avx2_available();
#else
        return 0;
#endif
    }
    return 0;
}

NceBackend nce_best_backend(void) {
    if (nce_supported(NCE_AVX2)) return NCE_AVX2;
    if (nce_supported(NCE_NEON)) return NCE_NEON;
    if (nce_supported(NCE_SSE2)) return NCE_SSE2;
    return NCE_SCALAR;
}

const char *nce_backend_name(NceBackend backend) {
    switch (backend) {
    case NCE_SCALAR: return "scalar";
    case NCE_SSE2: return "sse2";
    case NCE_AVX2: return "avx2";
    case NCE_NEON: return "neon";
    }
    return "unknown";
}

int nce_select_backend(const char *requested, NceBackend *backend) {
    if (!backend) return 0;
    if (!requested || !*requested || strcmp(requested, "auto") == 0) {
        *backend = nce_best_backend();
        return 1;
    }
    const NceBackend candidates[] = {NCE_SCALAR, NCE_SSE2, NCE_AVX2, NCE_NEON};
    for (size_t j = 0; j < sizeof(candidates) / sizeof(candidates[0]); ++j) {
        if (strcmp(requested, nce_backend_name(candidates[j])) == 0 &&
            nce_supported(candidates[j])) {
            *backend = candidates[j];
            return 1;
        }
    }
    return 0;
}

NceKernel nce_kernel_for(NceBackend backend) {
    if (!nce_supported(backend)) return NULL;
    switch (backend) {
    case NCE_SCALAR: return nce_scalar_kernel;
#if defined(NCE_X64)
    case NCE_SSE2: return nce_sse2_kernel;
#if defined(NCE_HAVE_AVX2)
    case NCE_AVX2: return nce_avx2_kernel;
#endif
#elif defined(NCE_ARM64)
    case NCE_NEON: return nce_neon_kernel;
#endif
    default: return NULL;
    }
}
