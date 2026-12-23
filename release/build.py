"""Build the two tagged engines against the same single-precision FFTW archive."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys

platform = sys.argv[1]
windows = platform == "windows-x64"
android = platform.startswith("android-")
root = Path.cwd()
archive = Path("fftw-3.3.10.tar.gz")
prefix = root / "deps"
env = os.environ.copy()
suffix = ".exe" if windows else ""
binary = "native_convolution" + suffix

def run(*args, cwd=root):
    print("+", *args, flush=True)
    sp.run(args, cwd=cwd, env=env, check=True)

def cmake(src, build, *options):
    run("cmake", "-S", src, "-B", build, "-DCMAKE_BUILD_TYPE=Release",
        "-DCMAKE_POLICY_VERSION_MINIMUM=3.5", *options)
    run("cmake", "--build", build, "--config", "Release", "--parallel", "4")

run("curl", "-fsSL", "--retry", "4", "-o", archive, "https://www.fftw.org/" + archive.name)
if hashlib.sha256(archive.read_bytes()).hexdigest() != "56c932549852cddcfafdab3820b0200c7742675be92179e59e6215b340e26467":
    sys.exit("Unexpected FFTW source digest")
run("tar", "-xzf", archive)
src = Path("fftw-3.3.10")
flags = []
cargo = ["--locked", "--release"]
rust_out = Path("rust/target")
if windows:
    flags = ["-A", "x64", "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded"]
    env["RUSTFLAGS"] = "-C target-feature=+crt-static"
    cmake(src, "fft-build", *flags, "-DCMAKE_POLICY_DEFAULT_CMP0091=NEW",
          "-DBUILD_SHARED_LIBS=OFF", "-DENABLE_FLOAT=ON", "-DBUILD_TESTS=OFF",
          "-DCMAKE_INSTALL_PREFIX=" + prefix.as_posix())
    run("cmake", "--install", "fft-build", "--config", "Release")
else:
    opts = []
    if android:
        arm64 = platform.endswith("arm64")
        abi, host, target, rust = (("arm64-v8a", "aarch64-linux-android", "aarch64-linux-android", "aarch64-linux-android")
            if arm64 else ("armeabi-v7a", "arm-linux-androideabi", "armv7a-linux-androideabi", "armv7-linux-androideabi"))
        ndk = Path(env["ANDROID_HOME"]) / "ndk/27.2.12479018"
        if not ndk.exists():
            run(Path(env["ANDROID_HOME"]) / "cmdline-tools/latest/bin/sdkmanager", "ndk;27.2.12479018")
        tools = ndk / "toolchains/llvm/prebuilt/linux-x86_64/bin"
        cc = str(tools / (target + "24-clang"))
        env.update(CC=cc, AR=str(tools/"llvm-ar"), RANLIB=str(tools/"llvm-ranlib"))
        opts = ["--host=" + host, "--build=x86_64-linux-gnu"]
        flags = ["-DCMAKE_TOOLCHAIN_FILE=" + str(ndk / "build/cmake/android.toolchain.cmake"),
                 "-DANDROID_ABI=" + abi, "-DANDROID_PLATFORM=android-24", "-DANDROID_STL=c++_static",
                 "-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON", "-DBUILD_TESTING=OFF"]
        run("rustup", "target", "add", rust)
        env["CARGO_TARGET_" + rust.upper().replace("-", "_") + "_LINKER"] = cc
        env["RUSTFLAGS"] = "-C link-arg=-Wl,-z,max-page-size=16384"
        cargo += ["--target", rust]
        rust_out /= rust
    env["CFLAGS"] = "-O3 -fPIC"
    run("./configure", "--prefix=" + str(prefix), "--enable-float", "--enable-static",
        "--disable-shared", "--disable-fortran", *opts, cwd=src)
    run("make", "-j4", cwd=src)
    run("make", "install", cwd=src)
    for key in ("CC", "AR", "RANLIB", "CFLAGS"):
        env.pop(key, None)
lib = prefix / "lib" / ("fftw3f.lib" if windows else "libfftw3f.a")
if not lib.is_file():
    sys.exit(str(list(prefix.rglob("*fftw*"))))
env.update(FFTW3F_STATIC="1", FFTW3F_LIB_DIR=str(lib.parent))
cmake("cpp", "build", *flags, "-DNCE_NATIVE=OFF", "-DFFTW3F_LIBRARY=" + lib.as_posix(),
      "-DFFTW3_INCLUDE_DIR=" + (prefix/"include").as_posix())
run("cargo", "build", *cargo, cwd="rust")
if not android:
    run("ctest", "--test-dir", "build", "-C", "Release", "--output-on-failure")
    run("cargo", "test", *cargo, cwd="rust")
for name, path in [("cpp", Path("build/Release" if windows else "build")), ("rust", rust_out / "release")]:
    exe = path / binary
    if windows:
        dump = sorted(Path("C:/Program Files/Microsoft Visual Studio/2022").glob("*/VC/Tools/MSVC/*/bin/Hostx64/x64/dumpbin.exe"))[-1]
        info = sp.check_output([dump, "/dependents", exe], text=True)
    else:
        info = sp.check_output(["readelf", "-h", "-d", exe], text=True)
        expected = {"linux-x64":"X86-64","linux-arm64":"AArch64","android-arm64":"AArch64","android-armv7":"ARM"}[platform]
        if expected not in info or "libc++_shared" in info:
            sys.exit(info)
    print(info)
    if "fftw" in info.lower():
        sys.exit("Unexpected dynamic FFTW dependency")
    out = Path("staging") / name
    out.mkdir(parents=True, exist_ok=True)
    shutil.copy2(exe, out / binary)
    (out/"dependencies.txt").write_text(info)
    shutil.copy2(src/"COPYING", out/"FFTW-COPYING.txt")
    shutil.copy2(src/"COPYRIGHT", out/"FFTW-COPYRIGHT.txt")
    shutil.copy2(Path(name)/"LICENSE", out/"LICENSE")
