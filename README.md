# Native Convolution Engine — ISO C11
Pure C implementation of the complex IQ benchmark using FFTW single precision, POSIX threads, register-blocked SSE2/AVX2-FMA/NEON (compile-time selection), scalar fallback, overlap-add, overlap-save and a double-precision reference. Same fixed-size workload and autotuning sweep as main. Linux/macOS supported; native Windows MSVC not yet supported because this port uses POSIX threads and clock_gettime. No C++ dependency.
Build with CMake and run CTest; use -DCMAKE_C_FLAGS="-O3 -march=native -flto" for a host-specific build.
Historical Windows measurements in benchmarks/ are from the C++ version, not this port. GPL-3.0-only.

See [CHANGELOG.md](CHANGELOG.md) for the repository history.
