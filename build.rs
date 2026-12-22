use std::env;

fn main() {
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
