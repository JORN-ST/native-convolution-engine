use native_convolution_engine::{Backend, FftMethod, FftWorkspace, Fir, Iq, WorkerPool};
use std::cell::Cell;
use std::panic::{AssertUnwindSafe, catch_unwind};

const TOLERANCE: f64 = 0.0002;

fn samples(n: usize, taps: usize, mode: usize) -> (Vec<f32>, Vec<f32>, Vec<Iq>) {
    let len = n + taps - 1;
    let (mut xr, mut xi) = (vec![0.0; len], vec![0.0; len]);
    if mode == 1 {
        xr[n / 2] = 1.0;
    } else if mode >= 2 {
        for j in 0..len {
            xr[j] = (j as f32 * 0.123).sin();
            xi[j] = if mode == 3 {
                (j as f32 * 0.19).cos()
            } else {
                0.0
            };
        }
    }
    let h = (0..taps)
        .map(|k| Iq {
            re: (k as f32 + 1.0).sin() / taps as f32,
            im: (k as f32 + 1.0).cos() / taps as f32,
        })
        .collect();
    (xr, xi, h)
}

fn reference(xr: &[f32], xi: &[f32], h: &[Iq], n: usize) -> Vec<(f64, f64)> {
    (0..n)
        .map(|j| {
            let (mut re, mut im) = (0.0_f64, 0.0_f64);
            for (k, h) in h.iter().enumerate() {
                let (r, i) = (f64::from(xr[j + k]), f64::from(xi[j + k]));
                re += r * f64::from(h.re) - i * f64::from(h.im);
                im += r * f64::from(h.im) + i * f64::from(h.re);
            }
            (re, im)
        })
        .collect()
}

fn compare(output: &[Iq], expected: &[(f64, f64)]) {
    assert_eq!(output.len(), expected.len());
    for (j, (&a, &(re, im))) in output.iter().zip(expected).enumerate() {
        let error = (f64::from(a.re) - re).hypot(f64::from(a.im) - im);
        assert!(
            error < TOLERANCE,
            "sample {j}: absolute complex error {error}"
        );
    }
}

#[test]
fn dispatch_contract_and_simd_tails() {
    assert_eq!(Fir::select(None).unwrap().backend(), Backend::best());
    assert_eq!(Fir::select(Some("")).unwrap().backend(), Backend::best());
    assert_eq!(
        Fir::select(Some("auto")).unwrap().backend(),
        Backend::best()
    );
    assert!(Fir::select(Some("invalid")).is_err());
    let sentinel = Iq {
        re: 123.0,
        im: -123.0,
    };
    for backend in Backend::ALL {
        let name = backend.to_string();
        if !backend.supported() {
            assert!(Fir::select(Some(&name)).is_err());
            assert!(Fir::new(backend).is_err());
            continue;
        }
        let fir = Fir::select(Some(&name)).unwrap();
        assert_eq!(fir.backend(), backend);
        for offset in [0, 3] {
            for n in [0, 1, 7, 8, 15, 16, 17, 31, 32, 33, 257] {
                for taps in [1, 7, 127] {
                    let (xr, xi, h) = samples(n + offset, taps, 3);
                    let mut y = vec![sentinel; offset + n + 1];
                    fir.run(&xr[offset..], &xi[offset..], &h, &mut y[offset..offset + n]);
                    compare(
                        &y[offset..offset + n],
                        &reference(&xr[offset..], &xi[offset..], &h, n),
                    );
                    assert!(y[..offset].iter().all(|&value| value == sentinel));
                    assert_eq!(y[offset + n], sentinel);
                }
            }
        }
    }
}

#[test]
fn fir_ols_and_ola_match_fp64_with_reused_workspaces() {
    let mut pool = WorkerPool::new(8).unwrap();
    let mut ws = FftWorkspace::default();
    let fir = Fir::select(Some("auto")).unwrap();
    for (size, taps, count) in [
        (256, 1, 257),
        (256, 7, 503),
        (256, 127, 131),
        (256, 128, 130),
        (256, 127, 390),
        (8192, 128, 32768),
        (1024, 512, 4106),
        (8192, 7, 5),
        (256, 1, 33),
    ] {
        for mode in 0..4 {
            let (xr, xi, h) = samples(count, taps, mode);
            let expected = reference(&xr, &xi, &h, count);
            let mut y = vec![Iq::default(); count];
            for threads in [1, 3, 8] {
                fir.run_parallel(&mut pool, threads, &xr, &xi, &h, &mut y);
                compare(&y, &expected);
                let mut fft = ws.prepare(&h, size, threads).unwrap();
                for method in [
                    FftMethod::OverlapAdd,
                    FftMethod::OverlapSave,
                    FftMethod::OverlapAdd,
                ] {
                    fft.run(&mut pool, method, &xr, &xi, &mut y);
                    compare(&y, &expected);
                }
            }
        }
    }
}

#[test]
fn workers_keep_state_across_2048_dispatches() {
    thread_local! { static CALLS: Cell<usize> = const { Cell::new(0) }; }
    let mut pool = WorkerPool::new(8).unwrap();
    let mut observed = [0; 8];
    let mut expected = [0; 8];
    for step in 0..2048 {
        let active = 1 + step * 5 % 8;
        pool.run(&mut observed[..active], |_, count| {
            CALLS.with(|calls| {
                calls.set(calls.get() + 1);
                *count = calls.get();
            })
        });
        for count in &mut expected[..active] {
            *count += 1;
        }
        assert_eq!(observed, expected);
    }
}

#[test]
fn callback_panic_waits_for_helpers_and_pool_can_be_reused() {
    let mut pool = WorkerPool::new(4).unwrap();
    let mut observed = [0; 4];
    for failing_lane in [0, 2] {
        let result = catch_unwind(AssertUnwindSafe(|| {
            pool.run(&mut observed, |lane, value| {
                *value += 1;
                assert_ne!(lane, failing_lane);
            });
        }));
        assert!(result.is_err());
    }
    pool.run(&mut observed, |_, value| *value += 1);
    assert_eq!(observed, [3; 4]);
}

#[test]
fn invalid_fft_configuration_is_rejected() {
    let mut ws = FftWorkspace::default();
    assert!(ws.prepare(&[], 256, 1).is_err());
    assert!(ws.prepare(&[Iq::default(); 129], 256, 1).is_err());
    assert!(ws.prepare(&[Iq::default()], 333, 1).is_err());
    assert!(ws.prepare(&[Iq::default()], 256, 0).is_err());
}
