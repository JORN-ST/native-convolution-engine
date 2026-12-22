#ifndef NCE_FFT_WORKSPACE_H
#define NCE_FFT_WORKSPACE_H

#include <fftw3.h>
#include "affinity.h"
#ifdef __cplusplus
#include "cpu_dispatch.hpp"
#else
#include "cpu_dispatch.h"
#endif

enum { NCE_FFT_MIN = 256, NCE_FFT_SIZES = 6, NCE_FFT_MAX = 8192 };

typedef struct {
    fftwf_complex *data;
    fftwf_complex *edge;
    fftwf_plan forward[NCE_FFT_SIZES], inverse[NCE_FFT_SIZES];
} NceFftLane;

// Zero-initialize once per sweep. Only the producer creates or destroys plans.
// All sizes for one lane share the same aligned buffer and run sequentially.
typedef struct {
    NceFftLane lane[NCE_MAX_THREADS];
    IQ spectrum[NCE_FFT_MAX];
} NceFftWorkspace;

typedef struct {
    NceFftWorkspace *workspace;
    int n, m, p, slot, hop;
} NceFft;

static inline void nce_fft_destroy(NceFftWorkspace *ws) {
    for (int i = 0; i < NCE_MAX_THREADS; ++i) {
        NceFftLane *l = &ws->lane[i];
        if (!l->data)
            continue;
        for (int k = 0; k < NCE_FFT_SIZES; ++k) {
            if (l->forward[k])
                fftwf_destroy_plan(l->forward[k]);
            if (l->inverse[k])
                fftwf_destroy_plan(l->inverse[k]);
        }
        fftwf_free(l->data);
        fftwf_free(l->edge);
    }
}

static inline void nce_fft_prepare(NceFft *f, NceFftWorkspace *ws, const IQ *h, int n,
                                   int m, int p, int width) {
    int k = 0;
    while (k < NCE_FFT_SIZES && (NCE_FFT_MIN << k) != p)
        ++k;
    // p >= 2*m guarantees that inter-lane OLA overlaps are disjoint.
    if (k == NCE_FFT_SIZES || m < 1 || m > p / 2 || width < 1 || width > NCE_MAX_THREADS)
        abort();
    f->workspace = ws;
    f->slot = k;
    f->p = p;
    f->m = m;
    f->n = n;
    f->hop = p - m + 1;
    for (int id = 0; id < width; ++id) {
        NceFftLane *l = &ws->lane[id];
        if (!l->data) {
            l->data = fftwf_alloc_complex(NCE_FFT_MAX);
            if (id > 0)
                l->edge = fftwf_alloc_complex(NCE_FFT_MAX / 2);
            if (!l->data || (id > 0 && !l->edge))
                abort();
        }
        if (!l->forward[k]) {
            l->forward[k] = fftwf_plan_dft_1d(p, l->data, l->data, FFTW_FORWARD, FFTW_ESTIMATE);
            l->inverse[k] = fftwf_plan_dft_1d(p, l->data, l->data, FFTW_BACKWARD, FFTW_ESTIMATE);
            if (!l->forward[k] || !l->inverse[k])
                abort();
        }
    }
    // Plans survive filter changes. The spectrum must be refreshed every time.
    NceFftLane *first = &ws->lane[0];
    memset(first->data, 0, p * sizeof(*first->data));
    for (int i = 0; i < m; ++i) {
        first->data[i][0] = h[m - 1 - i].r;
        first->data[i][1] = h[m - 1 - i].i;
    }
    fftwf_execute(first->forward[k]);
    for (int i = 0; i < p; ++i) {
        ws->spectrum[i].r = first->data[i][0];
        ws->spectrum[i].i = first->data[i][1];
    }
}

static inline int nce_fft_blocks(const NceFft *f, int add) {
    return (f->n + (add ? f->m - 1 : 0) + f->hop - 1) / f->hop;
}

// With forward-window FIR indexing, the first m-1 values reach into the
// preceding block. Stage only the first such prefix from each nonzero lane.
static inline void nce_fft_lane(const NceFft *f, const float *xr, const float *xi, IQ *y,
                                int add, int id, int active) {
    NceFftLane *l = &f->workspace->lane[id];
    fftwf_complex *a = l->data;
    const IQ *h = f->workspace->spectrum;
    const int blocks = nce_fft_blocks(f, add);
    // Give the caller the extra OLS block while helpers wake up.
    const int bias = add ? 0 : active - 1;
    const int lo = (id * blocks + bias) / active;
    const int hi = ((id + 1) * blocks + bias) / active;
    const int p = f->p, left = f->m - 1, hop = f->hop;
    const float scale = 1.0f / p;
    for (int block = lo; block < hi; ++block) {
        const int pos = block * hop;
        int count = add ? hop : p;
        if (count > f->n + left - pos)
            count = f->n + left - pos;
        for (int j = 0; j < count; ++j) {
            a[j][0] = xr[pos + j];
            a[j][1] = xi[pos + j];
        }
        if (count < p)
            memset(a + count, 0, (p - count) * sizeof(*a));
        fftwf_execute(l->forward[f->slot]);
        for (int j = 0; j < p; ++j) {
            float r = a[j][0], i = a[j][1];
            a[j][0] = r * h[j].r - i * h[j].i;
            a[j][1] = r * h[j].i + i * h[j].r;
        }
        fftwf_execute(l->inverse[f->slot]);
        if (add && block > 0) {
            if (block == lo) {
                for (int j = 0; j < left; ++j) {
                    l->edge[j][0] = a[j][0] * scale;
                    l->edge[j][1] = a[j][1] * scale;
                }
            } else {
                for (int j = 0; j < left && pos - left + j < f->n; ++j) {
                    y[pos - left + j].r += a[j][0] * scale;
                    y[pos - left + j].i += a[j][1] * scale;
                }
            }
        }
        // Every output sample has one owner. A later block only adds its prefix.
        int valid = f->n - pos;
        if (valid > hop)
            valid = hop;
        for (int j = 0; j < valid; ++j) {
            y[pos + j].r = a[j + left][0] * scale;
            y[pos + j].i = a[j + left][1] * scale;
        }
    }
}

// Second phase after the dispatch barrier. Split the disjoint boundary samples
// over all lanes, including the producer. No full-size private output copies.
static inline void nce_fft_reduce(const NceFft *f, IQ *y, int id, int active) {
    const int blocks = nce_fft_blocks(f, 1), left = f->m - 1;
    const int lo = id * left / active, hi = (id + 1) * left / active;
    for (int owner = 1; owner < active; ++owner) {
        int start = (owner * blocks / active) * f->hop - left;
        fftwf_complex *edge = f->workspace->lane[owner].edge;
        for (int j = lo; j < hi && start + j < f->n; ++j) {
            y[start + j].r += edge[j][0];
            y[start + j].i += edge[j][1];
        }
    }
}
#endif
