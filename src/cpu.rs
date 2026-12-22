use crate::{Iq, MAX_THREADS, WorkerPool, inputs};
use std::fmt;

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Backend {
    Scalar,
    Sse2,
    Avx2,
    Neon,
}

impl Backend {
    pub const ALL: [Self; 4] = [Self::Scalar, Self::Sse2, Self::Avx2, Self::Neon];

    pub fn supported(self) -> bool {
        match self {
            Self::Scalar => true,
            Self::Sse2 => cfg!(target_arch = "x86_64"),
            Self::Avx2 => avx2_available(),
            Self::Neon => neon_available(),
        }
    }

    pub fn best() -> Self {
        [Self::Avx2, Self::Neon, Self::Sse2]
            .into_iter()
            .find(|backend| backend.supported())
            .unwrap_or(Self::Scalar)
    }
}

impl fmt::Display for Backend {
    fn fmt(&self, out: &mut fmt::Formatter<'_>) -> fmt::Result {
        out.write_str(match self {
            Self::Scalar => "scalar",
            Self::Sse2 => "sse2",
            Self::Avx2 => "avx2",
            Self::Neon => "neon",
        })
    }
}

fn avx2_available() -> bool {
    #[cfg(all(target_arch = "x86_64", feature = "avx2"))]
    return std::is_x86_feature_detected!("avx2") && std::is_x86_feature_detected!("fma");
    #[cfg(not(all(target_arch = "x86_64", feature = "avx2")))]
    false
}

fn neon_available() -> bool {
    #[cfg(target_arch = "aarch64")]
    return std::arch::is_aarch64_feature_detected!("neon");
    #[cfg(not(target_arch = "aarch64"))]
    false
}

type Kernel = unsafe fn(&[f32], &[f32], &[Iq], &mut [Iq]);

/// A runtime-selected forward-window complex FIR kernel.
pub struct Fir {
    backend: Backend,
    kernel: Kernel,
}

impl Fir {
    pub fn select(requested: Option<&str>) -> Result<Self, String> {
        let backend = match requested {
            None | Some("" | "auto") => Backend::best(),
            Some(name) => Backend::ALL
                .into_iter()
                .find(|backend| backend.to_string() == name)
                .ok_or_else(|| format!("Unknown CPU backend: {name}"))?,
        };
        Self::new(backend)
    }

    pub fn new(backend: Backend) -> Result<Self, String> {
        if !backend.supported() {
            return Err(format!("CPU backend unavailable: {backend}"));
        }
        let kernel: Kernel = match backend {
            Backend::Scalar => scalar,
            #[cfg(target_arch = "x86_64")]
            Backend::Sse2 => sse2,
            #[cfg(all(target_arch = "x86_64", feature = "avx2"))]
            Backend::Avx2 => avx2,
            #[cfg(target_arch = "aarch64")]
            Backend::Neon => neon,
            _ => return Err(format!("CPU backend unavailable: {backend}")),
        };
        Ok(Self { backend, kernel })
    }

    pub fn backend(&self) -> Backend {
        self.backend
    }

    pub fn run(&self, xr: &[f32], xi: &[f32], filter: &[Iq], y: &mut [Iq]) {
        let (xr, xi) = inputs(xr, xi, filter.len(), y.len());
        // SAFETY: selection verified the ISA and inputs checked the extent.
        unsafe { (self.kernel)(xr, xi, filter, y) };
    }

    pub fn run_parallel(
        &self,
        pool: &mut WorkerPool,
        threads: usize,
        xr: &[f32],
        xi: &[f32],
        filter: &[Iq],
        y: &mut [Iq],
    ) {
        assert!(
            (1..=pool.width()).contains(&threads),
            "invalid FIR thread count"
        );
        if y.is_empty() || threads == 1 {
            self.run(xr, xi, filter, y);
            return;
        }
        let (xr, xi) = inputs(xr, xi, filter.len(), y.len());
        let n = y.len();
        let groups = n.div_ceil(16);
        let active = threads.min(groups);
        let mut tail = y;
        let mut start = 0;
        let mut jobs: [(usize, &mut [Iq]); MAX_THREADS] = std::array::from_fn(|lane| {
            if lane >= active {
                return (0, &mut [] as &mut [Iq]);
            }
            let end = ((lane + 1) * groups / active * 16).min(n);
            let block = std::mem::take(&mut tail).split_at_mut(end - start);
            tail = block.1;
            let position = start;
            start = end;
            (position, block.0)
        });
        pool.run(&mut jobs[..active], |_, (start, output)| {
            // SAFETY: selection verified the ISA. Each chunk has enough input
            // remaining for all its outputs and owns its output samples.
            unsafe { (self.kernel)(&xr[*start..], &xi[*start..], filter, output) };
        });
    }
}

fn scalar(xr: &[f32], xi: &[f32], filter: &[Iq], y: &mut [Iq]) {
    for (j, out) in y.iter_mut().enumerate() {
        let mut re = 0.0;
        let mut im = 0.0;
        for ((&r, &i), h) in xr[j..].iter().zip(&xi[j..]).zip(filter) {
            re += r * h.re;
            re -= i * h.im;
            im += r * h.im;
            im += i * h.re;
        }
        *out = Iq { re, im };
    }
}

#[cfg(target_arch = "x86_64")]
#[target_feature(enable = "sse2")]
unsafe fn sse2(xr: &[f32], xi: &[f32], filter: &[Iq], y: &mut [Iq]) {
    use std::arch::x86_64::*;
    const LANES: usize = 4;
    const BLOCK: usize = 2 * LANES;
    let end = y.len() / BLOCK * BLOCK;
    let mut chunks = y.chunks_exact_mut(BLOCK);
    // SAFETY: dispatch verified the ISA. Full output blocks and the validated
    // input halo cover every load; stack arrays cover each unaligned store.
    unsafe {
        for (block, y) in chunks.by_ref().enumerate() {
            let start = block * BLOCK;
            let mut re = [_mm_setzero_ps(); 2];
            let mut im = re;
            for (tap, h) in filter.iter().enumerate() {
                let ar = _mm_set1_ps(h.re);
                let ai = _mm_set1_ps(h.im);
                for group in 0..2 {
                    let j = start + tap + group * LANES;
                    // SAFETY: complete output block and validated input halo cover the loads.
                    let (r, i) = {
                        (
                            _mm_loadu_ps(xr.as_ptr().add(j)),
                            _mm_loadu_ps(xi.as_ptr().add(j)),
                        )
                    };
                    re[group] =
                        _mm_sub_ps(_mm_add_ps(re[group], _mm_mul_ps(r, ar)), _mm_mul_ps(i, ai));
                    im[group] =
                        _mm_add_ps(_mm_add_ps(im[group], _mm_mul_ps(r, ai)), _mm_mul_ps(i, ar));
                }
            }
            for group in 0..2 {
                let mut r = [0.0; LANES];
                let mut i = [0.0; LANES];
                // SAFETY: the unaligned stores each write exactly LANES floats.
                {
                    _mm_storeu_ps(r.as_mut_ptr(), re[group]);
                    _mm_storeu_ps(i.as_mut_ptr(), im[group]);
                }
                for lane in 0..LANES {
                    y[group * LANES + lane] = Iq {
                        re: r[lane],
                        im: i[lane],
                    };
                }
            }
        }
    }
    scalar(&xr[end..], &xi[end..], filter, chunks.into_remainder());
}

#[cfg(all(target_arch = "x86_64", feature = "avx2"))]
#[target_feature(enable = "avx2,fma")]
unsafe fn avx2(xr: &[f32], xi: &[f32], filter: &[Iq], y: &mut [Iq]) {
    use std::arch::x86_64::*;
    const LANES: usize = 8;
    const BLOCK: usize = 2 * LANES;
    let end = y.len() / BLOCK * BLOCK;
    let mut chunks = y.chunks_exact_mut(BLOCK);
    // SAFETY: dispatch verified the ISA. Full output blocks and the validated
    // input halo cover every load; stack arrays cover each unaligned store.
    unsafe {
        for (block, y) in chunks.by_ref().enumerate() {
            let start = block * BLOCK;
            let mut re = [_mm256_setzero_ps(); 2];
            let mut im = re;
            for (tap, h) in filter.iter().enumerate() {
                let ar = _mm256_set1_ps(h.re);
                let ai = _mm256_set1_ps(h.im);
                for group in 0..2 {
                    let j = start + tap + group * LANES;
                    // SAFETY: complete output block and validated input halo cover the loads.
                    let (r, i) = {
                        (
                            _mm256_loadu_ps(xr.as_ptr().add(j)),
                            _mm256_loadu_ps(xi.as_ptr().add(j)),
                        )
                    };
                    re[group] = _mm256_fnmadd_ps(i, ai, _mm256_fmadd_ps(r, ar, re[group]));
                    im[group] = _mm256_fmadd_ps(i, ar, _mm256_fmadd_ps(r, ai, im[group]));
                }
            }
            for group in 0..2 {
                let mut r = [0.0; LANES];
                let mut i = [0.0; LANES];
                // SAFETY: the unaligned stores each write exactly LANES floats.
                {
                    _mm256_storeu_ps(r.as_mut_ptr(), re[group]);
                    _mm256_storeu_ps(i.as_mut_ptr(), im[group]);
                }
                for lane in 0..LANES {
                    y[group * LANES + lane] = Iq {
                        re: r[lane],
                        im: i[lane],
                    };
                }
            }
        }
    }
    scalar(&xr[end..], &xi[end..], filter, chunks.into_remainder());
}

#[cfg(target_arch = "aarch64")]
#[target_feature(enable = "neon")]
unsafe fn neon(xr: &[f32], xi: &[f32], filter: &[Iq], y: &mut [Iq]) {
    use std::arch::aarch64::*;
    const LANES: usize = 4;
    const BLOCK: usize = 2 * LANES;
    let end = y.len() / BLOCK * BLOCK;
    let mut chunks = y.chunks_exact_mut(BLOCK);
    // SAFETY: dispatch verified the ISA. Full output blocks and the validated
    // input halo cover every load; stack arrays cover each unaligned store.
    unsafe {
        for (block, y) in chunks.by_ref().enumerate() {
            let start = block * BLOCK;
            let mut re = [vdupq_n_f32(0.0); 2];
            let mut im = re;
            for (tap, h) in filter.iter().enumerate() {
                let ar = vdupq_n_f32(h.re);
                let ai = vdupq_n_f32(h.im);
                for group in 0..2 {
                    let j = start + tap + group * LANES;
                    // SAFETY: complete output block and validated input halo cover the loads.
                    let (r, i) = { (vld1q_f32(xr.as_ptr().add(j)), vld1q_f32(xi.as_ptr().add(j))) };
                    re[group] = vfmsq_f32(vfmaq_f32(re[group], r, ar), i, ai);
                    im[group] = vfmaq_f32(vfmaq_f32(im[group], r, ai), i, ar);
                }
            }
            for group in 0..2 {
                let mut r = [0.0; LANES];
                let mut i = [0.0; LANES];
                // SAFETY: each store writes exactly LANES floats to a valid buffer.
                {
                    vst1q_f32(r.as_mut_ptr(), re[group]);
                    vst1q_f32(i.as_mut_ptr(), im[group]);
                }
                for lane in 0..LANES {
                    y[group * LANES + lane] = Iq {
                        re: r[lane],
                        im: i[lane],
                    };
                }
            }
        }
    }
    scalar(&xr[end..], &xi[end..], filter, chunks.into_remainder());
}
