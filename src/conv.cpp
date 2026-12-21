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
#include "cpu_dispatch.hpp"
#include <stdexcept>
using namespace std;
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
            int nt, nce::Backend backend) {
    const auto kernel = nce::kernel_for(backend);
    // Keep SIMD register blocks intact across workers; each kernel handles its tail.
    parallel(N / 16, nt, [&](int, int lo, int hi) {
        kernel(xr.data(), xi.data(), h.data(), static_cast<int>(h.size()), y.data(),
               lo * 16, hi * 16);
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
    nce::Backend backend;
    try {
        backend = nce::select_backend(std::getenv("NCE_CPU_BACKEND"));
    } catch (const std::invalid_argument &e) {
        fprintf(stderr, "%s\n", e.what());
        return 2;
    }
    printf("CPU backend: %s\n", nce::backend_name(backend));
    // Avoid importing the FFTW data symbol from Windows shared libraries.
    printf("FFTW single-precision N=%d\n", N);
    ofstream profile("profile.csv");
    profile << "taps,method,fft,threads,MSamples,cpu_backend\n";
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
            record(bench("SIMD", m, 0, t, [&] { direct(xr, xi, h, y, t, backend); }, y, ref), "SIMD", 0, t);
            for (int p : {256, 512, 1024, 2048, 4096, 8192})
                if (p >= 2 * m) {
                    FFTConv a(h, p, t);
                    record(bench("OLS", m, p, t, [&] { a.save(xr, xi, y); }, y, ref), "OLS", p, t);
                    record(bench("OLA", m, p, t, [&] { a.add(xr, xi, y); }, y, ref), "OLA", p, t);
                }
        }
        printf("BEST M=%d method=%s FFT=%d threads=%d rate=%.4f\n", m, bm.c_str(), bp, bt, best);
        profile << m << "," << bm << "," << bp << "," << bt << "," << best << "," << nce::backend_name(backend) << "\n";
        profile.flush();
    }
    return !ok;
}
