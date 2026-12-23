# Native Convolution Engine 0.2

**[0.2 Alpha 1](https://github.com/JORN-ST/native-convolution-engine/releases/tag/v0.2-alpha.1)** · C++20 binaries and source for testing. [Rust release](https://github.com/JORN-ST/native-convolution-engine/releases/tag/rust-v0.2-alpha.1) · [Running the packages](release/USAGE.md). Both editions link FFTW statically.

[![CI](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/ci.yml)
[![Performance Regression](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/performance-regression.yml/badge.svg?branch=main)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/performance-regression.yml)
[![CPU Compatibility](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/cpu-compatibility.yml/badge.svg?branch=main)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/cpu-compatibility.yml)
[![CodeQL](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/codeql.yml/badge.svg?branch=main)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/codeql.yml)
[![Android NDK CI](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/android-ndk.yml/badge.svg?branch=main)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/android-ndk.yml)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue)](CMakeLists.txt)

**Cross-platform C++20 benchmark engine for high-throughput complex-IQ FIR filtering and FFT-based convolution.**

An experimental DSP and HPC project exploring register-blocked CPU SIMD, FFT algorithms, multithreading and empirical autotuning with numerical verification.

[Development roadmap for 0.3–0.6](#roadmap-after-02)

## Benchmark output in development builds

Build this branch to get [`benchmark.json` 1.0](docs/benchmark-json.md) alongside `profile.csv`. The published 0.2 Alpha 1 packages predate this change. Each JSON report includes system and compiler information, all three timings per configuration, median, interquartile range, throughput and numerical validation. Run `python3 tests/check_report.py PATH_TO_RESULTS` to verify the report against the CSV. [JSON Schema](docs/benchmark.schema.json)

## Implementations

| Branch | Language | Build |
| --- | --- | --- |
| [`main`](https://github.com/JORN-ST/native-convolution-engine/tree/main) | C++20 | CMake |
| [`c11`](https://github.com/JORN-ST/native-convolution-engine/tree/c11) | C11 | CMake |
| [`cpp11`](https://github.com/JORN-ST/native-convolution-engine/tree/cpp11) | C++11 | CMake |
| [`rust`](https://github.com/JORN-ST/native-convolution-engine/tree/rust) | Rust 1.85+ | Cargo and FFTW |

## Choosing a package and validating performance

Start with the [C++20 release](https://github.com/JORN-ST/native-convolution-engine/releases/tag/v0.2-alpha.1) for the reference benchmark or the [Rust release](https://github.com/JORN-ST/native-convolution-engine/releases/tag/rust-v0.2-alpha.1) to compare implementations. Both use a static single-precision FFTW library. The executables still use operating system libraries.

1. Match the archive to the OS and userland architecture. On Android, run `getprop ro.product.cpu.abilist` and check `getconf LONG_BIT` in Termux. For a 32-bit ARM environment use **android-armv7** (scalar FIR). For 64-bit ARM use **android-arm64** (NEON). Extract inside the Termux home directory. Linux and Android executables are not interchangeable.
2. Compare the download against the same release's **SHA256SUMS.txt**. Use `sha256sum FILE` or `Get-FileHash FILE -Algorithm SHA256`. Extract into a writable directory.
3. Run **verify** first, then **run** with automatic dispatch. The first output lines identify the selected kernel. Use **benchmark_all** to compare supported kernels and **benchmark_threads** to sweep worker counts. See the [launcher guide](release/USAGE.md).
4. Use physical hardware for performance comparisons. Keep the CPU, power mode, background load and thread limit fixed. Warm up once, alternate the two implementations over at least five measured runs and report median throughput and spread. Compare identical tap counts, algorithms, FFT lengths and thread counts from output.log. Each profile.csv contains the winners, which can differ between runs.

The CI checks establish build and numerical compatibility on desktop runners. Android ARM packages are cross-built and inspected. Validate on a device before drawing conclusions about throughput, thermal throttling or battery impact.

### Alpha 1 validation

[GitHub Actions build and package logs](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51382096191) cover Windows x64, Linux x64 and Linux ARM64 execution plus Android cross-builds. The published Windows and Linux x64 archives were also downloaded, checked against their SHA-256 manifests and tested on physical hardware.

| Host | Auto-selected FIR | C++20 | Rust |
| --- | --- | --- | --- |
| Linux x64, Intel Core i5 M 580 | SSE2 | 120/120 | 120/120 |
| Windows x64, Intel Core i7-8565U | AVX2/FMA | 120/120 | 120/120 |

Counts refer to numerical checks in one sweep with a four-thread limit, after a separate single-thread verification. These are compatibility checks. The attached Benchmark-Report.pdf covers earlier C/C++ QEMU measurements only.

## Engineering update — 22 December 2026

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

**Persistent workers · 22 December 2026.** The 13 Linux and Windows builds passed all 62 CTest executions, including `numerical_pool_reuse` in every build. GitHub marked the three platform workflows as failed. Each macOS job was cancelled before it received a runner, leaving macOS unverified for the commits below.

| Branch | Commit | Platform CI | CTest on Linux and Windows | macOS |
| --- | --- | --- | --- | --- |
| `main` | [`d37ba1e`](https://github.com/JORN-ST/native-convolution-engine/commit/d37ba1e01e99084c0bc83fc53bb9928cb321fc8c) | [#61 · failed](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091) | 25/25 | [Cancelled](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091/job/157850839355) |
| `cpp11` | [`e3eb3e6`](https://github.com/JORN-ST/native-convolution-engine/commit/e3eb3e6096dd7d45099f8e8a678c436ca16526e1) | [#59 · failed](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174567) | 25/25 | [Cancelled](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174567/job/157747344693) |
| `c11` | [`a6b0b6b`](https://github.com/JORN-ST/native-convolution-engine/commit/a6b0b6ba5d4d7a881f99981faf630ef644606324) | [#60 · failed](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179157) | 12/12 (Linux only) | [Cancelled](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179157/job/157747358449) |

Performance Regression, CPU Compatibility, CodeQL and Android NDK CI passed on all three branches. In total, **12 of 15 workflows passed**. The [CI report](benchmarks/ci-validation-2026-12-22.md) links to the runs and preserves the earlier results. The [72 single-thread comparisons](benchmarks/ci-performance-2026-12-22.csv) cover the automatic and scalar backends. See [extended CI](#extended-ci--22-december-2026) for the test protocol and [GitHub Actions](https://github.com/JORN-ST/native-convolution-engine/actions) for current results.

Earlier measurements cover [Android emulation](benchmarks/android-ndk-2026-12-22.md) and [Linux cloud runners](benchmarks/cloud-2026-12-21.md). Both predate the worker pool.

### Runtime CPU dispatch — 21 December 2026

**Runtime CPU dispatch is now available in all three language variants.** A default build automatically selects a supported direct FIR backend (AVX2/FMA, SSE2, NEON or scalar), with optional manual selection and backend reporting. The implementation commits passed GitHub Actions:

| Branch | Standard | Implementation | CI |
|---|---|---|---|
| [main](https://github.com/JORN-ST/native-convolution-engine/tree/main) | C++20 | [b0afd1c](https://github.com/JORN-ST/native-convolution-engine/commit/b0afd1ca842483c6aa37800e4a44490b83573552) | [Passed #19](https://github.com/JORN-ST/native-convolution-engine/actions/runs/50908304685) |
| [c11](https://github.com/JORN-ST/native-convolution-engine/tree/c11) | ISO C11 | [5b307ee](https://github.com/JORN-ST/native-convolution-engine/commit/5b307eeb50f8dcb440683063b1845abc699223ea) | [Passed #21](https://github.com/JORN-ST/native-convolution-engine/actions/runs/50909138775) |
| [cpp11](https://github.com/JORN-ST/native-convolution-engine/tree/cpp11) | C++11 | [1d07d15](https://github.com/JORN-ST/native-convolution-engine/commit/1d07d150c03f94b4f5c1dca26490c4ae9b7bad9d) | [Passed #20](https://github.com/JORN-ST/native-convolution-engine/actions/runs/50909134104) |

See [runtime CPU dispatch](#runtime-cpu-dispatch) and the [changelog](CHANGELOG.md) for details. Previously published throughput figures predate this change; no new speedup is claimed.

## Potential applications

| Domain | Example application |
|---|---|
| Software-defined radio (SDR) | Complex baseband and channel-select filtering |
| Telecommunications | Pulse shaping, matched filtering and interference rejection |
| Radar and sensing | Pulse compression and waveform processing with suitable filter coefficients |
| Audio DSP | Long impulse-response filtering and convolution reverb |
| Embedded systems | CPU-optimized filtering on ARM64 and x86-64 edge devices |
| Scientific computing and HPC | Direct versus FFT convolution and parallel scaling |
| AI/ML systems research | Studying one-dimensional convolution primitives and backend optimization |

These are potential integration scenarios, not validated end-to-end products. Real-time operation and neural-network integration are not implemented.

## Architecture and features

```mermaid
flowchart TD
    A["Complex IQ input + FIR coefficients"] --> B["Configuration sweep"]
    B --> C["Direct FIR: runtime scalar / SSE2 / AVX2-FMA / NEON"]
    B --> D["FFTW overlap-save"]
    B --> E["FFTW overlap-add"]
    C --> F["Double-precision reference comparison"]
    D --> F
    E --> F
    F --> G["Throughput and error measurements"]
    G --> H["Best configuration / profile.csv"]
    G --> J["All measurements / benchmark.json"]
```

| Component | Implementation |
|---|---|
| Direct FIR | Separate real and imaginary arrays, two SIMD vectors per register-blocked iteration |
| CPU dispatch | Baseline dispatcher selects a supported direct FIR kernel at runtime |
| FFT backend | Single-precision FFTW, precomputed filter spectrum and worker-local plans |
| Overlap-save | Overlapping input blocks with invalid output prefix discarded |
| Overlap-add | Disjoint output ranges and parallel reduction of boundary samples |
| Parallel execution | Persistent worker pool with a participating caller |
| Autotuning | Empirical sweep of algorithm, FFT size and thread count |
| Numerical verification | Double-precision accumulation reference, absolute complex error threshold of 0.0002 |

The benchmark uses a forward-window FIR convention: y[n] = sum over k of x[n+k] * h[k]. FFT implementations reverse coefficients to reproduce that convention. Complex multiplication does not implicitly conjugate the filter.

## Build and run

Requirements: CMake 3.20+, a C++20 compiler and FFTW3 single-precision development files.

### Linux

```sh
sudo apt-get install libfftw3-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/native_convolution 4
```

### macOS

```sh
brew install fftw
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/native_convolution 4
```

### Windows (Visual Studio and vcpkg)

Run from PowerShell with vcpkg installed and VCPKG_INSTALLATION_ROOT pointing to its root:

```powershell
vcpkg install fftw3:x64-windows
cmake -S . -B build -A x64 "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\native_convolution.exe 4
```

| CMake option | Purpose |
|---|---|
| BUILD_TESTING | Build CTest cases for worker reuse, dispatch, numerical accuracy, benchmark smoke and invalid backend selection (default ON) |
| NCE_AVX2 | Include isolated AVX2/FMA kernel on x86-64 (default ON); OFF excludes it |
| NCE_NATIVE | Host-specific optimization of benchmark executable with supported GNU/Clang frontend |

The benchmark accepts one argument: maximum thread count (1–64). It sweeps powers of two up to this limit. The direct FIR selects a supported CPU backend automatically at runtime.

### Runtime CPU dispatch

- x86-64: AVX2 + FMA when CPU and OS register-state support are present; otherwise SSE2.
- AArch64: NEON (Advanced SIMD, assumed as part of the application platform baseline).
- Other targets: portable scalar C++ kernel.
- The AVX2 kernel is compiled in an isolated translation unit with its own ISA flags. With default build flags, the baseline executable does not require AVX2.
- The scalar kernel is written without explicit SIMD intrinsics; compilers may still auto-vectorize it using the target ABI baseline.
- Set `NCE_CPU_BACKEND=auto|scalar|sse2|avx2|neon` to override selection. Unsupported or unknown forced backends fail with exit status 2; they are never executed.
- `NCE_NATIVE=ON` or custom global ISA flags can create nonportable binaries; do not use them when distributing to older CPUs.

For example, on Linux or macOS:

```sh
NCE_CPU_BACKEND=auto ./build/native_convolution 4
NCE_CPU_BACKEND=scalar ./build/native_convolution 4
NCE_CPU_BACKEND=sse2 ./build/native_convolution 4  # x86-64 only
```

On Windows PowerShell, use `$env:NCE_CPU_BACKEND = "auto"` before running the executable. The selected direct FIR backend appears in the startup log and the new `cpu_backend` column in `profile.csv`; FFTW chooses its own internal implementation. Automatic CPU selection prioritizes supported ISA, not a measured per-CPU speed ranking.

## Validation and continuous integration

Historical baseline: [CI run #2](https://github.com/JORN-ST/native-convolution-engine/actions/runs/48452992457) passed all 12 jobs on the tested revision.

| Coverage | Result |
|---|---|
| Linux x86-64 GCC and Clang | PASS |
| Linux ARM64 GCC | PASS |
| macOS ARM64 Apple Clang | PASS |
| Windows x64 MSVC and ClangCL | PASS |
| AddressSanitizer, UndefinedBehaviorSanitizer, ThreadSanitizer | PASS |
| Clang-Tidy, Cppcheck, Valgrind analysis job | PASS |
| SSE2 and AVX2 build benchmark jobs | PASS |

Numerical tests cover zero, impulse, deterministic random real and complex inputs; 1, 32, 127 and 512 taps; 1, 2 and 4 threads; and FFT lengths 1024 and 2048. Each case checks all available direct FIR backends, overlap-save and overlap-add against a reference. Separate dispatch range tests exercise unaligned starts, zero and short tails, boundary writes, automatic selection and rejection of unsupported backend requests. Passing tests establish correctness within this tested scope, not a proof of absence of defects.

### Extended CI — 22 December 2026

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

## Performance

### QEMU ARM and MIPS portability benchmark — 22 December 2026

**4,680/4,680 numerical configurations and 44/44 functional checks passed** across the C11, C++11 and C++20 implementations. Four separate MIPS bare-metal arithmetic/endianness checks also passed.

| QEMU target | Guest vCPUs | Numerical checks | Best median throughput (MSamples/s, 32 taps) |
| --- | ---: | ---: | ---: |
| ARMv7 Cortex-A15 | 4 | 1,080/1,080 | 3.39 |
| ARMv8 Cortex-A53 | 4 | 1,440/1,440 | 3.77 |
| MIPS32 little-endian 24Kf | 1 | 1,080/1,080 | 0.37 |
| MIPS64 little-endian MIPS64R2-generic | 1 | 1,080/1,080 | 0.37 |

[**Full PDF report (Polish)**](docs/benchmarks/NCE-QEMU-ARM-MIPS-raport.pdf) · [**Raw measurement archive (CSV, logs, methodology)**](docs/benchmarks/NCE-QEMU-ARM-MIPS-surowe-dane.zip)

The QEMU 11.2.0 TCG test ran on a single Intel Core i7-8565U Windows host. MIPS required the one-vCPU fallback; its 1/2/4 application-thread results do not represent four-core scaling. Big-endian MIPS received bare-metal smoke checks only. These are emulation measurements, not physical target throughput. The report names the tested source revisions; the later Rust port was not included.

### Android NDK benchmark — 22 December 2026

All 360 numerical checks passed on Android 14 x86-64 emulators. Direct SSE2 FIR won at 32 taps and FFT convolution won at all three longer filter lengths. Separate runners limit comparisons between implementations. See the [benchmark report](benchmarks/android-ndk-2026-12-22.md) and [full CSV](benchmarks/android-ndk-2026-12-22.csv).

### Cloud benchmark — 21 December 2026

On a shared AMD EPYC 9V74 Cloud VM (9 logical CPUs available, GCC 14.2, FFTW 3.3.10), all 4,320 measured configurations passed across C11, C++11 and C++20. The C++20 direct AVX2/FMA FIR was 20.7–23.3× faster than scalar at one thread on the measured workloads. The best median configuration reached 324.04 MSamples/s (32 taps, 4 threads). See the [benchmark report](benchmarks/cloud-2026-12-21.md) and [full configuration CSV](benchmarks/cloud-2026-12-21-results.csv) for protocol, scaling, and limitations.

The benchmark produces 32,768 complex output samples per invocation. Timing uses the best of three runs after warmup. The cloud results above include the original per-call thread creation cost.

### C11 vs C++11 vs C++20 — measured implementation comparison

On an Intel Core i5-580M Linux system, three rotated-order benchmark sweeps yielded the following mean of per-filter median throughputs:

| Implementation | MSamples/s | Relative to C11 |
|---|---:|---:|
| C11 | 66.33 | 100% |
| C++11 | 64.79 | 97.67% |
| C++20 | 64.72 | 97.57% |

C11 led C++20 by 2.49%, down from 7.0% in the initial single sweep. All 1,080 additional configuration checks passed (1,440 including the initial sweep). These measurements compare specific implementations, not inherent language speed. See the [full benchmark report](benchmarks/implementation-comparison-2026-12-10.md) for individual measurements, source revisions, reproduction commands and limitations.

### Recorded Windows results

| Taps | Method | FFT | Threads | MSamples/s |
|---:|---|---:|---:|---:|
| 32 | SIMD | — | 1 | 248.997 |
| 128 | OLS | 2048 | 1 | 143.468 |
| 512 | OLS | 2048 | 1 | 119.810 |
| 2048 | OLS | 4096 | 1 | 75.6942 |

160 recorded configurations passed. See [raw Windows measurements](benchmarks/windows/).

### GitHub-hosted CI run #2

| Taps | SSE2 build (MSamples/s) | AVX2 build (MSamples/s) |
|---:|---:|---:|
| 32 | 233.68 | 234.37 |
| 128 | 233.35 | 197.31 |
| 512 | 206.36 | 176.24 |
| 2048 | 143.14 | 123.03 |

These are best valid configurations per build, not isolated SIMD kernel comparisons. Hosted runners vary in hardware and load; differences cannot be attributed solely to AVX2. See [CI artifacts and logs](https://github.com/JORN-ST/native-convolution-engine/actions/runs/48452992457) for reproducibility data.

## Roadmap after 0.2

**Updated 23 December 2026.** Development builds now share a measurement format across C11, C++11, C++20 and Rust. The current 0.2 Alpha 1 benchmark reports the fastest of three timed runs per configuration and writes only the winner for each filter length to `profile.csv`. The new JSON report keeps the timing data needed to reproduce those summaries.

| Target | Deliverable | How to verify it |
| --- | --- | --- |
| **0.3** | Versioned JSON results and compatible CSV | One reader can recover every timed sample and reproduce the summaries from all four implementations. |
| **0.4** | CPU, memory, clock and temperature monitoring | A test run with a missing sensor reports the reading as unavailable and still completes. |
| **0.5** | Optional HDF5 export for complex IQ data | A reader can reconstruct the numerical test case and check the output against FP64. |
| **0.6** | JSON-driven regression analysis and PDF reports | CI and the report reach the same verdict from the same measurements. |

### 0.3 — Record every measurement

- [x] Publish a shared JSON schema, a worked example and compatibility tests for all four implementations. Version the schema independently of the engine.
- [x] Record the commit, implementation, compiler and selected build options, FFTW version where available, OS, CPU, selected SIMD backend, precision and input length for each run.
- [x] For each configuration, record the method, tap count, FFT length, thread count, individual elapsed times in nanoseconds, maximum absolute error against FP64 and pass/fail status. Keep warm-ups separate and write files outside the timed region.
- [x] Report median time, interquartile range, sample count and throughput in millions of complex samples per second. Retain the best time for historical comparisons. Exclude failed configurations from winner selection while keeping their diagnostics.
- [x] Preserve the existing `profile.csv` columns and winner selection. Verify that a common reader can regenerate the CSV from JSON for identical test workloads.

### 0.4 — Capture execution conditions

- [ ] Record CPU load, process memory use, clock frequency, temperature and affinity where available. Document units, sampling intervals and data sources. Mark unavailable readings explicitly and measure monitoring overhead.
- [ ] Compare matching kernels with fixed input, data layout, FFT length, thread count and equivalent compiler settings. Alternate execution order and report latency, throughput, thread scaling and dispersion.
- [ ] Profile direct FIR, FFT execution, memory transfers, overlap-add reduction and worker startup separately. Extend measurements to GCC, Clang, Windows and additional CPU architectures. Keep physical hardware baselines separate from hosted CI results.

### 0.5 — Store optional signal data

- [ ] Add an opt-in HDF5 exporter for input IQ samples, filter coefficients, intermediate buffers, output and the FP64 reference. Document dimensions, sample order, complex representation and precision.
- [ ] Link datasets to JSON run and configuration IDs. Test round trips against the recorded numerical tolerance. Keep JSON and CSV usable on embedded and Android builds without HDF5.

### 0.6 — Automate comparisons and reports

- [x] Run five paired measurements on the same runner. See the [single-thread results](benchmarks/ci-validation-2026-12-22.md#single-thread-performance).
- [ ] Migrate regression checks from text logs to validated JSON. Compare matched configurations and flag missing results, failed checks and incompatible schema versions. Verify parity with the current CI verdict before switching.
- [ ] Calibrate regression thresholds on fixed hardware using dispersion and load data. Test the analysis with known slowdowns and unchanged baselines.
- [ ] Generate PDF reports and CSV comparisons from the same inputs. Include hardware, build settings, sample counts, distributions, numerical error and links to raw results and reproduction scripts.

### Completed baseline (0.2)

- [x] C11, C++11, C++20 and Rust implementations on separate branches.
- [x] Direct SIMD FIR, FFTW overlap-save and overlap-add, persistent workers, reusable FFT buffers and plans, and empirical configuration sweeps.
- [x] Publish [Linux comparison results and reproduction commands](benchmarks/implementation-comparison-2026-12-10.md) covering 1,440 successful numerical checks across four sweeps.
- [x] Publish C++20 and Rust CLI packages with static FFTW for Windows x64, Linux x64/ARM64 and Android ARM64/ARMv7. See [Alpha 1 validation](#alpha-1-validation).

### Longer-term engineering goals

These goals have no assigned release date. C++20 remains the primary API candidate. C11 and C++11 provide comparison implementations, and Rust provides a separate library and benchmark.

#### Reusable native library

- [ ] Separate engine, benchmark CLI and tests into independent CMake targets.
- [ ] Public C++20 API and optional stable C ABI for C and embedded integration.
- [ ] Variable signal, filter and block lengths, tail handling and input validation.
- [ ] RAII-managed FFT plans and aligned reusable buffers, documented ownership and error handling.
- [x] Runtime CPU feature detection and scalar/SSE2/AVX2-FMA/NEON dispatch for direct FIR on supported targets.

#### Streaming and adaptive execution

- [ ] Stateful overlap-add and overlap-save for continuous IQ streams.
- [ ] Verify allocation-free steady-state processing for the streaming API.
- [ ] Latency-aware autotuning with profiles keyed by CPU, filter size and workload.
- [ ] Partitioned FFT convolution for long filters and low-latency applications.
- [ ] Measure block latency percentiles, memory usage and throughput against the 0.2 baseline.

#### Additional hardware acceleration

- [ ] Evaluate AVX-512 and ARM SVE on supported hardware.
- [ ] Prototype OpenCL and optional CUDA/cuFFT backends.
- [ ] Measure transfer overhead and CPU/GPU crossover points before automatic backend selection.
- [ ] Explore LibTorch/PyTorch tensor integration for research workloads. The current build has no ML framework dependency.

#### Release engineering and integration

- [ ] Expand randomized and boundary-case tests, including non-aligned tails and streaming boundaries.
- [ ] Add coverage, formatting checks, sanitizers across supported targets and Doxygen API documentation.
- [ ] Compare against appropriate external DSP libraries under matched conditions.
- [x] Run CPU Compatibility, CodeQL and Android NDK CI on C11, C++11 and C++20. See the [workflow results](benchmarks/ci-validation-2026-12-22.md).
- [ ] Validate Android ARM packages on physical devices, extend packaging to macOS and distribute reusable libraries.
- [ ] Publish versioned library releases and examples for SDR, audio and embedded integration.

A reusable CPU library release will require a documented API, reproducible benchmarks, numerical regression tests, portable builds and validated streaming behavior. GPU and ML integrations remain exploratory.

## Scope and limitations

Version 0.2 is a fixed-size experimental benchmark with CPU dispatch for direct FIR. It provides no production streaming API, hard real-time guarantees or GPU acceleration. Numerical tolerance and performance depend on the input workload and target hardware.

## License

GNU General Public License version 3 (GPL-3.0-only); see [LICENSE](LICENSE). FFTW is separately licensed under GPL-2.0-or-later.

See [CHANGELOG.md](CHANGELOG.md) for the repository history.

## Valgrind CI

[![Valgrind CI](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/valgrind.yml/badge.svg?branch=main)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/valgrind.yml)

Ubuntu 24.04 debug builds run Memcheck on pool, dispatch and numerical tests, and Helgrind/DRD on pool tests. Errors and definite, indirect or possible leaks fail CI; reachable FFTW allocations alone do not. Logs are uploaded even on failure. Full benchmark profiling and native NEON coverage are outside this workflow.

### FFTW lifetime

A process-scope RAII guard calls `fftwf_cleanup()` after the worker pool and FFT workspace have been destroyed, including early returns from the benchmark and numerical tests. The guard must not be used while unrelated FFTW plans are live. Local profiling uses Memcheck, Massif, Cachegrind and Callgrind separately from performance timing.

## Full benchmark Valgrind profiling

The `valgrind-profiling.yml` workflow runs the complete two-thread-limit benchmark under Memcheck on pull requests. Manual runs include Massif, Cachegrind (cache simulation enabled) and Callgrind. The default-branch Sunday 03:00 UTC schedule checks out all four implementation branches independently. Diagnostic artifacts include raw profiles, Memcheck XML, benchmark output, commit and tool version. Instrumented timings are not performance baselines; quantitative regression thresholds are not yet enforced. Reachable FFTW allocations alone do not fail Memcheck.
