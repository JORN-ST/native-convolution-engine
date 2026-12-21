#include "cpu_dispatch.hpp"
#include <immintrin.h>

namespace nce {
void avx2_kernel(const float *xr, const float *xi, const IQ *h, int m, IQ *y,
                 int begin, int end) {
    constexpr int L = 8;
    int j = begin;
    for (; end - j >= 2 * L; j += 2 * L) {
        __m256 r0 = _mm256_setzero_ps(), r1 = r0, i0 = r0, i1 = r0;
        for (int k = 0; k < m; k++) {
            auto ar = _mm256_set1_ps(h[k].r), ai = _mm256_set1_ps(h[k].i);
            auto x0 = _mm256_loadu_ps(&xr[j + k]), x1 = _mm256_loadu_ps(&xr[j + k + L]),
                 z0 = _mm256_loadu_ps(&xi[j + k]), z1 = _mm256_loadu_ps(&xi[j + k + L]);
            r0 = _mm256_fmadd_ps(x0, ar, r0);
            r0 = _mm256_fnmadd_ps(z0, ai, r0);
            r1 = _mm256_fmadd_ps(x1, ar, r1);
            r1 = _mm256_fnmadd_ps(z1, ai, r1);
            i0 = _mm256_fmadd_ps(x0, ai, i0);
            i0 = _mm256_fmadd_ps(z0, ar, i0);
            i1 = _mm256_fmadd_ps(x1, ai, i1);
            i1 = _mm256_fmadd_ps(z1, ar, i1);
        }
        alignas(32) float r[2 * L], i[2 * L];
        _mm256_store_ps(r, r0);
        _mm256_store_ps(r + L, r1);
        _mm256_store_ps(i, i0);
        _mm256_store_ps(i + L, i1);
        for (int k = 0; k < 2 * L; k++)
            y[j + k] = {r[k], i[k]};
    }
    scalar_kernel(xr, xi, h, m, y, j, end);
}
}
