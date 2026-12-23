# Benchmark JSON 1.0

A successful CLI run writes one UTF-8 document to `benchmark.json` in the working directory. It also writes the existing `profile.csv`. Use a separate directory for each run. Both files are replaced on the next run. Check the exit status before ingesting a file. A numerical failure returns a nonzero status and retains diagnostic rows. An interrupted or failed write can leave a partial document.

## Read and validate

The [JSON Schema](benchmark.schema.json) describes the document. The shared [Python reader](../tests/check_report.py) checks the expected configuration grid, recalculates statistics and compares the winners with the CSV. From the repository root, pass the directory containing the results.

```sh
python3 tests/check_report.py results/run1
python3 tests/check_report.py results/run1 --export recovered.csv
```

The second command only needs the JSON file. It refuses to overwrite an existing export. Use Python 3.9+ with no additional dependencies. To validate field types against the schema as well, use a Draft 2020-12 validator.

## Data model

- `schema_version` identifies this interface independently of `engine_version`. The latter normalizes 0.2 to 0.2.0. Use the build revision to identify development snapshots.
- `timestamp_unix_s` is the run start in Unix seconds. `system` includes the OS, process architecture, kernel, CPU identifier, logical CPU count and physical memory in bytes. These are startup observations. No hostnames, usernames or network addresses are recorded.
- `build` records the Git revision available at build time, compiler, selected build options and FFTW library version. Build options describe the configuration, not the complete compiler invocation. A source archive may lack a Git revision. On Windows the FFTW data symbol is omitted for DLL compatibility. Unavailable fields are null. System text is normalized to printable ASCII.
- `samples` counts complex output samples. `cpu_backend` identifies direct FIR dispatch. FFTW selects its own kernels. `thread_limit` is the CLI argument. Each configuration requests a power of two up to this limit.
- `measurements` contains every tested combination of filter length, method, FFT size and thread count. SIMD denotes direct FIR even when the scalar backend is selected. Its FFT size is zero. There are 40 configurations per thread count.

One illustrative row with synthetic timing data:

```json
{
  "taps": 128, "method": "OLS", "fft": 512, "threads": 2,
  "duration_ns": [500000, 400000, 600000],
  "best_ns": 400000, "median_ns": 500000, "iqr_ns": 100000,
  "best_msps": 81.92, "median_msps": 65.536,
  "max_abs_error": 0.000001, "passed": true
}
```

One untimed warm-up precedes three timed calls. The durations preserve execution order. With three sorted values a, b, c the median is b and the interquartile range uses linear interpolation, (c − a) / 2. Throughput in millions of complex samples per second is `samples × 1000 / duration_ns`. Logging, validation and JSON writes occur outside the timed interval.

The final output of each configuration is compared with FP64 accumulation rounded to FP32. The maximum absolute complex error must be below 0.0002. A non-finite error is encoded as null with `passed=false`. The CSV winner for each filter is the passing configuration with the shortest single time. Ties keep the first result. Compare median timings across repeated runs for performance studies.
