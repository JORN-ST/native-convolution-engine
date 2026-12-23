#define main benchmark_main
#include "../src/conv.cpp"
#undef main
#include <random>

int main() {
    FftwCleanup cleanup;
    Workspace workspace;
    nce::WorkerPool pool(4);
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(-1, 1);
    for (int m : {1, 32, 127, 512}) {
        for (int mode = 0; mode < 4; ++mode) {
            vector<float> xr(N + m - 1), xi(N + m - 1);
            vector<IQ> h(m), ref(N), y(N);
            for (auto &v : h)
                v = {dist(rng) / m, dist(rng) / m};
            if (mode == 1)
                xr[N / 2] = 1;
            if (mode >= 2)
                for (size_t j = 0; j < xr.size(); ++j) {
                    xr[j] = dist(rng);
                    xi[j] = mode == 3 ? dist(rng) : 0;
                }
            for (int j = 0; j < N; ++j) {
                double r = 0, i = 0;
                for (int k = 0; k < m; ++k) {
                    r += double(xr[j + k]) * h[k].r - double(xi[j + k]) * h[k].i;
                    i += double(xr[j + k]) * h[k].i + double(xi[j + k]) * h[k].r;
                }
                ref[j] = {float(r), float(i)};
            }
            auto check = [&](const char *name) {
                for (int j = 0; j < N; ++j)
                    if (!(hypot(double(y[j].r) - ref[j].r, double(y[j].i) - ref[j].i) < 0.0002)) {
                        fprintf(stderr, "%s failed: taps=%d mode=%d sample=%d\n", name, m, mode, j);
                        return false;
                    }
                return true;
            };
            for (int nt : {1, 2, 4}) {
                for (auto backend : {nce::Backend::scalar, nce::Backend::sse2,
                                     nce::Backend::avx2, nce::Backend::neon}) {
                    if (!nce::supported(backend))
                        continue;
                    direct(pool, xr, xi, h, y, nt, nce::kernel_for(backend));
                    if (!check(nce::backend_name(backend)))
                        return 1;
                }
                for (int p : {1024, 2048}) {
                    FFTConv fft(pool, workspace, h, p, nt);
                    fft.save(xr, xi, y);
                    if (!check("OLS"))
                        return 1;
                    fft.add(xr, xi, y);
                    if (!check("OLA"))
                        return 1;
                }
            }
        }
    }
    puts("All numerical tests passed");
}
