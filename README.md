# Native Convolution Engine — C++11 variant

Compatibility branch of the C++20 main project. Same FIR, SIMD, FFTW, OLS/OLA, threading and autotuning algorithms. Builds in strict C++11 mode. See main for architecture, applications and historical benchmarks.

Build: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release; cmake --build build --config Release; ctest --test-dir build -C Release --output-on-failure.

GPL-3.0-only. Tests on this branch are independent of main.

See [CHANGELOG.md](CHANGELOG.md) for the repository history.
