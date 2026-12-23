#include <fftw3.h>
#include "report.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "worker_pool.hpp"
#include "fft_workspace.h"
#include <string>
#include <fstream>
#include "cpu_dispatch.hpp"
#include <stdexcept>
using namespace std;
constexpr int N = 32768;
using Clock = chrono::steady_clock;
void direct(nce::WorkerPool &pool, const vector<float> &xr, const vector<float> &xi,
            const vector<IQ> &h, vector<IQ> &y, int nt, nce::Kernel kernel) {
    pool.run(nt, [&](int id) {
        const int groups = N / 16;
        kernel(xr.data(), xi.data(), h.data(), static_cast<int>(h.size()), y.data(),
               id * groups / nt * 16, (id + 1) * groups / nt * 16);
    });
}

struct FftwCleanup {
    ~FftwCleanup() noexcept { fftwf_cleanup(); }
};

struct Workspace {
    NceFftWorkspace fft{};
    Workspace() = default;
    Workspace(const Workspace &) = delete;
    Workspace &operator=(const Workspace &) = delete;
    ~Workspace() { nce_fft_destroy(&fft); }
};

// Only one prepared filter is live per workspace. The pool is synchronous.
struct FFTConv {
    nce::WorkerPool &pool;
    NceFft fft;
    int nt;

    FFTConv(nce::WorkerPool &workers, Workspace &ws, const vector<IQ> &h, int p, int threads)
        : pool(workers), nt(threads) {
        nce_fft_prepare(&fft, &ws.fft, h.data(), N, static_cast<int>(h.size()), p, nt);
    }
    void run(const vector<float> &xr, const vector<float> &xi, vector<IQ> &y, bool add) {
        const int active = min(nt, nce_fft_blocks(&fft, add));
        pool.run(active, [&](int id) {
            nce_fft_lane(&fft, xr.data(), xi.data(), y.data(), add, id, active);
        });
        if (add && active > 1 && fft.m > 1)
            pool.run(active, [&](int id) { nce_fft_reduce(&fft, y.data(), id, active); });
    }
    void save(const vector<float> &xr, const vector<float> &xi, vector<IQ> &y) {
        run(xr, xi, y, false);
    }
    void add(const vector<float> &xr, const vector<float> &xi, vector<IQ> &y) {
        run(xr, xi, y, true);
    }
};
template <class F>
double bench(NceReport &report, const char *method, int m, int p, int nt, F f, vector<IQ> &y, const vector<IQ> &ref) {
    f();
    long long ns[3];
    for (int r = 0; r < 3; r++) {
        auto t = Clock::now();
        f();
        ns[r] = chrono::duration_cast<chrono::nanoseconds>(Clock::now() - t).count();
    }
    bool finite_error = true;
    double err = 0;
    for (int i = 0; i < N; i++) {
        double e = hypot(double(y[i].r) - ref[i].r, double(y[i].i) - ref[i].i);
        if (!isfinite(e)) {
            finite_error = 0;
            err = 1e9;
            break;
        }
        err = max(err, e);
    }
    double rate = nce_report_row(&report, m, method, p, nt, ns, finite_error ? err : -1);
    if (rate < 0) return -1;
    double best = N / rate / 1e6;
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
    nce::Kernel kernel;
    try {
        backend = nce::select_backend(std::getenv("NCE_CPU_BACKEND"));
        kernel = nce::kernel_for(backend);
    } catch (const std::invalid_argument &e) {
        fprintf(stderr, "%s\n", e.what());
        return 2;
    }
    printf("CPU backend: %s\n", nce::backend_name(backend));
    // Avoid importing the FFTW data symbol from Windows shared libraries.
    printf("FFTW single-precision N=%d\n", N);
    ofstream profile("profile.csv");
    profile << "taps,method,fft,threads,MSamples,cpu_backend\n";
    FftwCleanup cleanup;
    Workspace workspace;
    nce::WorkerPool pool(nce_sweep_width(maxnt));
    NceReport report;
    if (!profile || !nce_report_open(&report, "C++11", nce::backend_name(backend), N, maxnt))
        return 1;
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
            record(bench(report, "SIMD", m, 0, t, [&] { direct(pool, xr, xi, h, y, t, kernel); },
                         y, ref), "SIMD", 0, t);
            for (int p : {256, 512, 1024, 2048, 4096, 8192})
                if (p >= 2 * m) {
                    FFTConv a(pool, workspace, h, p, t);
                    record(bench(report, "OLS", m, p, t, [&] { a.save(xr, xi, y); }, y, ref), "OLS", p, t);
                    record(bench(report, "OLA", m, p, t, [&] { a.add(xr, xi, y); }, y, ref), "OLA", p, t);
                }
        }
        printf("BEST M=%d method=%s FFT=%d threads=%d rate=%.4f\n", m, bm.c_str(), bp, bt, best);
        profile << m << "," << bm << "," << bp << "," << bt << "," << best << "," << nce::backend_name(backend) << "\n";
        profile.flush();
    }
    profile.close();
    return !nce_report_close(&report) || !profile || !ok;
}
