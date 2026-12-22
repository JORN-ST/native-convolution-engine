# Native Convolution Engine — ISO C11
Pure C implementation of the complex IQ benchmark using FFTW single precision, POSIX threads, register-blocked SSE2/AVX2-FMA/NEON (runtime selection), scalar fallback, overlap-add, overlap-save and a double-precision reference. Same fixed-size workload and autotuning sweep as main. Linux/macOS supported; native Windows MSVC not yet supported because this port uses POSIX threads and clock_gettime. No C++ dependency.
Build with CMake and run CTest using the default compiler flags for a portable executable.
Historical Windows measurements in benchmarks/ are from the C++ version, not this port. GPL-3.0-only.

## Latest update — 22 December 2026

### Persistent workers and FFT workspaces

The calling thread takes part in each operation. The benchmark starts the other workers once, before the sweep, and joins them at shutdown. A limit of 4 uses the caller and 3 helpers for every filter, FFT size and repetition. A limit of 1 starts no helpers. For intermediate limits the pool uses the largest power of two within the limit. Inactive workers sleep on condition variables.

On Linux, `NCE_AFFINITY=auto` (default) places the first workers on distinct physical cores within the inherited CPU mask before using SMT siblings. The pool leaves placement to the scheduler if the topology is unavailable or the mask is too small. Pinning is best effort. Set `NCE_AFFINITY=off` to leave placement to the OS. Other platforms, including Android, use the OS scheduler.

Each worker reuses an aligned FFT buffer and caches its forward and inverse FFTW plans by length. The producer refreshes the filter spectrum before each configuration. Overlap-add writes directly to disjoint output ranges. A second parallel phase combines just the boundary samples after all workers finish. The sweep requires an FFT length at least twice the tap count.

The `numerical_pool_reuse` test checks thread-local counters over 2,048 dispatches with changing widths, cached plans, partial blocks, and repeated OLA/OLS runs. To check OS thread creation independently on Linux, run the following from the build directory.

```sh
strace -f -c -e clone,clone3 ./native_convolution 4
NCE_AFFINITY=off ./native_convolution 4
```

Count successful thread creations only. The reported method timings include dispatch, synchronization and any overlap reduction. Pool startup, FFT planning and shutdown are outside the timed iterations. Earlier reports measured the old per-call thread lifecycle.

### CI coverage

Four additional workflows are configured: Performance Regression, CPU Compatibility, CodeQL and Android NDK CI. See the [cross-branch overview](https://github.com/JORN-ST/native-convolution-engine/tree/main#latest-update--22-december-2026) and [extended CI](#extended-ci--22-december-2026).

[![Performance Regression](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/performance-regression.yml/badge.svg?branch=c11)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/performance-regression.yml)
[![CPU Compatibility](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/cpu-compatibility.yml/badge.svg?branch=c11)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/cpu-compatibility.yml)
[![CodeQL](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/codeql.yml/badge.svg?branch=c11)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/codeql.yml)
[![Android NDK CI](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/android-ndk.yml/badge.svg?branch=c11)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/android-ndk.yml)

### Verified CI and benchmark reports — 22 December 2026

On [`6ffb9dd`](https://github.com/JORN-ST/native-convolution-engine/commit/6ffb9dd2817b132e3d3ca61e8e66bc278925875d), all five workflows passed: [CI](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231734), [Performance Regression](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231742), [CPU Compatibility](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231794), [CodeQL](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231900), [Android NDK CI](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231807). The macOS 26 ARM64 / Clang build passed all three CTest cases. Earlier macOS 15 attempts did not obtain a runner.

See the [cross-branch CI report](https://github.com/JORN-ST/native-convolution-engine/blob/main/benchmarks/ci-validation-2026-12-22.md), [Android emulator benchmark (360 checks)](https://github.com/JORN-ST/native-convolution-engine/blob/main/benchmarks/android-ndk-2026-12-22.md) and [cloud benchmark](https://github.com/JORN-ST/native-convolution-engine/blob/main/benchmarks/cloud-2026-12-21.md). Android ARM builds are not physical-phone benchmark results.

### Runtime CPU dispatch — 21 December 2026

Runtime dispatch is implemented on this branch and the implementation commit passed [GitHub Actions](https://github.com/JORN-ST/native-convolution-engine/actions/runs/50909138775). See the [main project](https://github.com/JORN-ST/native-convolution-engine/tree/main#latest-update--22-december-2026) for the cross-branch status and [CHANGELOG.md](CHANGELOG.md) for the complete history.

## Runtime CPU dispatch

The default build automatically selects AVX2+FMA on compatible x86-64 CPUs (including OS AVX register-state support), SSE2 on other x86-64 CPUs, NEON on AArch64 application targets, or scalar C on other architectures. The optional AVX2/FMA translation unit is built separately; the baseline dispatcher does not require AVX2. Scalar code may still be auto-vectorized using the target ABI baseline.

`-DNCE_AVX2=OFF` excludes the AVX2 kernel; the default is ON on x86-64. Keep default ISA flags for portable binaries. `-DNCE_NATIVE=ON` or custom global ISA flags can make a binary host-specific.

Override automatic selection with `NCE_CPU_BACKEND=auto|scalar|sse2|avx2|neon`. Unsupported or unknown forced backends exit with status 2.

```sh
NCE_CPU_BACKEND=auto ./build/native_convolution 4
NCE_CPU_BACKEND=scalar ./build/native_convolution 4
NCE_CPU_BACKEND=sse2 ./build/native_convolution 4  # x86-64
```

The startup log and `profile.csv` include the selected direct FIR backend. FFTW retains its own internal CPU dispatch. CTest validates numerical results, available backends, range boundaries, tails and invalid selections. ISA priority is not a measured speed ranking.

## Extended CI — 22 December 2026

All three language variants include the following GitHub Actions workflows in addition to their existing platform build and test matrix. The workflow badges and Actions pages report live status; adding a workflow does not itself establish a passing result.

| Workflow | Automated checks |
|---|---|
| [Performance Regression](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/performance-regression.yml) | Same-runner baseline versus candidate benchmark, automatic and forced scalar CPU backends, CSV reports and regression check |
| [CPU Compatibility](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/cpu-compatibility.yml) | QEMU legacy x86-64 CPU models (qemu64 and Nehalem), native AVX2/FMA and AVX2-disabled x86-64 builds, native ARM64 NEON |
| [CodeQL](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/codeql.yml) | Manual C/C++ CMake build with CodeQL security-extended queries; push and pull request scans, manual runs and weekly default-branch scan |
| [Android NDK CI](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/android-ndk.yml) | Android NDK cross-builds for ARM64, ARMv7 and x86-64; execution of native tests on an x86-64 Android 14 emulator |

#### Performance regression methodology

- Build the reference and candidate on the same Linux runner with Release mode, optional AVX2 enabled and host-specific optimization disabled. For a pull request, the reference is its base commit; for a push, it is the previous branch tip; manual runs use the candidate's parent commit.
- Pin execution to one available logical CPU, use one benchmark worker and alternate the baseline/candidate order across five paired repetitions. Auto and scalar backends run in separate matrix jobs.
- Parse each successful numerical configuration (tap count, method, FFT length and thread count). Require matching configurations and a consistent selected backend. Preserve raw logs, CPU/compiler metadata, commit SHAs and per-configuration median throughput in artifacts.
- Group results by tap count and algorithm. The job fails if the median paired throughput ratio for a group is below 0.75 in at least four of five repetitions (a repeatable slowdown greater than 25%). The Actions summary reports group changes and slow repetitions.

Hosted runners may still exhibit noise, and group medians can hide isolated configuration regressions. Use the individual CSV rows and repeat on fixed hardware before attributing changes to the code. This is not a cross-runner or cross-language speed ranking.

#### CPU compatibility and security analysis

The legacy QEMU jobs check SSE2 fallback and the rejection of a forced AVX2 request (exit status 2) using the same AVX2-capable binary. Native x86-64 jobs require AVX2/FMA, exercise supported dispatch paths and check the AVX2-disabled build. Native ARM64 jobs check NEON and scalar execution, and reject AVX2 requests. CodeQL analyses the compiled project using its standard and extended security queries; its findings do not constitute a security certification.

#### Android NDK builds and testing

The Android workflow uses NDK r27c (27.2.12479018), Clang and CMake/Ninja with API 24 as the minimum platform. It cross-compiles FFTW 3.3.10 in single precision as a static library from a SHA-256-verified source archive.

| Android ABI | Direct FIR backend | Validation in Android CI |
|---|---|---|
| arm64-v8a | NEON, scalar | Cross-build and ELF machine check |
| armeabi-v7a | Scalar (no dedicated ARMv7 NEON kernel) | Cross-build and ELF machine check |
| x86_64 | SSE2, optional AVX2/FMA, scalar | Cross-build, ELF machine check, and runtime checks on an API 34 emulator |

The emulator runs dispatch checks, the numerical test executable when present (C++ variants), benchmark smoke tests with automatic and scalar selection, and invalid/unsupported backend checks. Successful jobs upload ABI-specific Android ELF executables and ELF headers; x86-64 additionally uploads test logs and benchmark CSV files. These are command-line executables, not APKs. Physical ARM Android execution is not yet part of CI; cross-building does not prove runtime correctness or performance on an Android phone. The C11 variant uses its dispatch and self-verifying benchmark tests rather than the separate C++ numerical test binary.

See [CHANGELOG.md](CHANGELOG.md) for the repository history.
