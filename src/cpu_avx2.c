#include "cpu_dispatch.h"
#include <immintrin.h>

void nce_avx2_kernel(const float *xr, const float *xi, const IQ *h, int m, IQ *y,
                     int begin, int end) {
    enum { L = 8 };
    int j = begin;
    for (; end - j >= 2 * L; j += 2 * L) {
        __m256 r0 = _mm256_setzero_ps(), r1 = r0, i0 = r0, i1 = r0;
        for (int k = 0; k < m; k++) {
            __m256 a = _mm256_set1_ps(h[k].r), b = _mm256_set1_ps(h[k].i);
            __m256 x0 = _mm256_loadu_ps(xr + j + k), x1 = _mm256_loadu_ps(xr + j + k + L),
                   z0 = _mm256_loadu_ps(xi + j + k), z1 = _mm256_loadu_ps(xi + j + k + L);
            r0 = _mm256_fnmadd_ps(z0, b, _mm256_fmadd_ps(x0, a, r0));
            r1 = _mm256_fnmadd_ps(z1, b, _mm256_fmadd_ps(x1, a, r1));
            i0 = _mm256_fmadd_ps(z0, a, _mm256_fmadd_ps(x0, b, i0));
            i1 = _mm256_fmadd_ps(z1, a, _mm256_fmadd_ps(x1, b, i1));
        }
        float r[2 * L], i[2 * L];
        _mm256_storeu_ps(r, r0);
        _mm256_storeu_ps(r + L, r1);
        _mm256_storeu_ps(i, i0);
        _mm256_storeu_ps(i + L, i1);
        for (int k = 0; k < 2 * L; k++)
            y[j + k] = (IQ){r[k], i[k]};
    }
    nce_scalar_kernel(xr, xi, h, m, y, j, end);
}
