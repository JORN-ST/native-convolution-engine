# Native Convolution Engine — C++11 variant

Compatibility branch of the C++20 main project. Same FIR, SIMD, FFTW, OLS/OLA, threading and autotuning algorithms. Builds in strict C++11 mode. See main for architecture, applications and historical benchmarks.

Build: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release; cmake --build build --config Release; ctest --test-dir build -C Release --output-on-failure.

GPL-3.0-only. Tests on this branch are independent of main.

## Latest update — 21 December 2026

Runtime dispatch is implemented on this branch and the implementation commit passed [GitHub Actions](https://github.com/JORN-ST/native-convolution-engine/actions/runs/50909134104). See the [main project](https://github.com/JORN-ST/native-convolution-engine/tree/main#latest-update--21-december-2026) for the cross-branch status and [CHANGELOG.md](CHANGELOG.md) for the complete history.

## Runtime CPU dispatch

The default build automatically selects AVX2+FMA on compatible x86-64 CPUs (including OS AVX register-state support), SSE2 on other x86-64 CPUs, NEON on AArch64 application targets, or scalar C++ on other architectures. The optional AVX2/FMA translation unit is built separately; the baseline dispatcher does not require AVX2. Scalar code may still be auto-vectorized using the target ABI baseline.

`-DNCE_AVX2=OFF` excludes the AVX2 kernel; the default is ON on x86-64. Keep default ISA flags for portable binaries. `-DNCE_NATIVE=ON` or custom global ISA flags can make a binary host-specific.

Override automatic selection with `NCE_CPU_BACKEND=auto|scalar|sse2|avx2|neon`. Unsupported or unknown forced backends exit with status 2.

```sh
NCE_CPU_BACKEND=auto ./build/native_convolution 4
NCE_CPU_BACKEND=scalar ./build/native_convolution 4
NCE_CPU_BACKEND=sse2 ./build/native_convolution 4  # x86-64
```

On Windows PowerShell, use `$env:NCE_CPU_BACKEND = "auto"` before running the executable.

The startup log and `profile.csv` include the selected direct FIR backend. FFTW retains its own internal CPU dispatch. CTest validates numerical results, available backends, range boundaries, tails and invalid selections. ISA priority is not a measured speed ranking.

See [CHANGELOG.md](CHANGELOG.md) for the repository history.
