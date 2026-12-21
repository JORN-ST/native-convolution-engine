#include "cpu_dispatch.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    const NceBackend backends[] = {NCE_SCALAR, NCE_SSE2, NCE_AVX2, NCE_NEON};
    const int begins[] = {0, 3};
    const int counts[] = {0, 1, 7, 8, 15, 16, 17, 31, 32, 33, 257};
    const int taps_set[] = {1, 7, 127};
    NceBackend chosen;
    const NceBackend best = nce_best_backend();
    if (!nce_supported(best) || !nce_select_backend(NULL, &chosen) || chosen != best ||
        !nce_select_backend("auto", &chosen) || chosen != best ||
        nce_select_backend("invalid", &chosen))
        return 1;
    int tested = 0;
    for (size_t b = 0; b < sizeof(backends) / sizeof(backends[0]); ++b) {
        NceBackend backend = backends[b];
        const char *name = nce_backend_name(backend);
        NceKernel kernel = nce_kernel_for(backend);
        if (!nce_supported(backend)) {
            if (nce_select_backend(name, &chosen) || kernel)
                return 1;
            printf("SKIP unavailable: %s\n", name);
            continue;
        }
        if (!nce_select_backend(name, &chosen) || chosen != backend || !kernel)
            return 1;
        for (size_t a = 0; a < sizeof(begins) / sizeof(begins[0]); ++a)
            for (size_t c = 0; c < sizeof(counts) / sizeof(counts[0]); ++c)
                for (size_t t = 0; t < sizeof(taps_set) / sizeof(taps_set[0]); ++t) {
                    const int begin = begins[a], end = begin + counts[c], taps = taps_set[t];
                    const int len = end + taps - 1;
                    float *xr = malloc((len ? len : 1) * sizeof(*xr));
                    float *xi = malloc((len ? len : 1) * sizeof(*xi));
                    IQ *h = malloc(taps * sizeof(*h)), *y = malloc((end + 1) * sizeof(*y));
                    if (!xr || !xi || !h || !y) abort();
                    for (int j = 0; j < len; ++j) {
                        xr[j] = (float)sin(j * .123);
                        xi[j] = (float)cos(j * .19);
                    }
                    for (int k = 0; k < taps; ++k)
                        h[k] = (IQ){sinf(k + 1.f) / taps, cosf(k + 1.f) / taps};
                    for (int j = 0; j <= end; ++j)
                        y[j] = (IQ){123, -123};
                    kernel(xr, xi, h, taps, y, begin, end);
                    int valid = 1;
                    for (int j = 0; j <= end; ++j) {
                        if (j < begin || j == end) {
                            if (y[j].r != 123 || y[j].i != -123)
                                valid = 0;
                            continue;
                        }
                        double r = 0, i = 0;
                        for (int k = 0; k < taps; ++k) {
                            r += (double)xr[j+k] * h[k].r - (double)xi[j+k] * h[k].i;
                            i += (double)xr[j+k] * h[k].i + (double)xi[j+k] * h[k].r;
                        }
                        if (!(hypot(y[j].r - r, y[j].i - i) < .0002))
                            valid = 0;
                    }
                    free(xr); free(xi); free(h); free(y);
                    if (!valid) {
                        fprintf(stderr, "%s failed: begin=%d end=%d taps=%d\n", name, begin, end, taps);
                        return 1;
                    }
                    ++tested;
                }
        printf("PASS: %s\n", name);
    }
    printf("Auto: %s; %d range comparisons passed\n", nce_backend_name(best), tested);
    return 0;
}
