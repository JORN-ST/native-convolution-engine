#define _POSIX_C_SOURCE 200809L
#include <fftw3.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#if defined(__AVX2__) && defined(__FMA__)
#include <immintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#endif
enum { N = 32768 };
typedef struct {
    float r, i;
} IQ;
typedef struct {
    fftwf_complex *a;
    fftwf_plan f, b;
    IQ *acc;
} Worker;
typedef struct {
    const float *xr, *xi;
    const IQ *h;
    IQ *y, *H;
    int m, p, hop, nt, method;
    Worker *w;
} Job;
typedef struct {
    Job *j;
    int id;
} Task;
static void *alloc(size_t n, size_t s) {
    void *p = calloc(n, s);
    if (!p)
        abort();
    return p;
}
static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}
static void direct(Job *j, int id) {
#if defined(__AVX2__) && defined(__FMA__)
    enum { L = 8 };
#elif defined(__aarch64__) || defined(__SSE2__)
    enum { L = 4 };
#else
    enum { L = 1 };
#endif
    int groups = N / (2 * L);
    for (int g = id * groups / j->nt; g < (id + 1) * groups / j->nt; g++) {
        int n = g * 2 * L;
#if defined(__AVX2__) && defined(__FMA__)
        __m256 r0 = _mm256_setzero_ps(), r1 = r0, i0 = r0, i1 = r0;
        for (int k = 0; k < j->m; k++) {
            __m256 a = _mm256_set1_ps(j->h[k].r), b = _mm256_set1_ps(j->h[k].i);
            __m256 x0 = _mm256_loadu_ps(j->xr + n + k), x1 = _mm256_loadu_ps(j->xr + n + k + L),
                   z0 = _mm256_loadu_ps(j->xi + n + k), z1 = _mm256_loadu_ps(j->xi + n + k + L);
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
#elif defined(__aarch64__)
        float32x4_t r0 = vdupq_n_f32(0), r1 = r0, i0 = r0, i1 = r0;
        for (int k = 0; k < j->m; k++) {
            float32x4_t a = vdupq_n_f32(j->h[k].r), b = vdupq_n_f32(j->h[k].i),
                        x0 = vld1q_f32(j->xr + n + k), x1 = vld1q_f32(j->xr + n + k + L),
                        z0 = vld1q_f32(j->xi + n + k), z1 = vld1q_f32(j->xi + n + k + L);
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
#elif defined(__SSE2__)
        __m128 r0 = _mm_setzero_ps(), r1 = r0, i0 = r0, i1 = r0;
        for (int k = 0; k < j->m; k++) {
            __m128 a = _mm_set1_ps(j->h[k].r), b = _mm_set1_ps(j->h[k].i),
                   x0 = _mm_loadu_ps(j->xr + n + k), x1 = _mm_loadu_ps(j->xr + n + k + L),
                   z0 = _mm_loadu_ps(j->xi + n + k), z1 = _mm_loadu_ps(j->xi + n + k + L);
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
#else
        float r[2] = {0}, i[2] = {0};
        for (int k = 0; k < j->m; k++)
            for (int q = 0; q < 2; q++) {
                float x = j->xr[n + k + q], z = j->xi[n + k + q];
                r[q] += x * j->h[k].r - z * j->h[k].i;
                i[q] += x * j->h[k].i + z * j->h[k].r;
            }
#endif
        for (int q = 0; q < 2 * L; q++)
            j->y[n + q] = (IQ){r[q], i[q]};
    }
}
static void fft_run(Job *j, int id) {
    Worker *w = &j->w[id];
    int len = N + j->m - 1, blocks = ((j->method == 1 ? N : len) + j->hop - 1) / j->hop;
    if (j->method == 2)
        memset(w->acc, 0, N * sizeof(IQ));
    for (int b = id * blocks / j->nt; b < (id + 1) * blocks / j->nt; b++) {
        int pos = b * j->hop, limit = j->method == 1 ? j->p : j->hop;
        memset(w->a, 0, j->p * sizeof(*w->a));
        for (int k = 0; k < limit && pos + k < len; k++) {
            w->a[k][0] = j->xr[pos + k];
            w->a[k][1] = j->xi[pos + k];
        }
        fftwf_execute(w->f);
        for (int k = 0; k < j->p; k++) {
            float r = w->a[k][0], i = w->a[k][1];
            w->a[k][0] = r * j->H[k].r - i * j->H[k].i;
            w->a[k][1] = r * j->H[k].i + i * j->H[k].r;
        }
        fftwf_execute(w->b);
        if (j->method == 1) {
            for (int k = 0; k < j->hop && pos + k < N; k++)
                j->y[pos + k] = (IQ){w->a[k + j->m - 1][0] / j->p, w->a[k + j->m - 1][1] / j->p};
        } else
            for (int k = 0; k < j->p; k++) {
                int q = pos + k - j->m + 1;
                if (q >= 0 && q < N) {
                    w->acc[q].r += w->a[k][0] / j->p;
                    w->acc[q].i += w->a[k][1] / j->p;
                }
            }
    }
}
static void *run(void *arg) {
    Task *t = arg;
    if (t->j->method == 0)
        direct(t->j, t->id);
    else
        fft_run(t->j, t->id);
    return NULL;
}
static void execute(Job *j) {
    pthread_t threads[64];
    Task tasks[64];
    for (int t = 0; t < j->nt; t++) {
        tasks[t] = (Task){j, t};
        if (j->nt == 1)
            run(&tasks[t]);
        else if (pthread_create(&threads[t], NULL, run, &tasks[t]))
            abort();
    }
    if (j->nt > 1)
        for (int t = 0; t < j->nt; t++)
            pthread_join(threads[t], NULL);
    if (j->method == 2)
        for (int n = 0; n < N; n++) {
            IQ z = {0, 0};
            for (int t = 0; t < j->nt; t++) {
                z.r += j->w[t].acc[n].r;
                z.i += j->w[t].acc[n].i;
            }
            j->y[n] = z;
        }
}
static void setup(Job *j, int p) {
    j->p = p;
    j->hop = p - j->m + 1;
    j->H = alloc(p, sizeof(IQ));
    j->w = alloc(j->nt, sizeof(Worker));
    for (int t = 0; t < j->nt; t++) {
        Worker *w = &j->w[t];
        w->a = fftwf_alloc_complex(p);
        if (!w->a)
            abort();
        w->f = fftwf_plan_dft_1d(p, w->a, w->a, FFTW_FORWARD, FFTW_ESTIMATE);
        w->b = fftwf_plan_dft_1d(p, w->a, w->a, FFTW_BACKWARD, FFTW_ESTIMATE);
        if (!w->f || !w->b)
            abort();
        w->acc = alloc(N, sizeof(IQ));
    }
    Worker *w = &j->w[0];
    memset(w->a, 0, p * sizeof(*w->a));
    for (int k = 0; k < j->m; k++) {
        w->a[k][0] = j->h[j->m - 1 - k].r;
        w->a[k][1] = j->h[j->m - 1 - k].i;
    }
    fftwf_execute(w->f);
    for (int k = 0; k < p; k++)
        j->H[k] = (IQ){w->a[k][0], w->a[k][1]};
}
static void teardown(Job *j) {
    for (int t = 0; t < j->nt; t++) {
        Worker *w = &j->w[t];
        fftwf_destroy_plan(w->f);
        fftwf_destroy_plan(w->b);
        fftwf_free(w->a);
        free(w->acc);
    }
    free(j->w);
    free(j->H);
}
static double bench(Job *j, const IQ *ref) {
    static const char *names[] = {"SIMD", "OLS", "OLA"};
    execute(j);
    double best = 1e9;
    for (int k = 0; k < 3; k++) {
        double t = now();
        execute(j);
        double dt = now() - t;
        if (dt < best)
            best = dt;
    }
    double err = 0;
    for (int n = 0; n < N; n++) {
        double e = hypot((double)j->y[n].r - ref[n].r, (double)j->y[n].i - ref[n].i);
        if (!isfinite(e)) {
            err = 1e9;
            break;
        }
        if (e > err)
            err = e;
    }
    double rate = N / best / 1e6;
    printf("M=%d method=%s FFT=%d threads=%d ms=%.4f MSamples=%.4f err=%.8g %s\n", j->m,
           names[j->method], j->method ? j->p : 0, j->nt, best * 1000, rate, err,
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
    FILE *profile = fopen("profile.csv", "w");
    if (!profile)
        return 2;
    fprintf(profile, "taps,method,fft,threads,MSamples\n");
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
        Job j = {.xr = xr, .xi = xi, .h = h, .y = y, .m = m};
        double best = 0;
        int bm = 0, bp = 0, bt = 0;
        for (int t = 1; t <= maxnt; t *= 2) {
            j.nt = t;
            j.method = 0;
            double v = bench(&j, ref);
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
                    setup(&j, sizes[q]);
                    for (j.method = 1; j.method <= 2; j.method++) {
                        v = bench(&j, ref);
                        if (v < 0)
                            ok = 0;
                        if (v > best) {
                            best = v;
                            bm = j.method;
                            bp = j.p;
                            bt = t;
                        }
                    }
                    teardown(&j);
                }
        }
        printf("BEST M=%d method=%s FFT=%d threads=%d rate=%.4f\n", m, names[bm], bp, bt, best);
        fprintf(profile, "%d,%s,%d,%d,%.4f\n", m, names[bm], bp, bt, best);
        free(xr);
        free(xi);
        free(h);
        free(y);
        free(ref);
    }
    fclose(profile);
    return !ok;
}
