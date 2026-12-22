#ifndef NCE_AFFINITY_H
#define NCE_AFFINITY_H

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

enum { NCE_MAX_THREADS = 64 };

// The sweep uses powers of two, even when the command-line limit is odd.
static inline int nce_sweep_width(int limit) {
    int width = 1;
    while (width <= limit / 2)
        width *= 2;
    return width;
}

#if defined(__linux__) && !defined(__ANDROID__)
#include <sched.h>
#endif

#if defined(__linux__) && !defined(__ANDROID__) && defined(CPU_SETSIZE)
typedef struct {
    cpu_set_t original;
    int cpu[NCE_MAX_THREADS];
    int enabled;
} NcePlacement;

static inline int nce_topology_id(int cpu, const char *name) {
    char path[128];
    snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/topology/%s", cpu, name);
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    int id;
    int ok = fscanf(f, "%d", &id);
    fclose(f);
    return ok == 1 ? id : -1;
}

// Respect inherited affinity. Use one logical CPU per physical core before SMT siblings.
static inline void nce_place_init(NcePlacement *p, int width) {
    const char *policy = getenv("NCE_AFFINITY");
    p->enabled = 0;
    if (width <= 1 || (policy && strcmp(policy, "auto") != 0) ||
        sched_getaffinity(0, sizeof(p->original), &p->original) != 0)
        return;
    int packages[NCE_MAX_THREADS], cores[NCE_MAX_THREADS], siblings[NCE_MAX_THREADS];
    int distinct = 0, extra = 0;
    for (int cpu = 0; cpu < CPU_SETSIZE && distinct < width; ++cpu) {
        if (!CPU_ISSET(cpu, &p->original))
            continue;
        int pkg = nce_topology_id(cpu, "physical_package_id");
        int core = nce_topology_id(cpu, "core_id");
        if (pkg < 0 || core < 0)
            return;
        int i = 0;
        while (i < distinct && (packages[i] != pkg || cores[i] != core))
            ++i;
        if (i == distinct) {
            packages[i] = pkg;
            cores[i] = core;
            p->cpu[distinct++] = cpu;
        } else if (extra < width) {
            siblings[extra++] = cpu;
        }
    }
    if (distinct + extra < width)
        return;
    for (int i = distinct; i < width; ++i)
        p->cpu[i] = siblings[i - distinct];
    p->enabled = 1;
}

static inline int nce_pin(const NcePlacement *p, int id) {
    if (!p->enabled)
        return 0;
    cpu_set_t one;
    CPU_ZERO(&one);
    CPU_SET(p->cpu[id], &one);
    return sched_setaffinity(0, sizeof(one), &one) == 0;
}

static inline void nce_restore(const NcePlacement *p) {
    if (sched_setaffinity(0, sizeof(p->original), &p->original) != 0)
        perror("restore CPU affinity");
}
#else
typedef struct { int enabled; } NcePlacement;
static inline void nce_place_init(NcePlacement *p, int width) {
    (void)width;
    p->enabled = 0;
}
static inline int nce_pin(const NcePlacement *p, int id) {
    (void)p;
    (void)id;
    return 0;
}
static inline void nce_restore(const NcePlacement *p) { (void)p; }
#endif
#endif
