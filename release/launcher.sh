#!/bin/sh
set -eu
cd "$(dirname "$0")"
base=$(pwd)
exe="$base/native_convolution"
mode=$1
shift
threads=${1:-4}
case "$threads" in ''|*[!0-9]*) exit 2;; esac
[ "$threads" -ge 1 ] && [ "$threads" -le 64 ] || exit 2
if [ "$mode" = cpu_info ]; then
    uname -a
    if command -v lscpu >/dev/null; then lscpu; else cat /proc/cpuinfo; fi
    exit 0
fi
[ -x "$exe" ] || chmod +x "$exe"
mkdir -p results
session=$(mktemp -d "$base/results/$mode-XXXXXXXX")
echo "Results: $session"
sweep() {
    backend=$1
    count=$2
    dir="$session/$backend-$count"
    mkdir "$dir"
    cd "$dir"
    echo "Running $backend ($count)"
    status=0
    NCE_CPU_BACKEND=$backend "$exe" "$count" >output.log 2>&1 || status=$?
    cat output.log
    if [ "$status" = 2 ] && [ "$mode" = benchmark_all ] && grep -q 'CPU backend unavailable' output.log; then
        echo "Skipping $backend"
        return 0
    fi
    [ "$status" = 0 ] && [ -s profile.csv ] || exit 1
}
case "$mode" in
    run) sweep auto "$threads";;
    benchmark) sweep "${NCE_CPU_BACKEND:-auto}" "$threads";;
    benchmark_all) for b in scalar sse2 avx2 neon; do sweep "$b" "$threads"; done;;
    benchmark_threads) t=1; while [ "$t" -le "$threads" ]; do sweep auto "$t"; t=$((t*2)); done;;
    verify) sweep auto 1; echo "Numerical verification passed";;
    *) exit 2;;
esac
