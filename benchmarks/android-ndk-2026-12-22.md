# Android NDK benchmark · 22 December 2026

All 360 numerical checks passed on Android 14 x86-64 emulators. For all three implementations, direct SSE2 FIR gave the highest throughput at 32 taps. FFT convolution won at 128, 512 and 2,048 taps. Every winning configuration used one worker.

**Scope.** Each variant ran on a separate GitHub-hosted runner. Hardware and emulator load may differ. The measurements describe these runs only. They cannot establish a language speed ranking or predict ARM phone performance. Android ARM64 and ARMv7 jobs checked builds and ELF headers only.

[Download all 360 measurements](android-ndk-2026-12-22.csv)

## Best throughput with automatic dispatch

Rates are millions of complex output samples per second. Each cell is the maximum across methods, FFT lengths and one or two workers for that tap count.

| Taps | C11 | C++11 | C++20 |
|---:|---:|---:|---:|
| 32 | 152.2471 | 149.3426 | 108.8764 |
| 128 | 80.8272 | 67.5087 | 48.9749 |
| 512 | 63.8622 | 51.5495 | 34.1073 |
| 2048 | 38.1874 | 31.4145 | 18.8973 |

The unweighted means of these four maxima were 83.78 MSamples/s for C11, 74.95 for C++11 and 52.71 for C++20. These means depend on the chosen workloads.

### Winning method and FFT length

| Taps | C11 | C++11 | C++20 |
|---:|---:|---:|---:|
| 32 | SSE2 | SSE2 | SSE2 |
| 128 | OLS 1024 | OLS 1024 | OLS 512 |
| 512 | OLS 2048 | OLS 2048 | OLS 2048 |
| 2048 | OLS 4096 | OLS 4096 | OLA 8192 |

OLS means overlap-save and OLA means overlap-add. The number gives the FFT length. The sweep locates the change in winning method between 32 and 128 taps without identifying the exact crossover.

## Direct FIR with one worker

### SSE2 throughput (MSamples/s)

| Taps | C11 | C++11 | C++20 |
|---:|---:|---:|---:|
| 32 | 152.2471 | 149.3426 | 108.8764 |
| 128 | 38.5438 | 37.1833 | 26.5788 |
| 512 | 9.1743 | 5.8287 | 4.1342 |
| 2048 | 0.7121 | 0.7141 | 0.6969 |

### Scalar throughput (MSamples/s)

| Taps | C11 | C++11 | C++20 |
|---:|---:|---:|---:|
| 32 | 24.3209 | 26.7992 | 19.9636 |
| 128 | 4.2738 | 2.1414 | 3.4154 |
| 512 | 0.8359 | 0.9974 | 0.7454 |
| 2048 | 0.1852 | 0.2327 | 0.1549 |

### SSE2 throughput divided by scalar throughput

| Taps | C11 | C++11 | C++20 |
|---:|---:|---:|---:|
| 32 | 6.26× | 5.57× | 5.45× |
| 128 | 9.02× | 17.36× | 7.78× |
| 512 | 10.98× | 5.84× | 5.55× |
| 2048 | 3.85× | 3.07× | 4.50× |

The C++11 ratio at 128 taps is unusually high because the scalar measurement was only 2.1414 MSamples/s. Repeat the paired measurements on a fixed host before drawing conclusions about SIMD scaling.

## Method and verification

- Android NDK r27c (27.2.12479018), Clang Release, minimum API 24, Android 14 emulator (API 34), static single-precision FFTW 3.3.10.
- Each configuration produces 32,768 complex IQ outputs. The benchmark reports the fastest of three timed executions after warm-up. FFT planning is excluded and worker creation is included.
- Each job ran the automatic sweep (80 rows, one and two workers) followed by forced scalar (40 rows, one worker). All three variants covered the same 120 configurations. Each variant contributed one sweep per mode, so there is no estimate of between-run variability.
- The CSV records the selected direct FIR backend. The method label SIMD identifies the direct path even in scalar mode. FFTW selects its own implementation. FFT length zero denotes direct FIR.
- The largest logged absolute complex error was 8.7860796e-8, below the 0.0002 acceptance threshold.

## Source jobs and reproduction

| Variant | Tested revision | Android x86-64 job |
|---|---|---|
| C11 | [7acb162](https://github.com/JORN-ST/native-convolution-engine/blob/7acb1621c63a7946036d54c93d6dc82850c79150/.github/workflows/android-ndk.yml) | [Job log](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052256438/job/157627049231) |
| C++11 | [dddc7c9](https://github.com/JORN-ST/native-convolution-engine/blob/dddc7c9eaecc69f8c6b4a61aac6872c2698d7926/.github/workflows/android-ndk.yml) | [Job log](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052264277/job/157627076725) |
| C++20 | [f4372e7](https://github.com/JORN-ST/native-convolution-engine/blob/f4372e7df17a37e6226ee4c5d145f240fccea294/.github/workflows/android-ndk.yml) | [Job log](https://github.com/JORN-ST/native-convolution-engine/actions/runs/51052259579/job/157627060219) |

Follow the linked workflow for each revision to build the x86-64 executable. In a writable directory on the emulator, run the following commands and keep both logs. The CSV above uses every measurement line beginning with `M=`. The generated profile files contain only the winning configurations.

```sh
NCE_CPU_BACKEND=auto ./native_convolution 2 > benchmark-auto.log
mv profile.csv profile-auto.csv
NCE_CPU_BACKEND=scalar ./native_convolution 1 > benchmark-scalar.log
mv profile.csv profile-scalar.csv
```
