# CI validation report — 22 December 2026

## Persistent workers and FFT workspaces

**12 of 15 workflows passed.** GitHub marked all three platform workflows as failed. Each had one cancelled macOS job. Across the five workflows per branch, 55 jobs passed and 3 were cancelled. These counts use attempt 2 of [CI #61](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091) and attempt 1 of every other run.

| Workflow | `main` · [`d37ba1e`](https://github.com/JORN-ST/native-convolution-engine/commit/d37ba1e01e99084c0bc83fc53bb9928cb321fc8c) | `cpp11` · [`e3eb3e6`](https://github.com/JORN-ST/native-convolution-engine/commit/e3eb3e6096dd7d45099f8e8a678c436ca16526e1) | `c11` · [`a6b0b6b`](https://github.com/JORN-ST/native-convolution-engine/commit/a6b0b6ba5d4d7a881f99981faf630ef644606324) |
| --- | --- | --- | --- |
| Platform CI | [FAIL · 11/12 jobs passed](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091) | [FAIL · 11/12 jobs passed](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174567) | [FAIL · 3/4 jobs passed](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179157) |
| Performance Regression | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087185921) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174494) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179238) |
| CPU Compatibility | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087185882) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174444) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179199) |
| CodeQL | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087185853) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174774) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179215) |
| Android NDK CI | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087185966) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174504) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179205) |

### Platform tests

All 62 test executions passed across 13 Linux and Windows builds. Each C++ build ran five CTest cases and each C11 build ran four. The compiler links open the corresponding jobs.

| Branch | Linux x86-64 | Linux ARM64 | Windows x64 | CTest passes |
| --- | --- | --- | --- | --- |
| `main` | [GCC](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091/job/157850962097) · [Clang](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091/job/157850934558) | [GCC](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091/job/157850841285) | [MSVC](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091/job/157850959874) · [ClangCL](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091/job/157850924069) | 25/25 |
| `cpp11` | [GCC](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174567/job/157747344751) · [Clang](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174567/job/157747344606) | [GCC](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174567/job/157747344745) | [MSVC](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174567/job/157747344755) · [ClangCL](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174567/job/157747344752) | 25/25 |
| `c11` | [GCC](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179157/job/157747359155) · [Clang](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179157/job/157747359017) | [GCC](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179157/job/157747359211) | Outside matrix | 12/12 |

All 13 builds passed `numerical_pool_reuse`. The test varies the number of active threads from one to eight over 2,048 dispatches. Thread-local counters detect a replacement worker even when the OS recycles its thread ID. The test also checks FFTW plan reuse and output samples at overlap-add and overlap-save boundaries. See the [C++20](https://github.com/JORN-ST/native-convolution-engine/blob/d37ba1e01e99084c0bc83fc53bb9928cb321fc8c/tests/pool.cpp), [C++11](https://github.com/JORN-ST/native-convolution-engine/blob/e3eb3e6096dd7d45099f8e8a678c436ca16526e1/tests/pool.cpp) and [C11](https://github.com/JORN-ST/native-convolution-engine/blob/a6b0b6ba5d4d7a881f99981faf630ef644606324/tests/pool.c) tests.

Both C++ workflows also passed the address, undefined behavior and thread sanitizer jobs, the analysis job and both benchmark jobs. The C11 platform workflow covers builds and CTest only.

### macOS verification

GitHub recorded no assigned runner (`runner_id = 0`) and no steps for the jobs below. Neither compilation nor CTest ran on macOS for these revisions. The job records do not identify the reason for cancellation.

| Branch | Run | Cancelled job | Time to cancellation |
| --- | --- | --- | --- |
| `main` | [CI #61](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091) · attempt 2 | [macos-15](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091/job/157850839355) | 15 min 01 s |
| `cpp11` | [CI #59](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174567) · attempt 1 | [macos-15](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174567/job/157747344693) | 15 min 25 s |
| `c11` | [CI #60](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179157) · attempt 1 | [macos-26](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179157/job/157747358449) | 15 min 59 s |

The [first macOS attempt on main](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087186091/job/157747382695) also ended without a runner. The [earlier C11 result](#c11-macos-validation) applies to a revision that predates the worker pool.

### Single-thread performance

All 72 groups passed the [regression check](https://github.com/JORN-ST/native-convolution-engine/blob/d37ba1e01e99084c0bc83fc53bb9928cb321fc8c/.github/workflows/performance-regression.yml). On `main` with automatic backend selection, median overlap-add throughput rose by 47.6% to 95.4% across the four filter lengths. Direct FIR changed by at most 0.1% at the reported precision.

Each range shows the smallest and largest median throughput change across 32, 128, 512 and 2,048 taps relative to the baseline on the same branch. The [CSV with all 72 group results](ci-performance-2026-12-22.csv) includes both commit IDs and the source job for each row.

| Branch | Baseline | Job | Overlap-add | Overlap-save | Direct FIR |
| --- | --- | --- | --- | --- | --- |
| `main` | [`5202eab`](https://github.com/JORN-ST/native-convolution-engine/commit/5202eabfc8132223be657d352d0a146c0d060216) | [auto (AVX2)](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087185921/job/157747382802) | +47.6% to +95.4% | +24.8% to +41.6% | 0.0% to +0.1% |
| `main` | [`5202eab`](https://github.com/JORN-ST/native-convolution-engine/commit/5202eabfc8132223be657d352d0a146c0d060216) | [scalar](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087185921/job/157747383299) | +47.1% to +95.2% | +24.7% to +41.3% | +0.9% to +9.8% |
| `cpp11` | [`fe515ae`](https://github.com/JORN-ST/native-convolution-engine/commit/fe515ae3f1f00b21269907437e3b9075c4c8094c) | [auto (AVX2)](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174494/job/157747344367) | +42.2% to +92.4% | +23.4% to +45.1% | -0.2% to +0.1% |
| `cpp11` | [`fe515ae`](https://github.com/JORN-ST/native-convolution-engine/commit/fe515ae3f1f00b21269907437e3b9075c4c8094c) | [scalar](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087174494/job/157747343954) | +48.9% to +100.9% | +21.5% to +43.3% | -2.4% to -1.3% |
| `c11` | [`fac1640`](https://github.com/JORN-ST/native-convolution-engine/commit/fac164044638cf979029c53dbec8436b51b5fbea) | [auto (AVX2)](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179238/job/157747359079) | +38.9% to +80.7% | +14.6% to +26.6% | -0.1% to +0.8% |
| `c11` | [`fac1640`](https://github.com/JORN-ST/native-convolution-engine/commit/fac164044638cf979029c53dbec8436b51b5fbea) | [scalar](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51087179238/job/157747358975) | +41.8% to +85.3% | +19.1% to +37.6% | +1.8% to +5.8% |

For each backend, CI alternated the order of baseline and candidate over five pairs on one pinned logical CPU. For each tap count and method, it took the median candidate-to-baseline throughput ratio across matching configurations in each pair, then the median across pairs. A group fails if the ratio falls below 0.75 in at least four pairs. No group crossed that threshold in any pair.

The benchmark used one thread, so these results cannot quantify multithreaded scaling. The separate pool test above checks worker lifetime. Each job ran on a shared host, which limits comparisons between branches. The CSV retains the benchmark's `SIMD` label for direct FIR even when the selected backend was scalar.

## Earlier revisions

All 15 workflows passed on the revisions below before the worker-pool changes. The original check took place on 22 December 2026 at 14:47–14:50 CET.

| Branch | Validated commit | CI | Performance Regression | CPU Compatibility | CodeQL | Android NDK CI |
|---|---|---|---|---|---|---|
| `main` | [`5f18812`](https://github.com/JORN-ST/native-convolution-engine/commit/5f188120f1e63b2b259f94f557a2835fa8193251) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194193) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194073) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194203) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194171) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51059194143) |
| `c11` | [`6ffb9dd`](https://github.com/JORN-ST/native-convolution-engine/commit/6ffb9dd2817b132e3d3ca61e8e66bc278925875d) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231734) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231742) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231794) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231900) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51069231807) |
| `cpp11` | [`dddc7c9`](https://github.com/JORN-ST/native-convolution-engine/commit/dddc7c9eaecc69f8c6b4a61aac6872c2698d7926) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264312) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264317) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264280) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264387) | [PASS](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264277) |

### C11 macOS validation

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
