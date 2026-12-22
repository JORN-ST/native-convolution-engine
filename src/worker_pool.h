#ifndef NCE_WORKER_POOL_H
#define NCE_WORKER_POOL_H

#include "affinity.h"
#include <pthread.h>

typedef void (*NceTask)(void *, int);
typedef struct NcePool NcePool;
typedef struct {
    NcePool *pool;
    int id, ready;
    pthread_t thread;
    pthread_cond_t wake;
} NceHelper;

struct NcePool {
    pthread_mutex_t mutex;
    pthread_cond_t done;
    NceHelper lane[NCE_MAX_THREADS];
    NcePlacement placement;
    int width, pending, stopping, pinned;
    NceTask task;
    void *context;
};

static inline void *nce_worker(void *arg) {
    NceHelper *h = arg;
    NcePool *p = h->pool;
    nce_pin(&p->placement, h->id);
    pthread_mutex_lock(&p->mutex);
    for (;;) {
        while (!p->stopping && !h->ready)
            pthread_cond_wait(&h->wake, &p->mutex);
        if (p->stopping)
            break;
        h->ready = 0;
        NceTask task = p->task;
        void *context = p->context;
        pthread_mutex_unlock(&p->mutex);
        task(context, h->id);
        pthread_mutex_lock(&p->mutex);
        if (--p->pending == 0)
            pthread_cond_signal(&p->done);
    }
    pthread_mutex_unlock(&p->mutex);
    return NULL;
}

static inline void nce_pool_destroy(NcePool *p) {
    pthread_mutex_lock(&p->mutex);
    p->stopping = 1;
    for (int id = 1; id < p->width; ++id)
        pthread_cond_signal(&p->lane[id].wake);
    pthread_mutex_unlock(&p->mutex);
    for (int id = 1; id < p->width; ++id) {
        pthread_join(p->lane[id].thread, NULL);
        pthread_cond_destroy(&p->lane[id].wake);
    }
    pthread_cond_destroy(&p->done);
    pthread_mutex_destroy(&p->mutex);
    if (p->pinned)
        nce_restore(&p->placement);
}

static inline int nce_pool_init(NcePool *p, int width) {
    if (width < 1 || width > NCE_MAX_THREADS || pthread_mutex_init(&p->mutex, NULL))
        return 0;
    if (pthread_cond_init(&p->done, NULL)) {
        pthread_mutex_destroy(&p->mutex);
        return 0;
    }
    p->width = 1;
    p->pending = p->stopping = p->pinned = 0;
    nce_place_init(&p->placement, width);
    for (int id = 1; id < width; ++id) {
        NceHelper *h = &p->lane[id];
        h->pool = p;
        h->id = id;
        h->ready = 0;
        if (pthread_cond_init(&h->wake, NULL)) {
            nce_pool_destroy(p);
            return 0;
        }
        if (pthread_create(&h->thread, NULL, nce_worker, h)) {
            pthread_cond_destroy(&h->wake);
            nce_pool_destroy(p);
            return 0;
        }
        ++p->width;
    }
    p->pinned = nce_pin(&p->placement, 0);
    return 1;
}

// A single producer dispatches non-recursive callbacks. The completion barrier
// keeps caller-owned arguments and buffers live until all helpers have finished.
static inline void nce_pool_run(NcePool *p, int active, NceTask task, void *context) {
    if (active == 1) {
        task(context, 0);
        return;
    }
    if (active < 1 || active > p->width)
        abort();
    pthread_mutex_lock(&p->mutex);
    p->task = task;
    p->context = context;
    p->pending = active - 1;
    for (int id = 1; id < active; ++id) {
        p->lane[id].ready = 1;
        pthread_cond_signal(&p->lane[id].wake);
    }
    pthread_mutex_unlock(&p->mutex);
    task(context, 0);
    pthread_mutex_lock(&p->mutex);
    while (p->pending)
        pthread_cond_wait(&p->done, &p->mutex);
    p->context = NULL;
    pthread_mutex_unlock(&p->mutex);
}
#endif
