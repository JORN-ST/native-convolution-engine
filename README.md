# Native Convolution Engine 0.2 · Rust

**[Rust 0.2 Alpha 1](https://github.com/JORN-ST/native-convolution-engine/releases/tag/rust-v0.2-alpha.1)** · Prebuilt CLI packages link single-precision FFTW statically. Choose Windows x64, Linux x64/ARM64 or Android ARM64/ARMv7. Extract the archive into a writable directory and run `run.bat` on Windows or `sh run.sh 4` on Linux and Android. Android packages are command-line tools, with scalar FIR on ARMv7. See the bundled README for verification and benchmark scripts.

[![Rust CI](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/rust-ci.yml/badge.svg?branch=rust)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/rust-ci.yml)
[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue)](LICENSE)

Rust port of the [C++20 implementation](https://github.com/JORN-ST/native-convolution-engine/tree/main). The other implementations are [C11](https://github.com/JORN-ST/native-convolution-engine/tree/c11) and [C++11](https://github.com/JORN-ST/native-convolution-engine/tree/cpp11). The Rust crate uses the standard library and links to the same external single-precision FFTW library as C++20.

## Benchmark output in development builds

Build this branch to get [`benchmark.json` 1.0](docs/benchmark-json.md) alongside `profile.csv`. The published 0.2 Alpha 1 packages predate this change. Each JSON report includes system and compiler information, all three timings per configuration, median, interquartile range, throughput and numerical validation. Run `python3 tests/check_report.py PATH_TO_RESULTS` to verify the report against the CSV. [JSON Schema](docs/benchmark.schema.json)

## Build and run

Requires Rust 1.85 or newer and the single-precision FFTW development library.

| Platform | FFTW installation |
| --- | --- |
| Debian / Ubuntu | Run `sudo apt install libfftw3-dev`. |
| macOS | Run `brew install fftw`. Set `FFTW3F_LIB_DIR` to the `lib` directory under `brew --prefix fftw`. |
| Windows (MSVC) | Run `vcpkg install fftw3:x64-windows`. Set `FFTW3F_LIB_DIR` to the triplet's `lib` directory and put its `bin` directory on `PATH`. |

    cargo test --release --locked
    cargo run --release --locked --bin native_convolution -- 4

The argument is the thread limit (1–64). The sweep uses powers of two up to this limit and writes `profile.csv` in the working directory. It uses 32,768 output samples and filters of 32, 128, 512 and 2,048 taps. For each configuration it runs one warm-up and three timed iterations, reports the fastest and rejects a maximum absolute complex error of 0.0002 or higher against an FP64 accumulation rounded to FP32. It writes the fastest valid configuration for each tap count to the CSV.

## CPU backends and threading

- Set `NCE_CPU_BACKEND` to `auto` (default), `scalar`, `sse2`, `avx2` or `neon`. Automatic selection chooses AVX2/FMA where supported on x86-64, SSE2 on other x86-64 CPUs, NEON on AArch64 where available, and scalar otherwise. Unknown and unavailable overrides exit with status 2.
- Build with `cargo build --release --locked --no-default-features` to exclude the AVX2 kernel. Avoid host-specific global target flags for a portable binary.
- The caller executes lane 0. The pool starts all other workers once per benchmark run and reuses them across FIR, overlap-save (OLS) and overlap-add (OLA).
- Linux uses best-effort placement on distinct physical cores within the inherited CPU mask before using SMT siblings. Set `NCE_AFFINITY=off` to use OS scheduling. Other platforms use their OS scheduler.
- FFTW buffers and plans are reused per worker and transform length. OLA stages inter-lane boundary samples and merges them after the first dispatch. The timer includes dispatch, FFT execution and overlap processing. It excludes pool creation and FFT planning.

## Library interface

The crate exposes `Iq`, `Fir`, `WorkerPool` and `FftWorkspace`. FIR and FFT use the forward-window convention `y[j] = sum(x[j+k] * h[k])`. Pass two input slices containing at least output length + tap count - 1 samples each. `FftWorkspace::prepare` validates the transform length (256–8192, power of two), limits taps to half the transform length, and computes the filter spectrum before running OLS or OLA.

    use native_convolution_engine::{Fir, Iq};
    let fir = Fir::select(Some("auto")).unwrap();
    let mut output = [Iq::default(); 2];
    let taps = [Iq { re: 1.0, im: 0.0 }];
    fir.run(&[1.0, 2.0], &[0.0, 0.0], &taps, &mut output);

`FFTW3F_LIB_DIR` selects a custom library directory. `FFTW3F_LIB_NAME` defaults to `fftw3f`. `FFTW3F_STATIC=1` requests a static library.

## Verification

Rust CI covers Linux x86-64 and ARM64, macOS and Windows. Its Linux compatibility job checks a single AVX2-capable binary under QEMU `qemu64` and `Nehalem`, a build without AVX2, forced scalar, and invalid or unavailable overrides. Tests compare all available FIR backends and both FFT modes against FP64, exercise partial blocks and overlap boundaries, and check FFTW plan reuse, 2,048 pool dispatches and worker recovery after a panic.

Earlier C/C++ measurements in [benchmarks](benchmarks/) remain historical. See [CHANGELOG.md](CHANGELOG.md) for the port details.

## Full benchmark Valgrind profiling

The `valgrind-profiling.yml` workflow runs the complete two-thread-limit benchmark under Memcheck on pull requests. Manual runs include Massif, Cachegrind (cache simulation enabled) and Callgrind. The default-branch Sunday 03:00 UTC schedule checks out all four implementation branches independently. Diagnostic artifacts include raw profiles, Memcheck XML, benchmark output, commit and tool version. Instrumented timings are not performance baselines; quantitative regression thresholds are not yet enforced. Reachable FFTW allocations alone do not fail Memcheck.
