"""Validate the run and reconstruct profile.csv from benchmark.json (standard library)."""
import argparse
import csv
import json
import math
from pathlib import Path


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check(doc):
    require(doc["schema_version"] == "1.0", "unsupported schema version")
    require(doc["implementation"] in ("C11", "C++11", "C++20", "Rust"), "implementation")
    require(doc["samples"] == 32768 and doc["warmups"] == 1, "unexpected benchmark")
    require(doc["cpu_backend"] in ("scalar", "sse2", "avx2", "neon"), "backend")
    require(doc["precision"] == "FP32" and doc["timestamp_unix_s"] > 0, "metadata")
    require({"os", "arch", "kernel", "cpu_model", "logical_cpus", "memory_bytes"}
            <= doc["system"].keys(), "missing system metadata")
    require({"git_commit", "compiler", "options", "fftw_version"}
            <= doc["build"].keys(), "missing build metadata")
    limit = doc["thread_limit"]
    require(1 <= limit <= 64, "thread limit")
    expected = set()
    for taps in (32, 128, 512, 2048):
        for power in range(limit.bit_length()):
            threads = 1 << power
            expected.add((taps, "SIMD", 0, threads))
            for fft in (256, 512, 1024, 2048, 4096, 8192):
                if fft >= 2 * taps:
                    for method in ("OLS", "OLA"):
                        expected.add((taps, method, fft, threads))

    winners = {}
    for row in doc["measurements"]:
        key = tuple(row[k] for k in ("taps", "method", "fft", "threads"))
        require(key in expected, f"duplicate or unexpected configuration {key}")
        expected.remove(key)
        times = row["duration_ns"]
        require(len(times) == 3 and all(type(t) is int and t > 0 for t in times), key)
        lo, mid, hi = sorted(times)
        require((row["best_ns"], row["median_ns"], row["iqr_ns"]) ==
                (lo, mid, (hi - lo) / 2), f"bad statistics {key}")
        for field, ns in (("best_msps", lo), ("median_msps", mid)):
            require(math.isclose(row[field], doc["samples"] * 1000 / ns, rel_tol=1e-12), field)
        err = row["max_abs_error"]
        require(err is None or (math.isfinite(err) and err >= 0), key)
        require(row["passed"] is (err is not None and err < 0.0002), f"wrong verdict {key}")
        taps = row["taps"]
        if row["passed"] and (taps not in winners or lo < winners[taps]["best_ns"]):
            winners[taps] = row
    require(not expected, f"missing {len(expected)} configurations")
    require(len(winners) == 4, "one or more filters have no valid result")
    return winners


def profile(doc, winners):
    yield ["taps", "method", "fft", "threads", "MSamples", "cpu_backend"]
    fmt = ".6g" if doc["implementation"].startswith("C++") else ".4f"
    for taps, row in sorted(winners.items()):
        yield [str(taps), row["method"], str(row["fft"]), str(row["threads"]),
               format(row["best_msps"], fmt), doc["cpu_backend"]]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, nargs="?", default=Path("."))
    parser.add_argument("--export", type=Path, help="write a reconstructed CSV instead of checking it")
    args = parser.parse_args()
    doc = json.loads((args.directory / "benchmark.json").read_text(encoding="utf-8"))
    rows = list(profile(doc, check(doc)))
    if args.export:
        with args.export.open("x", newline="", encoding="utf-8") as out:
            csv.writer(out, lineterminator="\n").writerows(rows)
    else:
        with (args.directory / "profile.csv").open(newline="", encoding="utf-8") as src:
            require(list(csv.reader(src)) == rows, "profile.csv does not match JSON winners")
        require(all(r["passed"] for r in doc["measurements"]), "numerical failure")
    print(doc["implementation"], doc["cpu_backend"], len(doc["measurements"]), "configurations OK")


if __name__ == "__main__":
    main()
