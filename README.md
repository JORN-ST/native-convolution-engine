# Native Convolution Engine 2.0

[![CI](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/ci.yml/badge.svg)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/ci.yml)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue)](CMakeLists.txt)

**Cross-platform C++20 benchmark engine for high-throughput complex-IQ FIR filtering and FFT-based convolution.**

An experimental DSP and HPC project exploring register-blocked CPU SIMD, FFT algorithms, multithreading and empirical autotuning with numerical verification.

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
    B --> C["Direct FIR: SSE2 / AVX2-FMA / NEON"]
    B --> D["FFTW overlap-save"]
    B --> E["FFTW overlap-add"]
    C --> F["Double-precision reference comparison"]
    D --> F
    E --> F
    F --> G["Throughput and error measurements"]
    G --> H["Best configuration / profile.csv"]
```

| Component | Implementation |
|---|---|
| Direct FIR | Separate real and imaginary arrays, two SIMD vectors per register-blocked iteration |
| FFT backend | Single-precision FFTW, precomputed filter spectrum and worker-local plans |
| Overlap-save | Overlapping input blocks with invalid output prefix discarded |
| Overlap-add | Worker-local partial output accumulation followed by reduction |
| Parallel execution | Work partitioning with standard C++ threads |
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
| BUILD_TESTING | Build CTest numerical and benchmark smoke tests (default ON) |
| NCE_AVX2 | Enable AVX2 and FMA for benchmark and tests on compatible x86 CPUs |
| NCE_NATIVE | Host-specific optimization of benchmark executable with supported GNU/Clang frontend |

The benchmark accepts one argument: maximum thread count (1–64). It sweeps powers of two up to this limit. AVX2/FMA and native builds require compatible processors; runtime instruction-set dispatch is not implemented.

## Validation and continuous integration

[CI run #2](https://github.com/JORN-ST/native-convolution-engine/actions/runs/48452992457) passed all 12 jobs on the tested revision.

| Coverage | Result |
|---|---|
| Linux x86-64 GCC and Clang | PASS |
| Linux ARM64 GCC | PASS |
| macOS ARM64 Apple Clang | PASS |
| Windows x64 MSVC and ClangCL | PASS |
| AddressSanitizer, UndefinedBehaviorSanitizer, ThreadSanitizer | PASS |
| Clang-Tidy, Cppcheck, Valgrind analysis job | PASS |
| SSE2 and AVX2 build benchmark jobs | PASS |

Numerical tests cover zero, impulse, deterministic random real and complex inputs; 1, 32, 127 and 512 taps; 1, 2 and 4 threads; and FFT lengths 1024 and 2048. Each case checks direct FIR, overlap-save and overlap-add against a reference (240 comparisons). Passing tests establish correctness within this tested scope, not a proof of absence of defects.

## Performance

The benchmark produces 32,768 complex output samples per invocation. Timing uses the best of three runs after warmup; FFT planning is excluded and thread creation is included.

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

## Roadmap — Native Convolution Engine 3.0

The following items are **planned**, not implemented in version 2.0. Priorities may change as measurements and validation progress.

### Phase 1 — Reusable native library

- [ ] Separate the engine, benchmark CLI and tests into independent targets.
- [ ] Public C++20 API and optional stable C ABI for integration into existing C and embedded projects.
- [ ] Variable signal lengths, filter sizes and block sizes, with tail handling and input validation.
- [ ] RAII-managed FFT plans and buffers, documented ownership and error handling.
- [ ] Runtime CPU feature detection and safe dispatch between portable scalar, SSE2, AVX2/FMA and NEON implementations.

### Phase 2 — Streaming and adaptive execution

- [ ] Stateful overlap-add and overlap-save for continuous IQ streams.
- [ ] Persistent worker pool and reusable aligned buffers to reduce per-block overhead.
- [ ] Latency-aware autotuning with persistent profiles keyed by CPU, filter size and workload.
- [ ] Partitioned FFT convolution for long filters and low-latency applications.
- [ ] Measure throughput, block latency, memory usage and scaling independently.

### Phase 3 — Additional hardware acceleration

- [ ] AVX-512 and optional ARM SVE backends on supported hardware.
- [ ] OpenCL backend for compatible heterogeneous CPU/GPU devices.
- [ ] Optional CUDA backend and evaluation of cuFFT-based convolution.
- [ ] Measure transfer overhead and CPU/GPU crossover points before automatic backend selection.
- [ ] Explore tensor integration with LibTorch/PyTorch for research workloads; no current ML framework dependency.

### Phase 4 — Production engineering and releases

- [ ] Expand randomized and boundary-case tests, including non-aligned tails and streaming block boundaries.
- [ ] Add code coverage, automated formatting checks and API documentation with Doxygen.
- [ ] Reproducible benchmarks on fixed hardware and comparisons with appropriate external libraries.
- [ ] Package validated binaries and libraries for Linux, Windows and macOS.
- [ ] Publish versioned releases and examples for SDR, audio and embedded integration.

The goal is to evolve the current fixed-size benchmark into a reusable, portable native signal-processing library without sacrificing numerical verification or reproducibility. No release date or performance improvement is guaranteed.

## Scope and limitations

Version 2.0 remains a fixed-size experimental benchmark. It is not a production streaming API, has no runtime SIMD dispatch, and does not provide hard real-time guarantees or GPU acceleration. Numerical tolerance and performance depend on the input workload and target hardware.

## License

GNU General Public License version 3 (GPL-3.0-only); see [LICENSE](LICENSE). FFTW is separately licensed under GPL-2.0-or-later.
