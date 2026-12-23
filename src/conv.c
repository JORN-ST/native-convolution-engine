#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include <fftw3.h>
#include "report.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "worker_pool.h"
#include "fft_workspace.h"
#include "cpu_dispatch.h"
enum { N = 32768 };
typedef struct {
    const float *xr, *xi;
    const IQ *h;
    IQ *y;
    int m, nt, method, active;
    NcePool *pool;
    NceFft fft;
    NceKernel kernel;
} Job;
static void *alloc(size_t n, size_t s) {
    void *p = calloc(n, s);
    if (!p)
        abort();
    return p;
}
static long long now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000000LL + t.tv_nsec;
}
static void direct(Job *j, int id) {
    // Partition into complete 16-sample blocks; kernels handle any shorter tails.
    const int groups = N / 16;
    j->kernel(j->xr, j->xi, j->h, j->m, j->y,
              id * groups / j->nt * 16, (id + 1) * groups / j->nt * 16);
}
static void run(void *context, int id) {
    Job *j = context;
    if (j->method == 0)
        direct(j, id);
    else
        nce_fft_lane(&j->fft, j->xr, j->xi, j->y, j->method == 2, id, j->active);
}

static void reduce(void *context, int id) {
    Job *j = context;
    nce_fft_reduce(&j->fft, j->y, id, j->active);
}

static void execute(Job *j) {
    j->active = j->nt;
    if (j->method != 0) {
        int blocks = nce_fft_blocks(&j->fft, j->method == 2);
        if (blocks < j->active)
            j->active = blocks;
    }
    nce_pool_run(j->pool, j->active, run, j);
    if (j->method == 2 && j->active > 1 && j->m > 1)
        nce_pool_run(j->pool, j->active, reduce, j);
}
static double bench(NceReport *report, Job *j, const IQ *ref) {
    static const char *names[] = {"SIMD", "OLS", "OLA"};
    execute(j);
    long long ns[3];
    for (int k = 0; k < 3; k++) {
        long long start = now_ns();
        execute(j);
        ns[k] = now_ns() - start;
    }
    int finite_error = 1;
    double err = 0;
    for (int n = 0; n < N; n++) {
        double e = hypot((double)j->y[n].r - ref[n].r, (double)j->y[n].i - ref[n].i);
        if (!isfinite(e)) {
            finite_error = 0;
            err = 1e9;
            break;
        }
        if (e > err)
            err = e;
    }
    double rate = nce_report_row(report, j->m, names[j->method], j->method ? j->fft.p : 0, j->nt,
                                 ns, finite_error ? err : -1);
    if (rate < 0) return -1;
    double best = N / rate / 1e6;
    printf("M=%d method=%s FFT=%d threads=%d ms=%.4f MSamples=%.4f err=%.8g %s\n", j->m,
           names[j->method], j->method ? j->fft.p : 0, j->nt, best * 1000, rate, err,
           err < .0002 ? "PASS" : "FAIL");
    return err < .0002 ? rate : -1;
}
int main(int argc, char **argv) {
    char *end = NULL;
    long maxnt = argc == 2 ? strtol(argv[1], &end, 10) : 0;
    if (maxnt < 1 || maxnt > 64 || !end || *end) {
        fprintf(stderr, "Usage: native_convolution THREADS (1-64)\n");
        return 2;
    }
    NceBackend backend;
    const char *requested = getenv("NCE_CPU_BACKEND");
    if (!nce_select_backend(requested, &backend)) {
        fprintf(stderr, "Unknown or unavailable CPU backend: %s\n", requested);
        return 2;
    }
    NceKernel kernel = nce_kernel_for(backend);
    printf("CPU backend: %s\n", nce_backend_name(backend));
    FILE *profile = fopen("profile.csv", "w");
    if (!profile)
        return 2;
    fprintf(profile, "taps,method,fft,threads,MSamples,cpu_backend\n");
    NcePool pool;
    if (!nce_pool_init(&pool, nce_sweep_width((int)maxnt))) {
        fputs("Unable to create worker pool\n", stderr);
        fclose(profile);
        return 1;
    }
    NceReport report;
    if (!nce_report_open(&report, "C11", nce_backend_name(backend), N, (int)maxnt)) {
        nce_pool_destroy(&pool);
        fclose(profile);
        return 1;
    }
    NceFftWorkspace workspace = {0};
    int taps[] = {32, 128, 512, 2048}, sizes[] = {256, 512, 1024, 2048, 4096, 8192}, ok = 1;
    const char *names[] = {"SIMD", "OLS", "OLA"};
    for (int a = 0; a < 4; a++) {
        int m = taps[a], len = N + m - 1;
        float *xr = alloc(len, sizeof(float)), *xi = alloc(len, sizeof(float));
        IQ *h = alloc(m, sizeof(IQ)), *y = alloc(N, sizeof(IQ)), *ref = alloc(N, sizeof(IQ));
        for (int i = 0; i < len; i++) {
            xr[i] = sinf(i * .031f) + .2f * cosf(i * .117f);
            xi[i] = cosf(i * .027f) - .15f * sinf(i * .13f);
        }
        for (int k = 0; k < m; k++)
            h[k] = (IQ){(float)((k * 17 % 23) - 11) / (m * 12.f),
                        (float)((k * 13 % 19) - 9) / (m * 10.f)};
        for (int n = 0; n < N; n++) {
            double r = 0, i = 0;
            for (int k = 0; k < m; k++) {
                r += (double)xr[n + k] * h[k].r - (double)xi[n + k] * h[k].i;
                i += (double)xr[n + k] * h[k].i + (double)xi[n + k] * h[k].r;
            }
            ref[n] = (IQ){(float)r, (float)i};
        }
        Job j = {.xr = xr, .xi = xi, .h = h, .y = y, .m = m, .pool = &pool,
                 .kernel = kernel};
        double best = 0;
        int bm = 0, bp = 0, bt = 0;
        for (int t = 1; t <= maxnt; t *= 2) {
            j.nt = t;
            j.method = 0;
            double v = bench(&report, &j, ref);
            if (v < 0)
                ok = 0;
            if (v > best) {
                best = v;
                bm = 0;
                bp = 0;
                bt = t;
            }
            for (int q = 0; q < 6; q++)
                if (sizes[q] >= 2 * m) {
                    nce_fft_prepare(&j.fft, &workspace, h, N, m, sizes[q], t);
                    for (j.method = 1; j.method <= 2; j.method++) {
                        v = bench(&report, &j, ref);
                        if (v < 0)
                            ok = 0;
                        if (v > best) {
                            best = v;
                            bm = j.method;
                            bp = j.fft.p;
                            bt = t;
                        }
                    }
                }
        }
        printf("BEST M=%d method=%s FFT=%d threads=%d rate=%.4f\n", m, names[bm], bp, bt, best);
        fprintf(profile, "%d,%s,%d,%d,%.4f,%s\n", m, names[bm], bp, bt, best, nce_backend_name(backend));
        free(xr);
        free(xi);
        free(h);
        free(y);
        free(ref);
    }
    nce_pool_destroy(&pool);
    nce_fft_destroy(&workspace);
    // Global FFTW cleanup must follow worker shutdown and plan destruction.
    fftwf_cleanup();
    if (ferror(profile)) ok = 0;
    if (fclose(profile)) ok = 0;
    if (!nce_report_close(&report)) ok = 0;
    return !ok;
}
