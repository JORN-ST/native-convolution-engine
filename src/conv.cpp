#include <fftw3.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <thread>
#include <string>
#include <limits>
#include <fstream>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#else
#include <immintrin.h>
#endif
using namespace std;
struct IQ {
    float r, i;
};
static_assert(sizeof(IQ) == 8, "IQ must contain two floats");
constexpr int N = 32768;
using Clock = chrono::steady_clock;
template <class F> void parallel(int n, int nt, F f) {
    if (nt == 1) {
        f(0, 0, n);
        return;
    }
    vector<thread> w;
    for (int t = 0; t < nt; t++)
        w.emplace_back([&, t] { f(t, t * n / nt, (t + 1) * n / nt); });
    for (auto &a : w)
        a.join();
}
void direct(const vector<float> &xr, const vector<float> &xi, const vector<IQ> &h, vector<IQ> &y,
            int nt) {
    int m = h.size();
#if defined(__AVX2__)
    enum { L = 8 };
#elif defined(__ARM_NEON) || defined(__ARM_NEON__)
    enum { L = 4 };
#else
    enum { L = 4 };
#endif
    parallel(N / (2 * L), nt, [&](int, int lo, int hi) {
        for (int g = lo; g < hi; g++) {
            int j = g * 2 * L;
#if defined(__AVX2__)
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
#elif defined(__ARM_NEON) || defined(__ARM_NEON__)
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
#else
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
#endif
            for (int k = 0; k < 2 * L; k++)
                y[j + k] = {r[k], i[k]};
        }
    });
}
struct Worker {
    fftwf_complex *a;
    fftwf_plan f, b;
    int p;
    Worker(int p) : p(p) {
        a = fftwf_alloc_complex(p);
        if (!a)
            abort();
        f = fftwf_plan_dft_1d(p, a, a, FFTW_FORWARD, FFTW_ESTIMATE);
        b = fftwf_plan_dft_1d(p, a, a, FFTW_BACKWARD, FFTW_ESTIMATE);
        if (!f || !b)
            abort();
    }
    ~Worker() {
        fftwf_destroy_plan(f);
        fftwf_destroy_plan(b);
        fftwf_free(a);
    }
    void clear() {
        for (int i = 0; i < p; i++)
            a[i][0] = a[i][1] = 0;
    }
    void transform(const vector<IQ> &H) {
        fftwf_execute(f);
        for (int i = 0; i < p; i++) {
            float r = a[i][0], z = a[i][1];
            a[i][0] = r * H[i].r - z * H[i].i;
            a[i][1] = r * H[i].i + z * H[i].r;
        }
        fftwf_execute(b);
    }
};
struct FFTConv {
    int p, m, hop, nt;
    vector<IQ> H;
    vector<Worker *> w;
    vector<vector<IQ>> accum;
    FFTConv(const vector<IQ> &h, int p, int nt)
        : p(p), m(h.size()), hop(p - m + 1), nt(nt), H(p), accum(nt, vector<IQ>(N)) {
        for (int i = 0; i < nt; i++)
            w.push_back(new Worker(p));
        auto a = w[0];
        a->clear();
        for (int k = 0; k < m; k++) {
            a->a[k][0] = h[m - 1 - k].r;
            a->a[k][1] = h[m - 1 - k].i;
        }
        fftwf_execute(a->f);
        for (int k = 0; k < p; k++)
            H[k] = {a->a[k][0], a->a[k][1]};
    }
    ~FFTConv() {
        for (auto a : w)
            delete a;
    }
    void save(const vector<float> &xr, const vector<float> &xi, vector<IQ> &y) {
        parallel((N + hop - 1) / hop, nt, [&](int t, int lo, int hi) {
            auto a = w[t];
            for (int block = lo; block < hi; block++) {
                int pos = block * hop;
                a->clear();
                for (int j = 0; j < p && pos + j < (int)xr.size(); j++) {
                    a->a[j][0] = xr[pos + j];
                    a->a[j][1] = xi[pos + j];
                }
                a->transform(H);
                for (int j = 0; j < hop && pos + j < N; j++)
                    y[pos + j] = {a->a[j + m - 1][0] / p, a->a[j + m - 1][1] / p};
            }
        });
    }
    void add(const vector<float> &xr, const vector<float> &xi, vector<IQ> &y) {
        parallel((xr.size() + hop - 1) / hop, nt, [&](int t, int lo, int hi) {
            auto a = w[t];
            auto &z = accum[t];
            fill(z.begin(), z.end(), IQ{});
            for (int block = lo; block < hi; block++) {
                int pos = block * hop;
                a->clear();
                for (int j = 0; j < hop && pos + j < (int)xr.size(); j++) {
                    a->a[j][0] = xr[pos + j];
                    a->a[j][1] = xi[pos + j];
                }
                a->transform(H);
                for (int j = 0; j < p; j++) {
                    int k = pos + j - m + 1;
                    if (k >= 0 && k < N) {
                        z[k].r += a->a[j][0] / p;
                        z[k].i += a->a[j][1] / p;
                    }
                }
            }
        });
        for (int j = 0; j < N; j++) {
            IQ z{};
            for (int t = 0; t < nt; t++) {
                z.r += accum[t][j].r;
                z.i += accum[t][j].i;
            }
            y[j] = z;
        }
    }
};
template <class F>
double bench(const char *method, int m, int p, int nt, F f, vector<IQ> &y, const vector<IQ> &ref) {
    f();
    double best = 1e9;
    for (int r = 0; r < 3; r++) {
        auto t = Clock::now();
        f();
        best = min(best, chrono::duration<double>(Clock::now() - t).count());
    }
    double err = 0;
    for (int i = 0; i < N; i++) {
        double e = hypot(double(y[i].r) - ref[i].r, double(y[i].i) - ref[i].i);
        if (!isfinite(e)) {
            err = 1e9;
            break;
        }
        err = max(err, e);
    }
    double rate = N / best / 1e6;
    printf("M=%d method=%s FFT=%d threads=%d ms=%.4f MSamples=%.4f err=%.8g %s\n", m, method, p, nt,
           best * 1000, rate, err, err < .0002 ? "PASS" : "FAIL");
    fflush(stdout);
    return err < .0002 ? rate : -1;
}
int main(int argc, char **argv) {
    if (argc != 2 || atoi(argv[1]) < 1 || atoi(argv[1]) > 64) {
        fprintf(stderr, "Usage: native_convolution THREADS (1-64)\n");
        return 2;
    }
    int maxnt = atoi(argv[1]);
    // Avoid importing the FFTW data symbol from Windows shared libraries.
    printf("FFTW single-precision N=%d\n", N);
    ofstream profile("profile.csv");
    profile << "taps,method,fft,threads,MSamples\n";
    bool ok = true;
    for (int m : {32, 128, 512, 2048}) {
        vector<float> xr(N + m - 1), xi(N + m - 1);
        vector<IQ> h(m), y(N), ref(N);
        for (size_t i = 0; i < xr.size(); i++) {
            xr[i] = sinf(i * .031f) + .2f * cosf(i * .117f);
            xi[i] = cosf(i * .027f) - .15f * sinf(i * .13f);
        }
        for (int k = 0; k < m; k++)
            h[k] = {float((k * 17 % 23) - 11) / (m * 12.f), float((k * 13 % 19) - 9) / (m * 10.f)};
        for (int i = 0; i < N; i++) {
            double r = 0, z = 0;
            for (int k = 0; k < m; k++) {
                r += double(xr[i + k]) * h[k].r - double(xi[i + k]) * h[k].i;
                z += double(xr[i + k]) * h[k].i + double(xi[i + k]) * h[k].r;
            }
            ref[i] = {float(r), float(z)};
        }
        double best = 0;
        string bm;
        int bp = 0, bt = 0;
        auto record = [&](double v, const char *method, int p, int t) {
            if (v < 0)
                ok = false;
            if (v > best) {
                best = v;
                bm = method;
                bp = p;
                bt = t;
            }
        };
        for (int t = 1; t <= maxnt; t *= 2) {
            record(bench("SIMD", m, 0, t, [&] { direct(xr, xi, h, y, t); }, y, ref), "SIMD", 0, t);
            for (int p : {256, 512, 1024, 2048, 4096, 8192})
                if (p >= 2 * m) {
                    FFTConv a(h, p, t);
                    record(bench("OLS", m, p, t, [&] { a.save(xr, xi, y); }, y, ref), "OLS", p, t);
                    record(bench("OLA", m, p, t, [&] { a.add(xr, xi, y); }, y, ref), "OLA", p, t);
                }
        }
        printf("BEST M=%d method=%s FFT=%d threads=%d rate=%.4f\n", m, bm.c_str(), bp, bt, best);
        profile << m << "," << bm << "," << bp << "," << bt << "," << best << "\n";
        profile.flush();
    }
    return !ok;
}
