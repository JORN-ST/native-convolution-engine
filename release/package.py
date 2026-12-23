from pathlib import Path
import shutil
import subprocess as sp
import sys
import zipfile

platform = sys.argv[1]
windows = platform.startswith("windows")
android = platform.startswith("android")
for name in ("cpp", "rust"):
    path = Path("staging") / name
    title = ("NCE-Rust" if name == "rust" else "NCE") + "-0.2-alpha.1-" + platform
    tag = ("rust-" if name == "rust" else "") + "v0.2-alpha.1"
    common = "launcher.ps1" if windows else "launcher.sh"
    shutil.copy2(Path("release")/common, path/common)
    for mode in ("run","benchmark","benchmark_all","benchmark_threads","verify","cpu_info"):
        if windows:
            (path/(mode+".bat")).write_text('@echo off\npowershell.exe -NoProfile -File "%~dp0launcher.ps1" '+mode+' %*\nexit /b %errorlevel%\n')
        else:
            wrapper = path / (mode+".sh")
            wrapper.write_text('#!/bin/sh\nexec sh "$(dirname "$0")/launcher.sh" '+mode+' "$@"\n')
            wrapper.chmod(0o755)
    shutil.copy2("release/USAGE.md", path/"README.md")
    (path/"THIRD_PARTY_NOTICES.md").write_text(
        f"{title}\n\nNative Convolution Engine (GPL-3.0-only). Source and rebuild scripts:\n"
        f"https://github.com/JORN-ST/native-convolution-engine/releases/tag/{tag}\n"
        "FFTW 3.3.10, single precision, statically linked. See FFTW-COPYRIGHT.txt and FFTW-COPYING.txt. "
        "The full FFTW source is distributed alongside these binaries.\n")
    folder = Path("dist") / name
    folder.mkdir(parents=True, exist_ok=True)
    if windows or android:
        archive = folder / (title+".zip")
        with zipfile.ZipFile(archive,"w",zipfile.ZIP_DEFLATED) as z:
            for file in path.iterdir():
                z.write(file, title+"/"+file.name)
        shutil.unpack_archive(archive, "check")
    else:
        import tarfile
        archive = folder / (title+".tar.gz")
        with tarfile.open(archive, "w:gz") as z:
            z.add(path, arcname=title)
        shutil.unpack_archive(archive, "check")
    check = Path("check") / title
    if android:
        sp.run(["sh","-n",check/common],check=True)
    else:
        cmd = ["cmd","/c","verify.bat"] if windows else ["sh","verify.sh"]
        sp.run(cmd, check=True, cwd=check)
        profiles = list(check.glob("results/*/*/profile.csv"))
        if len(profiles)!=1 or len(profiles[0].read_text().splitlines())!=5:
            sys.exit("Missing benchmark records")
