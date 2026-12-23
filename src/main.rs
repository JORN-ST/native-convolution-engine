mod report;
use native_convolution_engine::{FftMethod, FftWorkspace, Fir, Iq, MAX_THREADS, WorkerPool};
use std::error::Error;
use std::fs::File;
use std::io::{BufWriter, Write, stdout};
use std::process::ExitCode;
use std::time::Instant;

const N: usize = 32768;
const TOLERANCE: f64 = 0.0002;

#[derive(Clone, Copy)]
struct Measurement {
    method: &'static str,
    fft: usize,
    threads: usize,
    rate: f64,
    ns: [u64; 3],
    error: f64,
}

fn benchmark(
    method: &'static str,
    fft: usize,
    threads: usize,
    taps: usize,
    y: &mut [Iq],
    reference: &[Iq],
    mut run: impl FnMut(&mut [Iq]),
) -> Result<Measurement, std::io::Error> {
    run(y);
    let mut ns = [0u64; 3];
    for elapsed in &mut ns {
        let start = Instant::now();
        run(y);
        *elapsed = start.elapsed().as_nanos() as u64;
        if *elapsed == 0 {
            return Err(std::io::Error::other("Timer resolution too low"));
        }
    }
    let error = y.iter().zip(reference).fold(0.0_f64, |max_error, (a, b)| {
        let e = (f64::from(a.re) - f64::from(b.re)).hypot(f64::from(a.im) - f64::from(b.im));
        if e.is_finite() {
            max_error.max(e)
        } else {
            f64::INFINITY
        }
    });
    let best_ns = *ns.iter().min().unwrap() as f64;
    let rate = y.len() as f64 * 1000.0 / best_ns;
    let passed = error < TOLERANCE;
    let status = if passed { "PASS" } else { "FAIL" };
    println!(
        "M={taps} method={method} FFT={fft} threads={threads} ms={:.4} MSamples={rate:.4} err={error:.8e} {status}",
        best_ns / 1e6,
    );
    stdout().flush()?;
    Ok(Measurement {
        method,
        fft,
        threads,
        rate,
        ns,
        error,
    })
}

fn sweep(limit: usize, fir: &Fir) -> Result<bool, Box<dyn Error>> {
    let width = 1 << limit.ilog2();
    let mut workspace = FftWorkspace::default();
    let mut profile = BufWriter::new(File::create("profile.csv")?);
    writeln!(profile, "taps,method,fft,threads,MSamples,cpu_backend")?;
    println!("CPU backend: {}", fir.backend());
    println!("FFTW single-precision N={N}");
    let mut json = report::Report::new(
        BufWriter::new(File::create("benchmark.json")?),
        &fir.backend().to_string(),
        limit,
    )?;
    let mut pool = WorkerPool::new(width)?;
    let mut passed = true;

    for taps in [32, 128, 512, 2048] {
        let (xr, xi): (Vec<_>, Vec<_>) = (0..N + taps - 1)
            .map(|j| {
                let j = j as f32;
                (
                    (j * 0.031).sin() + 0.2 * (j * 0.117).cos(),
                    (j * 0.027).cos() - 0.15 * (j * 0.13).sin(),
                )
            })
            .unzip();
        let filter: Vec<_> = (0..taps as i32)
            .map(|k| Iq {
                re: ((k * 17 % 23) - 11) as f32 / (taps as f32 * 12.0),
                im: ((k * 13 % 19) - 9) as f32 / (taps as f32 * 10.0),
            })
            .collect();
        let reference: Vec<Iq> = (0..N)
            .map(|j| {
                let (mut re, mut im) = (0.0, 0.0);
                for (k, h) in filter.iter().enumerate() {
                    let r = f64::from(xr[j + k]);
                    let i = f64::from(xi[j + k]);
                    re += r * f64::from(h.re) - i * f64::from(h.im);
                    im += r * f64::from(h.im) + i * f64::from(h.re);
                }
                Iq {
                    re: re as f32,
                    im: im as f32,
                }
            })
            .collect();
        let mut y = vec![Iq::default(); N];

        let mut best: Option<Measurement> = None;
        let mut record = |result: Measurement| -> std::io::Result<()> {
            json.record(taps, &result)?;
            if result.error < TOLERANCE {
                if best.is_none_or(|value| result.rate > value.rate) {
                    best = Some(result);
                }
            } else {
                passed = false;
            }
            Ok(())
        };
        for threads in (0..=width.ilog2()).map(|k| 1 << k) {
            record(benchmark(
                "SIMD",
                0,
                threads,
                taps,
                &mut y,
                &reference,
                |y| {
                    fir.run_parallel(&mut pool, threads, &xr, &xi, &filter, y);
                },
            )?)?;
            for size in [256, 512, 1024, 2048, 4096, 8192]
                .into_iter()
                .filter(|&p| p >= 2 * taps)
            {
                let mut fft = workspace.prepare(&filter, size, threads)?;
                for (name, method) in [
                    ("OLS", FftMethod::OverlapSave),
                    ("OLA", FftMethod::OverlapAdd),
                ] {
                    record(benchmark(
                        name,
                        size,
                        threads,
                        taps,
                        &mut y,
                        &reference,
                        |y| {
                            fft.run(&mut pool, method, &xr, &xi, y);
                        },
                    )?)?;
                }
            }
        }
        let best = best.unwrap_or(Measurement {
            method: "",
            fft: 0,
            threads: 0,
            rate: 0.0,
            ns: [0; 3],
            error: f64::INFINITY,
        });
        println!(
            "BEST M={taps} method={} FFT={} threads={} rate={:.4}",
            best.method, best.fft, best.threads, best.rate
        );
        writeln!(
            profile,
            "{taps},{},{},{},{:.4},{}",
            best.method,
            best.fft,
            best.threads,
            best.rate,
            fir.backend()
        )?;
        profile.flush()?;
    }
    json.finish()?;
    Ok(passed)
}

fn main() -> ExitCode {
    let mut args = std::env::args_os().skip(1);
    let limit = args
        .next()
        .and_then(|value| value.to_str().and_then(|value| value.parse::<usize>().ok()))
        .filter(|value| (1..=MAX_THREADS).contains(value));
    let Some(limit) = limit.filter(|_| args.next().is_none()) else {
        eprintln!("Usage: native_convolution THREADS (1-64)");
        return ExitCode::from(2);
    };
    let requested = match std::env::var("NCE_CPU_BACKEND") {
        Ok(value) => Some(value),
        Err(std::env::VarError::NotPresent) => None,
        Err(error) => {
            eprintln!("Invalid NCE_CPU_BACKEND: {error}");
            return ExitCode::from(2);
        }
    };
    let fir = match Fir::select(requested.as_deref()) {
        Ok(fir) => fir,
        Err(error) => {
            eprintln!("{error}");
            return ExitCode::from(2);
        }
    };
    match sweep(limit, &fir) {
        Ok(true) => ExitCode::SUCCESS,
        Ok(false) => ExitCode::FAILURE,
        Err(error) => {
            eprintln!("{error}");
            ExitCode::FAILURE
        }
    }
}
