use std::env;

fn main() {
    build_info();
    for name in ["FFTW3F_LIB_DIR", "FFTW3F_LIB_NAME", "FFTW3F_STATIC"] {
        println!("cargo:rerun-if-env-changed={name}");
    }
    if let Some(dir) = env::var_os("FFTW3F_LIB_DIR") {
        println!("cargo:rustc-link-search=native={}", dir.to_string_lossy());
    }
    let kind = if env::var_os("FFTW3F_STATIC").as_deref() == Some("1".as_ref()) {
        "static"
    } else {
        "dylib"
    };
    let name = env::var("FFTW3F_LIB_NAME").unwrap_or_else(|_| "fftw3f".into());
    println!("cargo:rustc-link-lib={kind}={name}");
}

fn build_info() {
    use std::process::Command;
    let compiler = Command::new(env::var_os("RUSTC").unwrap())
        .arg("--version")
        .output()
        .unwrap();
    println!(
        "cargo:rustc-env=NCE_COMPILER={}",
        String::from_utf8_lossy(&compiler.stdout).trim()
    );
    println!(
        "cargo:rustc-env=NCE_BUILD_OPTIONS=profile={},opt-level={},avx2={},fftw-static={}",
        env::var("PROFILE").unwrap(),
        env::var("OPT_LEVEL").unwrap(),
        env::var_os("CARGO_FEATURE_AVX2").is_some(),
        env::var("FFTW3F_STATIC").is_ok_and(|s| s == "1")
    );
    if !std::path::Path::new(".git").exists() {
        return;
    }
    let git = |args: &[&str]| -> Option<String> {
        let o = Command::new("git").args(args).output().ok()?;
        o.status
            .success()
            .then(|| String::from_utf8_lossy(&o.stdout).trim().to_owned())
    };
    if let Some(rev) = git(&["rev-parse", "--verify", "HEAD"]) {
        println!("cargo:rustc-env=NCE_GIT_COMMIT={rev}");
    }
    for reference in [
        Some(String::from("HEAD")),
        git(&["symbolic-ref", "-q", "HEAD"]),
    ]
    .into_iter()
    .flatten()
    {
        if let Some(file) = git(&["rev-parse", "--git-path", &reference]) {
            if std::path::Path::new(&file).exists() {
                println!("cargo:rerun-if-changed={file}");
            }
        }
    }
}
