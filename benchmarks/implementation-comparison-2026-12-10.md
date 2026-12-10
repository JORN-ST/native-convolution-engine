# Implementation benchmark — C11 vs C++11 vs C++20

**Measured on 10 December 2026 | Native Convolution Engine 2.0**

## Executive summary

On the tested Intel Core i5-580M Linux system, C11 achieved the highest measured throughput for every tested filter length. Its mean throughput across the four workloads was 68.98 MSamples/s, approximately 7.0% above C++20. Overlap-save (OLS) won in all twelve branch/workload combinations. All 360 tested configurations passed the benchmark's numerical checks.

## Test environment

- CPU: Intel Core i5-580M @ 2.67 GHz; x86-64 Linux.
- GCC and G++ 13.3.0; FFTW single precision 3.3.10.
- Optimization: `-O3 -march=native`; no explicit fast-math or LTO.
- Threads swept: 1, 2, 4; FFT lengths 256–8192 subject to FFT length >= twice the filter length.
- Direct FIR/SIMD, overlap-save and overlap-add; deterministic complex IQ inputs; 32,768 output samples per invocation.
- One warmup followed by three timed runs per configuration; minimum elapsed time reported. FFT planning excluded; thread creation included.
- Maximum absolute complex error threshold: 0.0002 against a double-precision accumulation reference.

## Tested source revisions

| Implementation | Branch | Commit |
|---|---|---|
| C11 | c11 | [fd9fec2](../../commit/fd9fec2d837ff4a9c8a5abdac67f2f3cee33dffa) |
| C++11 | cpp11 | [4349347](../../commit/4349347d01cfa4966b836bef82a61644dec1d3e5) |
| C++20 | main | [e7da869](../../commit/e7da86988391da51cd2c250f409eada24b03aa6c) |

## Results

Throughput in millions of complex output samples per second (higher is better). Each cell is the fastest numerically valid configuration for that implementation and filter length.

| FIR taps | C11 | C++11 | C++20 | C11 vs C++20 |
|---:|---:|---:|---:|---:|
| 32 | **90.4609** | 82.9526 | 84.5560 | +7.0% |
| 128 | **79.7865** | 68.8803 | 75.5810 | +5.6% |
| 512 | **58.7070** | 51.8262 | 52.4634 | +11.9% |
| 2048 | **46.9635** | 42.4496 | 45.2233 | +3.8% |
| Arithmetic mean | **68.9795** | 61.5272 | 64.4559 | +7.0% |

### Winning configurations

All entries use overlap-save. Values are FFT length / thread count.

| FIR taps | C11 | C++11 | C++20 |
|---:|---|---|---|
| 32 | 512 / 4 | 512 / 4 | 256 / 4 |
| 128 | 1024 / 4 | 1024 / 4 | 1024 / 4 |
| 512 | 2048 / 2 | 4096 / 4 | 1024 / 4 |
| 2048 | 4096 / 4 | 4096 / 4 | 4096 / 4 |

| Implementation | PASS | FAIL |
|---|---:|---:|
| C11 | 120 | 0 |
| C++11 | 120 | 0 |
| C++20 | 120 | 0 |

## Reproduction

Check out each source revision listed above separately. Install GCC/G++ and FFTW development files. From the corresponding source tree, run the applicable command:

```sh
# C11
gcc -std=c11 -O3 -march=native src/conv.c -lfftw3f -lm -pthread -o bench
# C++11
g++ -std=c++11 -O3 -march=native src/conv.cpp -lfftw3f -lm -pthread -o bench
# C++20
g++ -std=c++20 -O3 -march=native src/conv.cpp -lfftw3f -lm -pthread -o bench

./bench 4 > run.log
grep BEST run.log
```

The program also generates profile.csv.

## Interpretation and limitations

These are measured results for specific implementations, not evidence that the C11 language standard is inherently faster than C++. Differences in threading, compiler code generation, memory handling and autotuning may contribute. The arithmetic mean is an equally weighted descriptive summary, not a workload-weighted metric. Only one sequential sweep per branch was completed, in order C++20, C11, C++11; independent repetitions, randomized ordering and controlled CPU frequency/load are needed for robust statistical conclusions. No confidence intervals are claimed. Windows and other devices were not measured in this comparative run. Numerical PASS results apply only to the tested configurations.

The most promising next steps are repeated fixed-hardware measurements, matched-kernel comparisons and profiling of threading and FFT overhead.
