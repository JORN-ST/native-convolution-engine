# Native Convolution Engine 0.2 Alpha 1

Extract to a writable directory. Use a terminal to see the results. FFTW is linked
statically. OS libraries are still required. Windows x64 targets Windows 10/11.
Linux builds target Ubuntu 22.04 or compatible systems, x86-64 or AArch64.
Android packages are CLI programs for API 24+, not APKs. In Termux, extract
under $HOME (shared storage may prevent execution). Use armv7 for a 32-bit
ARM userland even on a 64-bit CPU. ARMv7 uses scalar FIR.

| Task | Windows (cmd, PowerShell scripts enabled) | Linux / Android |
| --- | --- | --- |
| Auto-select FIR, up to 4 threads | run.bat 4 | sh run.sh 4 |
| Use NCE_CPU_BACKEND or auto | benchmark.bat 4 | sh benchmark.sh 4 |
| Compare supported kernels | benchmark_all.bat 4 | sh benchmark_all.sh 4 |
| Sweep powers of two up to 8 | benchmark_threads.bat 8 | sh benchmark_threads.sh 8 |
| Check against FP64, single thread | verify.bat | sh verify.sh |
| System CPU details | cpu_info.bat | sh cpu_info.sh |

Each sweep creates a separate directory under results with output.log and
profile.csv. The program checks numerical errors during the benchmark.
The thread limit is 1–64 (default 4). To bypass launchers, run
native_convolution.exe 4 or ./native_convolution 4 in a writable folder.
Direct runs replace profile.csv in the current directory. On Android first
run chmod +x native_convolution if necessary. Check dependencies.txt for
the binary inspection. Desktop builds run native tests and an extracted
package check. Android ARM binaries are cross-compiled and inspected only.
