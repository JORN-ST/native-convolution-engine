# Native Convolution Engine 2.0

[![CI](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/ci.yml/badge.svg)](https://github.com/JORN-ST/native-convolution-engine/actions/workflows/ci.yml)

Experimental C++20 complex-IQ FIR benchmark comparing register-blocked SIMD, FFTW overlap-save (OLS) and overlap-add (OLA).

## Features
- SSE, AVX2/FMA and AArch64 NEON code paths.
- Single-precision FFTW with independent worker plans.
- Thread-count and FFT-size autotuning sweep.
- Double-precision reference and maximum absolute complex error threshold of 0.0002.

## Build
Requires CMake 3.20+, a C++20 compiler and FFTW3 single-precision development files. Set CMAKE_PREFIX_PATH if necessary.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
./build/native_convolution 8
```

On multi-config Windows generators use build/Release/native_convolution.exe instead. Optional NCE_NATIVE enables host-specific optimization with GCC/Clang (non-MSVC frontend).

## Recorded Windows benchmark
32,768 output samples; best of three timed runs after warmup. FFT planning is excluded; thread creation is included.

| Taps | Method | FFT | Threads | MSamples/s |
|---:|---|---:|---:|---:|
| 32 | SIMD | – | 1 | 248.997 |
| 128 | OLS | 2048 | 1 | 143.468 |
| 512 | OLS | 2048 | 1 | 119.810 |
| 2048 | OLS | 4096 | 1 | 75.6942 |

160 recorded configurations passed. Raw results are in benchmarks/windows/. These are historical measurements, not CI results.

## Scope and limitations
This is a fixed-size benchmark prototype, not a production streaming API. The forward-window FIR convention uses reversed coefficients in the FFT implementation. Native builds are CPU-specific; ARM and other platforms require separate validation. The added CMake configuration has not been independently build-tested.

## License

Licensed under the GNU General Public License version 3 (GPL-3.0-only). See [LICENSE](LICENSE). FFTW is separately licensed under GPL-2.0-or-later.

## Continuous integration

Run locally with CMake and CTest:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The CI matrix covers GCC, Clang, MSVC and ARM64, with numerical tests,
sanitizers, static analysis and benchmark artifacts. Hosted runner timing
is informational, not a strict performance regression threshold.
Use NCE_AVX2=ON only on processors supporting AVX2 and FMA.