#ifndef NCE_REPORT_H
#define NCE_REPORT_H

/* Shared by the C11 and C++ CLIs. No JSON I/O in the timed region. */
#include <fftw3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/utsname.h>
#include <unistd.h>
#endif

#ifndef NCE_GIT_COMMIT
#define NCE_GIT_COMMIT ""
#endif
#ifndef NCE_BUILD_OPTIONS
#define NCE_BUILD_OPTIONS ""
#endif
#define NCE_STR_(x) #x
#define NCE_STR(x) NCE_STR_(x)

typedef struct {
    FILE *out;
    int samples;
    int rows;
} NceReport;

/* System strings may come from non-UTF-8 locales. Emit portable ASCII. */
static void nce_json_text(FILE *out, const char *s) {
    if (!s || !*s) {
        fputs("null", out);
        return;
    }
    fputc('"', out);
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c == '"' || c == '\\')
            fputc('\\', out);
        fputc(c >= 32 && c < 127 ? c : '?', out);
    }
    fputc('"', out);
}

static void nce_system_info(FILE *out) {
    const char *cpu = NULL, *kernel = NULL;
    unsigned long long ram = 0;
    long cpus = 0;
#ifdef _WIN32
    const char *os = "windows";
    cpu = getenv("PROCESSOR_IDENTIFIER");
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    cpus = (long)si.dwNumberOfProcessors;
    MEMORYSTATUSEX stats;
    stats.dwLength = sizeof(stats);
    if (GlobalMemoryStatusEx(&stats))
        ram = stats.ullTotalPhys;
#else
    struct utsname info;
    if (uname(&info) == 0)
        kernel = info.release;
    cpus = sysconf(_SC_NPROCESSORS_ONLN);
#ifdef _SC_PHYS_PAGES
    long pages = sysconf(_SC_PHYS_PAGES), size = sysconf(_SC_PAGESIZE);
    if (pages > 0 && size > 0)
        ram = (unsigned long long)pages * (unsigned long long)size;
#endif
#if defined(__ANDROID__)
    const char *os = "android";
#elif defined(__APPLE__)
    const char *os = "macos";
#elif defined(__linux__)
    const char *os = "linux";
#else
    const char *os = "other";
#endif
#ifdef __linux__
    char line[512];
    FILE *f = fopen("/proc/cpuinfo", "r");
    if (f) {
        while (fgets(line, sizeof(line), f)) {
            char *value = strchr(line, ':');
            if (value && (!strncmp(line, "model name", 10) || !strncmp(line, "Hardware", 8))) {
                value++;
                value += strspn(value, " \t");
                value[strcspn(value, "\r\n")] = 0;
                cpu = value;
                break;
            }
        }
        fclose(f);
    }
#endif
#endif
#if defined(__x86_64__) || defined(_M_X64)
    const char *arch = "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
    const char *arch = "aarch64";
#elif defined(__arm__) || defined(_M_ARM)
    const char *arch = "arm";
#else
    const char *arch = "other";
#endif
    fprintf(out, "\"system\":{\"os\":\"%s\",\"arch\":\"%s\",\"kernel\":", os, arch);
    nce_json_text(out, kernel);
    fputs(",\"cpu_model\":", out);
    nce_json_text(out, cpu);
    fputs(",\"logical_cpus\":", out);
    if (cpus > 0) fprintf(out, "%ld", cpus);
    else fputs("null", out);
    fputs(",\"memory_bytes\":", out);
    if (ram) fprintf(out, "%llu", ram);
    else fputs("null", out);
    fputs("},\n", out);
    printf("System: %s %s | CPU: %s | logical CPUs: %ld | RAM MiB: %llu\n",
           os, arch, cpu ? cpu : "unknown", cpus, ram / 1048576);
}

static int nce_report_open(NceReport *report, const char *language, const char *backend,
                           int samples, int limit) {
    FILE *out = fopen("benchmark.json", "w");
    if (!out) {
        perror("benchmark.json");
        return 0;
    }
    report->out = out;
    report->samples = samples;
    report->rows = 0;
    fprintf(out, "{\n\"schema_version\":\"1.0\",\"engine_version\":\"0.2.0\","
                 "\"implementation\":\"%s\",\"timestamp_unix_s\":%lld,\n"
                 "\"samples\":%d,\"precision\":\"FP32\",\"cpu_backend\":\"%s\","
                 "\"thread_limit\":%d,\"warmups\":1,\n",
            language, (long long)time(NULL), samples, backend, limit);
    nce_system_info(out);
    fputs("\"build\":{\"git_commit\":", out);
    nce_json_text(out, NCE_GIT_COMMIT);
    fputs(",\"compiler\":", out);
#if defined(__clang__)
    nce_json_text(out, "Clang " __clang_version__);
#elif defined(_MSC_VER)
    nce_json_text(out, "MSVC " NCE_STR(_MSC_FULL_VER));
#elif defined(__GNUC__)
    nce_json_text(out, "GCC " __VERSION__);
#else
    fputs("null", out);
#endif
    fputs(",\"options\":", out);
    nce_json_text(out, NCE_BUILD_OPTIONS);
    fputs(",\"fftw_version\":", out);
#ifdef _WIN32
    /* DLL builds cannot portably import FFTW's data symbol. */
    fputs("null", out);
#else
    nce_json_text(out, fftwf_version);
#endif
    fputs("},\n\"measurements\":[\n", out);
    return 1;
}

/* The inclusive quartiles of three sorted samples give IQR = (hi - lo) / 2. */
static double nce_report_row(NceReport *report, int taps, const char *method, int fft,
                             int threads, const long long ns[3], double error) {
    long long lo = ns[0], hi = ns[0];
    for (int i = 1; i < 3; ++i) {
        if (ns[i] < lo) lo = ns[i];
        if (ns[i] > hi) hi = ns[i];
    }
    if (lo <= 0) {
        fputs("Timer resolution too low to measure this configuration\n", stderr);
        return -1;
    }
    long long mid = ns[0] + ns[1] + ns[2] - lo - hi;
    double best = report->samples * 1000.0 / lo;
    FILE *out = report->out;
    if (report->rows++) fputs(",\n", out);
    fprintf(out, "{\"taps\":%d,\"method\":\"%s\",\"fft\":%d,\"threads\":%d,"
                 "\"duration_ns\":[%lld,%lld,%lld],\"best_ns\":%lld,\"median_ns\":%lld,"
                 "\"iqr_ns\":%.1f,\"best_msps\":%.17g,\"median_msps\":%.17g,"
                 "\"max_abs_error\":",
            taps, method, fft, threads, ns[0], ns[1], ns[2], lo, mid,
            (hi - lo) / 2.0, best, report->samples * 1000.0 / mid);
    if (error >= 0) fprintf(out, "%.17g", error);
    else fputs("null", out);
    fprintf(out, ",\"passed\":%s}", error >= 0 && error < 0.0002 ? "true" : "false");
    return best;
}

static int nce_report_close(NceReport *report) {
    FILE *out = report->out;
    fputs("\n]}\n", out);
    int failed = ferror(out);
    if (fclose(out) || failed) {
        fputs("Failed to write benchmark.json\n", stderr);
        return 0;
    }
    return 1;
}
#endif
