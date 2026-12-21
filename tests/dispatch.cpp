#include "cpu_dispatch.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

using nce::Backend;

int main() {
    constexpr std::array<Backend, 4> backends{{Backend::scalar, Backend::sse2, Backend::avx2, Backend::neon}};
    if (!nce::supported(nce::best_backend()) ||
        nce::select_backend(nullptr) != nce::best_backend() ||
        nce::select_backend("auto") != nce::best_backend())
        return 1;
    try {
        nce::select_backend("invalid");
        return 1;
    } catch (const std::invalid_argument &) {}

    int tested = 0;
    for (auto backend : backends) {
        const auto name = nce::backend_name(backend);
        if (!nce::supported(backend)) {
            try {
                nce::select_backend(name);
                return 1;
            } catch (const std::invalid_argument &) {}
            try {
                nce::kernel_for(backend);
                return 1;
            } catch (const std::invalid_argument &) {}
            std::printf("SKIP unavailable: %s\n", name);
            continue;
        }
        if (nce::select_backend(name) != backend)
            return 1;
        auto kernel = nce::kernel_for(backend);
        for (int begin : {0, 3})
            for (int count : {0, 1, 7, 8, 15, 16, 17, 31, 32, 33, 257})
                for (int taps : {1, 7, 127}) {
                    const int end = begin + count;
                    std::vector<float> xr(end + taps - 1), xi(xr.size());
                    std::vector<IQ> h(taps), y(end + 1, {123, -123});
                    for (size_t j = 0; j < xr.size(); ++j) {
                        xr[j] = std::sin(j * .123);
                        xi[j] = std::cos(j * .19);
                    }
                    for (int k = 0; k < taps; ++k)
                        h[k] = {std::sin(k + 1.f) / taps, std::cos(k + 1.f) / taps};
                    kernel(xr.data(), xi.data(), h.data(), taps, y.data(), begin, end);
                    for (int j = 0; j <= end; ++j) {
                        if (j < begin || j == end) {
                            if (y[j].r != 123 || y[j].i != -123)
                                return 1;
                            continue;
                        }
                        double r = 0, i = 0;
                        for (int k = 0; k < taps; ++k) {
                            r += double(xr[j+k]) * h[k].r - double(xi[j+k]) * h[k].i;
                            i += double(xr[j+k]) * h[k].i + double(xi[j+k]) * h[k].r;
                        }
                        if (!(std::hypot(y[j].r - r, y[j].i - i) < .0002)) {
                            std::fprintf(stderr, "%s failed at %d, count=%d, taps=%d\n",
                                         name, j, count, taps);
                            return 1;
                        }
                    }
                    ++tested;
                }
        std::printf("PASS: %s\n", name);
    }
    std::printf("Auto: %s; %d range comparisons passed\n",
                nce::backend_name(nce::best_backend()), tested);
}
