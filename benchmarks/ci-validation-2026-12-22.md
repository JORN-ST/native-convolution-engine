# CI validation report — 22 December 2026

Snapshot of completed GitHub Actions runs on the three implementation branches, checked on 22 December 2026 at 14:47–14:50 CET. The links refer to specific historical runs, not to the result of a future documentation commit.

| Branch | Validated commit | CI | Performance Regression | CPU Compatibility | CodeQL | Android NDK CI |
|---|---|---|---|---|---|---|
| `main` | [`5f18812`](https://github.com/JORN-ST/native-convolution-engine/commit/5f188120f1e63b2b259f94f557a2835fa8193251) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194193) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194073) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194203) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194171) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194143) |
| `c11` | [`6ffb9dd`](https://github.com/JORN-ST/native-convolution-engine/commit/6ffb9dd2817b132e3d3ca61e8e66bc278925875d) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231734) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231742) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231794) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231900) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231807) |
| `cpp11` | [`dddc7c9`](https://github.com/JORN-ST/native-convolution-engine/commit/dddc7c9eaecc69f8c6b4a61aac6872c2698d7926) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264312) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264317) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264280) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264387) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264277) |

## C11 macOS validation

The C11 CI workflow changed its hosted ARM64 runner from macOS 15 to macOS 26 ([commit 6ffb9dd](https://github.com/JORN-ST/native-convolution-engine/commit/6ffb9dd2817b132e3d3ca61e8e66bc278925875d)). Earlier macOS 15 attempts ended before a runner was assigned (as recorded in that commit); they did not demonstrate a C11 compiler failure.

[CI run #55](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231734) completed all four matrix jobs successfully. On [macOS 26 ARM64 / Clang](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231734/job/157685221591), the Homebrew FFTW installation, CMake configuration, compilation and CTest all passed.

| CTest case | Result |
|---|---|
| dispatch | PASS |
| benchmark_smoke | PASS |
| invalid_backend | PASS |

CTest reported 3/3 tests passed. Linux x86-64 GCC and Clang, and Linux ARM64 GCC also passed in the same run. GitHub reported that macOS ARM64 runners may queue longer due to capacity constraints and that checkout v4 targets a deprecated Node.js runtime. These are warnings/notices, not failed tests.

## Measurement reports

- [Android NDK benchmark and methodology](android-ndk-2026-12-22.md) · [360 measurements (CSV)](android-ndk-2026-12-22.csv). All numerical checks passed on Android 14 x86-64 emulators; ARM64 and ARMv7 were cross-built and ELF-checked, not timed on physical phones.
- [Linux cloud benchmark and methodology](cloud-2026-12-21.md) · [configuration CSV](cloud-2026-12-21-results.csv). Shared runner results apply to the measured implementations and workload only.

Passing CI and the benchmark smoke test do not establish new macOS throughput measurements or a language performance ranking. CodeQL success is not a security certification. See the [live Actions dashboard](https://github.com/JORN-ST/native-convolution-engine/actions) for later revisions.
