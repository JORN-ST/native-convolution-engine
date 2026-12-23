#define main benchmark_main
#include "../src/conv.cpp"
#undef main

int main() {
    FftwCleanup cleanup;
    Workspace workspace;
    // A replacement thread would lose its thread-local counter, even if the OS
    // reused its ID. Changing the width also checks inactive lanes and barriers.
    nce::WorkerPool pool(8);
    int observed[8] = {}, expected[8] = {};
    for (int step = 0; step < 2048; ++step) {
        const int active = 1 + (step * 5 % 8);
        pool.run(active, [&](int id) {
            static thread_local int calls = 0;
            observed[id] = ++calls;
        });
        for (int id = 0; id < 8; ++id) {
            expected[id] += id < active;
            if (observed[id] != expected[id])
                return 1;
        }
    }

    vector<float> xr(N + 127), xi(N + 127);
    vector<IQ> y(N);
    for (size_t i = 0; i < xr.size(); ++i) {
        xr[i] = static_cast<float>(i % 23) / 23;
        xi[i] = static_cast<float>(i % 17) / 17;
    }
    // Exercise a partial final block, fewer blocks than lanes, changed filters
    // on a cached plan and alternating OLA/OLS calls on the same output.
    for (int p : {8192, 256, 8192}) {
        fftwf_plan first = nullptr;
        for (int m : {128, 1, 7, 127}) {
            vector<IQ> h(m);
            h[m - 1] = {0, 1};
            const int nt = m == 7 ? 3 : 8;
            xr.resize(N + m - 1);
            xi.resize(N + m - 1);
            FFTConv conv(pool, workspace, h, p, nt);
            auto plan = workspace.fft.lane[0].forward[conv.fft.slot];
            if (first && plan != first)
                return 2;
            first = plan;
            for (bool add : {true, false, true}) {
                conv.run(xr, xi, y, add);
                for (int j = 0; j < N; ++j) {
                    const int k = j + m - 1;
                    if (!(hypot(y[j].r + xi[k], y[j].i - xr[k]) < 0.0002))
                        return 3;
                }
            }
        }
    }
    puts("PASS: persistent workers, FFT plan reuse and OLA boundaries");
    return 0;
}
