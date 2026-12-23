#define main benchmark_main
#include "../src/conv.c"
#undef main

static void count_calls(void *arg, int id) {
    // Even when an OS recycles a thread ID, TLS is reset on a new thread.
    static _Thread_local int calls;
    int *observed = arg;
    observed[id] = ++calls;
}

static int check_pool(NcePool *pool, NceFftWorkspace *ws) {
    int observed[8] = {0}, expected[8] = {0};
    for (int step = 0; step < 2048; ++step) {
        int active = 1 + (step * 5 % 8);
        nce_pool_run(pool, active, count_calls, observed);
        for (int id = 0; id < 8; ++id) {
            expected[id] += id < active;
            if (observed[id] != expected[id])
                return 1;
        }
    }

    // Partial last block, fewer blocks than lanes, changed filters and repeated OLA.
    static float xr[N + 127], xi[N + 127];
    static IQ y[N];
    for (int i = 0; i < N + 127; ++i) {
        xr[i] = (float)(i % 23) / 23;
        xi[i] = (float)(i % 17) / 17;
    }
    const int sizes[] = {8192, 256, 8192}, taps[] = {128, 1, 7, 127};
    for (int a = 0; a < 3; ++a) {
        fftwf_plan first = NULL;
        for (int t = 0; t < 4; ++t) {
            int m = taps[t];
            IQ h[128] = {{0, 0}};
            h[m - 1].i = 1;
            Job j = {.xr = xr, .xi = xi, .h = h, .y = y, .m = m,
                     .nt = m == 7 ? 3 : 8, .pool = pool};
            nce_fft_prepare(&j.fft, ws, h, N, m, sizes[a], j.nt);
            fftwf_plan plan = ws->lane[0].forward[j.fft.slot];
            if (first && first != plan)
                return 2;
            first = plan;
            for (int test = 0; test < 3; ++test) {
                j.method = test == 1 ? 1 : 2;
                execute(&j);
                for (int i = 0; i < N; ++i) {
                    int k = i + m - 1;
                    if (!(hypot(y[i].r + xi[k], y[i].i - xr[k]) < 0.0002))
                        return 3;
                }
            }
        }
    }
    puts("PASS: persistent workers, FFT plan reuse and OLA boundaries");
    return 0;
}

int main(void) {
    NcePool pool;
    NceFftWorkspace workspace = {0};
    if (!nce_pool_init(&pool, 8))
        return 4;
    int result = check_pool(&pool, &workspace);
    nce_pool_destroy(&pool);
    nce_fft_destroy(&workspace);
    // Global FFTW cleanup must follow worker shutdown and plan destruction.
    fftwf_cleanup();
    return result;
}
