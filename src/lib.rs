mod affinity;
mod cpu;
mod fft;
mod pool;

pub use cpu::{Backend, Fir};
pub use fft::{FftError, FftMethod, FftWorkspace, PreparedFft};
pub use pool::{MAX_THREADS, WorkerPool};

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Iq {
    pub re: f32,
    pub im: f32,
}

impl Iq {
    pub(crate) fn multiply(self, rhs: Self) -> Self {
        Self {
            re: self.re * rhs.re - self.im * rhs.im,
            im: self.re * rhs.im + self.im * rhs.re,
        }
    }

    pub(crate) fn scale(self, factor: f32) -> Self {
        Self {
            re: self.re * factor,
            im: self.im * factor,
        }
    }

    pub(crate) fn add_assign(&mut self, rhs: Self) {
        self.re += rhs.re;
        self.im += rhs.im;
    }
}

pub(crate) fn inputs<'a>(
    xr: &'a [f32],
    xi: &'a [f32],
    taps: usize,
    outputs: usize,
) -> (&'a [f32], &'a [f32]) {
    assert!(taps > 0, "FIR filter must have at least one tap");
    let needed = outputs
        .checked_add(taps - 1)
        .expect("input length overflow");
    assert!(xr.len() >= needed && xi.len() >= needed, "short IQ input");
    (&xr[..needed], &xi[..needed])
}
