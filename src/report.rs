//! JSON writer for benchmark runs. Only static keys and numbers enter format
//! strings directly. Metadata strings always pass through json_text.
use std::io::{self, Write};
use std::time::{SystemTime, UNIX_EPOCH};

fn json_text(s: &str) -> String {
    if s.is_empty() {
        return "null".into();
    }
    let mut result = String::from("\"");
    for c in s.chars() {
        if matches!(c, '"' | '\\') {
            result.push('\\');
        }
        result.push(if c.is_ascii_graphic() || c == ' ' {
            c
        } else {
            '?'
        });
    }
    result.push('"');
    result
}

#[cfg(not(windows))]
fn fftw_version() -> String {
    unsafe extern "C" {
        static fftwf_version: std::ffi::c_char;
    }
    // FFTW exports this as a process-lifetime, NUL-terminated char array.
    unsafe { std::ffi::CStr::from_ptr(&raw const fftwf_version) }
        .to_string_lossy()
        .into_owned()
}

#[cfg(windows)]
fn fftw_version() -> String {
    // Avoid importing a data symbol from a Windows FFTW DLL.
    String::new()
}

#[cfg(windows)]
fn system() -> (String, String, Option<u64>) {
    #[repr(C)]
    struct MemoryStatus {
        size: u32,
        load: u32,
        total_phys: u64,
        other: [u64; 6],
    }
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn GlobalMemoryStatusEx(status: *mut MemoryStatus) -> i32;
    }
    let mut status = MemoryStatus {
        size: std::mem::size_of::<MemoryStatus>() as u32,
        load: 0,
        total_phys: 0,
        other: [0; 6],
    };
    // SAFETY: size and field layout match MEMORYSTATUSEX.
    let ok = unsafe { GlobalMemoryStatusEx(&mut status) } != 0;
    (
        std::env::var("PROCESSOR_IDENTIFIER").unwrap_or_default(),
        String::new(),
        ok.then_some(status.total_phys),
    )
}

#[cfg(not(windows))]
fn system() -> (String, String, Option<u64>) {
    let info = std::fs::read_to_string("/proc/cpuinfo").unwrap_or_default();
    let cpu = info
        .lines()
        .filter_map(|line| line.split_once(':'))
        .find(|(k, _)| matches!(k.trim(), "model name" | "Hardware"))
        .map_or("", |(_, v)| v.trim())
        .to_owned();
    let kernel = std::fs::read_to_string("/proc/sys/kernel/osrelease").unwrap_or_default();
    let ram = std::fs::read_to_string("/proc/meminfo")
        .unwrap_or_default()
        .lines()
        .find_map(|line| line.strip_prefix("MemTotal:"))
        .and_then(|s| s.split_whitespace().next()?.parse::<u64>().ok())
        .map(|kb| kb * 1024);
    (cpu, kernel, ram)
}

pub struct Report<W: Write> {
    out: W,
    first: bool,
}

impl<W: Write> Report<W> {
    pub fn new(mut out: W, backend: &str, limit: usize) -> io::Result<Self> {
        let (cpu, kernel, memory) = system();
        // Hardware count, independent of the worker pool's affinity.
        #[cfg(any(target_os = "linux", target_os = "android"))]
        let online = std::fs::read_to_string("/proc/cpuinfo")
            .unwrap_or_default()
            .lines()
            .filter_map(|line| line.split_once(':'))
            .filter(|(k, _)| k.trim() == "processor")
            .count();
        #[cfg(not(any(target_os = "linux", target_os = "android")))]
        let online = 0;
        let cpus = std::num::NonZeroUsize::new(online)
            .or_else(|| std::thread::available_parallelism().ok())
            .map(|n| n.get());
        let os = std::env::consts::OS;
        let arch = std::env::consts::ARCH;
        let timestamp = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap_or_default()
            .as_secs();
        println!(
            "System: {os} {arch} | CPU: {} | logical CPUs: {} | RAM MiB: {}",
            if cpu.is_empty() { "unknown" } else { &cpu },
            cpus.unwrap_or(0),
            memory.unwrap_or(0) / 1048576
        );
        writeln!(
            out,
            r#"{{"schema_version":"1.0","engine_version":"{}","implementation":"Rust","timestamp_unix_s":{timestamp},"samples":{},"precision":"FP32","cpu_backend":{},"thread_limit":{limit},"warmups":1,"#,
            env!("CARGO_PKG_VERSION"),
            super::N,
            json_text(backend)
        )?;
        writeln!(
            out,
            r#""system":{{"os":"{os}","arch":"{arch}","kernel":{},"cpu_model":{},"logical_cpus":{},"memory_bytes":{}}},"#,
            json_text(kernel.trim()),
            json_text(&cpu),
            cpus.map_or_else(|| "null".to_owned(), |v| v.to_string()),
            memory.map_or_else(|| "null".to_owned(), |v| v.to_string())
        )?;
        writeln!(
            out,
            r#""build":{{"git_commit":{},"compiler":{},"options":{},"fftw_version":{}}},"measurements":["#,
            json_text(option_env!("NCE_GIT_COMMIT").unwrap_or("")),
            json_text(env!("NCE_COMPILER")),
            json_text(env!("NCE_BUILD_OPTIONS")),
            json_text(&fftw_version())
        )?;
        Ok(Self { out, first: true })
    }

    pub fn record(&mut self, taps: usize, m: &super::Measurement) -> io::Result<()> {
        if !self.first {
            writeln!(self.out, ",")?;
        }
        self.first = false;
        let [a, b, c] = m.ns;
        let mut sorted = m.ns;
        sorted.sort_unstable();
        let [lo, mid, hi] = sorted;
        let err = if m.error.is_finite() {
            m.error.to_string()
        } else {
            "null".into()
        };
        write!(
            self.out,
            r#"{{"taps":{taps},"method":"{}","fft":{},"threads":{},"duration_ns":[{a},{b},{c}],"best_ns":{lo},"median_ns":{mid},"iqr_ns":{},"best_msps":{},"median_msps":{},"max_abs_error":{err},"passed":{}}}"#,
            m.method,
            m.fft,
            m.threads,
            (hi - lo) as f64 / 2.0,
            m.rate,
            super::N as f64 * 1000.0 / mid as f64,
            m.error < super::TOLERANCE
        )
    }

    pub fn finish(mut self) -> io::Result<()> {
        writeln!(self.out, "\n]}}")?;
        self.out.flush()
    }
}
