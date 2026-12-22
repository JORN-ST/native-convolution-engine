use crate::{Iq, MAX_THREADS, WorkerPool, inputs};
use std::ffi::{c_int, c_uint, c_void};
use std::fmt;
use std::ptr::NonNull;
use std::slice;
use std::sync::Mutex;

const MIN_FFT: usize = 256;
const MAX_FFT: usize = 8192;
const FFT_SIZES: usize = 6;
const FFTW_ESTIMATE: c_uint = 1 << 6;
static PLANNER: Mutex<()> = Mutex::new(());

unsafe extern "C" {
    fn fftwf_alloc_complex(n: usize) -> *mut Iq;
    fn fftwf_free(data: *mut c_void);
    fn fftwf_plan_dft_1d(
        n: c_int,
        input: *mut Iq,
        output: *mut Iq,
        sign: c_int,
        flags: c_uint,
    ) -> *mut c_void;
    fn fftwf_execute(plan: *const c_void);
    fn fftwf_destroy_plan(plan: *mut c_void);
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum FftMethod {
    OverlapSave,
    OverlapAdd,
}

#[derive(Debug)]
pub enum FftError {
    Configuration,
    Allocation,
    Planning,
}

impl fmt::Display for FftError {
    fn fmt(&self, out: &mut fmt::Formatter<'_>) -> fmt::Result {
        out.write_str(match self {
            Self::Configuration => "invalid FFT size, tap count, or thread count",
            Self::Allocation => "FFTW buffer allocation failed",
            Self::Planning => "FFTW plan creation failed",
        })
    }
}

impl std::error::Error for FftError {}

struct Buffer(NonNull<Iq>);

// SAFETY: owns its FFTW allocation exclusively; all access requires &mut self.
unsafe impl Send for Buffer {}

impl Buffer {
    fn new() -> Result<Self, FftError> {
        // SAFETY: FFTW allocates storage for MAX_FFT C-layout complex values.
        let ptr =
            NonNull::new(unsafe { fftwf_alloc_complex(MAX_FFT) }).ok_or(FftError::Allocation)?;
        // SAFETY: the allocation has MAX_FFT elements and all-zero floats are valid.
        unsafe { ptr.as_ptr().write_bytes(0, MAX_FFT) };
        Ok(Self(ptr))
    }

    fn slice(&mut self, n: usize) -> &mut [Iq] {
        assert!(n <= MAX_FFT);
        // SAFETY: this exclusive borrow covers a fully initialized prefix.
        unsafe { slice::from_raw_parts_mut(self.0.as_ptr(), n) }
    }
}

impl Drop for Buffer {
    fn drop(&mut self) {
        // SAFETY: this pointer came from FFTW and is freed exactly once.
        unsafe { fftwf_free(self.0.as_ptr().cast()) };
    }
}

struct Plan(NonNull<c_void>);

// SAFETY: a plan is used only by the owner of its lane and bound buffer.
// FFTW executes independent plans concurrently; planning and destruction are serialized.
unsafe impl Send for Plan {}

impl Plan {
    fn new(n: usize, data: &mut Buffer, sign: c_int) -> Result<Self, FftError> {
        let _lock = PLANNER.lock().unwrap();
        let data = data.0.as_ptr();
        // SAFETY: the initialized in-place buffer spans n samples. The lane
        // keeps it alive at a stable address until after the plan is destroyed.
        let plan = unsafe { fftwf_plan_dft_1d(n as c_int, data, data, sign, FFTW_ESTIMATE) };
        NonNull::new(plan).map(Self).ok_or(FftError::Planning)
    }

    unsafe fn execute(&mut self) {
        // SAFETY: caller owns the lane and has ended all buffer slice borrows.
        unsafe { fftwf_execute(self.0.as_ptr()) };
    }
}

impl Drop for Plan {
    fn drop(&mut self) {
        let _lock = PLANNER.lock().unwrap();
        // SAFETY: the exclusive plan is valid and destroyed exactly once.
        unsafe { fftwf_destroy_plan(self.0.as_ptr()) };
    }
}

struct Lane {
    // Drop plans before the buffer to which they are bound.
    plans: [Option<(Plan, Plan)>; FFT_SIZES],
    data: Buffer,
    edge: Vec<Iq>,
}

impl Lane {
    fn new(helper: bool) -> Result<Self, FftError> {
        Ok(Self {
            plans: std::array::from_fn(|_| None),
            data: Buffer::new()?,
            edge: if helper {
                vec![Iq::default(); MAX_FFT / 2]
            } else {
                Vec::new()
            },
        })
    }

    fn prepare(&mut self, slot: usize, size: usize) -> Result<(), FftError> {
        if self.plans[slot].is_none() {
            let forward = Plan::new(size, &mut self.data, -1)?;
            let inverse = Plan::new(size, &mut self.data, 1)?;
            self.plans[slot] = Some((forward, inverse));
        }
        Ok(())
    }

    fn forward(&mut self, slot: usize) {
        // SAFETY: lane preparation bound the plan to this lane's exclusive buffer.
        unsafe { self.plans[slot].as_mut().unwrap().0.execute() };
    }

    fn inverse(&mut self, slot: usize) {
        // SAFETY: lane preparation bound the plan to this lane's exclusive buffer.
        unsafe { self.plans[slot].as_mut().unwrap().1.execute() };
    }

    fn process(&mut self, job: &FftJob<'_>, lane: usize, y: &mut [Iq]) {
        let first = job.boundary(lane);
        let last = job.boundary(lane + 1);
        let base = first * job.hop;
        let scale = 1.0 / job.size as f32;
        for block in first..last {
            let pos = block * job.hop;
            let block_len = if job.add { job.hop } else { job.size };
            let count = block_len.min(job.xr.len() - pos);
            let data = self.data.slice(job.size);
            for (j, value) in data[..count].iter_mut().enumerate() {
                *value = Iq {
                    re: job.xr[pos + j],
                    im: job.xi[pos + j],
                };
            }
            data[count..].fill(Iq::default());
            self.forward(job.slot);
            for (value, &tap) in self.data.slice(job.size).iter_mut().zip(job.spectrum) {
                *value = value.multiply(tap);
            }
            self.inverse(job.slot);
            let data = self.data.slice(job.size);
            if job.add && block > 0 {
                if block == first {
                    for (dst, src) in self.edge[..job.left].iter_mut().zip(data.iter()) {
                        *dst = src.scale(scale);
                    }
                } else {
                    let begin = pos - base - job.left;
                    let end = (begin + job.left).min(y.len());
                    if begin < end {
                        for (dst, src) in y[begin..end].iter_mut().zip(data.iter()) {
                            dst.add_assign(src.scale(scale));
                        }
                    }
                }
            }
            let start = pos - base;
            if start < y.len() {
                let end = (start + job.hop).min(y.len());
                for (dst, src) in y[start..end].iter_mut().zip(&data[job.left..]) {
                    *dst = src.scale(scale);
                }
            }
        }
    }
}

struct FftJob<'a> {
    add: bool,
    size: usize,
    slot: usize,
    hop: usize,
    left: usize,
    blocks: usize,
    active: usize,
    xr: &'a [f32],
    xi: &'a [f32],
    spectrum: &'a [Iq],
}

impl FftJob<'_> {
    fn boundary(&self, lane: usize) -> usize {
        let bias = if self.add { 0 } else { self.active - 1 };
        (lane * self.blocks + bias) / self.active
    }
}

/// Reusable aligned FFTW buffers and per-lane plans, cached by transform size.
#[derive(Default)]
pub struct FftWorkspace {
    lanes: Vec<Lane>,
    spectrum: Vec<Iq>,
}

pub struct PreparedFft<'a> {
    workspace: &'a mut FftWorkspace,
    taps: usize,
    size: usize,
    slot: usize,
    threads: usize,
}

impl FftWorkspace {
    pub fn prepare(
        &mut self,
        filter: &[Iq],
        size: usize,
        threads: usize,
    ) -> Result<PreparedFft<'_>, FftError> {
        if !(MIN_FFT..=MAX_FFT).contains(&size)
            || !size.is_power_of_two()
            || filter.is_empty()
            || filter.len() > size / 2
            || !(1..=MAX_THREADS).contains(&threads)
        {
            return Err(FftError::Configuration);
        }
        let slot = (size / MIN_FFT).trailing_zeros() as usize;
        while self.lanes.len() < threads {
            self.lanes.push(Lane::new(!self.lanes.is_empty())?);
        }
        for lane in &mut self.lanes[..threads] {
            lane.prepare(slot, size)?;
        }
        let first = &mut self.lanes[0];
        let data = first.data.slice(size);
        data.fill(Iq::default());
        for (dst, &tap) in data.iter_mut().zip(filter.iter().rev()) {
            *dst = tap;
        }
        first.forward(slot);
        self.spectrum.clear();
        self.spectrum.extend_from_slice(first.data.slice(size));
        Ok(PreparedFft {
            workspace: self,
            taps: filter.len(),
            size,
            slot,
            threads,
        })
    }
}

impl PreparedFft<'_> {
    pub fn run(
        &mut self,
        pool: &mut WorkerPool,
        method: FftMethod,
        xr: &[f32],
        xi: &[f32],
        y: &mut [Iq],
    ) {
        assert!(
            self.threads <= pool.width(),
            "FFT exceeds worker pool width"
        );
        let (xr, xi) = inputs(xr, xi, self.taps, y.len());
        let n = y.len();
        if n == 0 {
            return;
        }
        let add = method == FftMethod::OverlapAdd;
        let left = self.taps - 1;
        let hop = self.size - left;
        let blocks = (if add { xr.len() } else { n }).div_ceil(hop);
        let active = self.threads.min(blocks);
        let FftWorkspace { lanes, spectrum } = self.workspace;
        let job = FftJob {
            add,
            size: self.size,
            slot: self.slot,
            hop,
            left,
            blocks,
            active,
            xr,
            xi,
            spectrum,
        };
        if active == 1 {
            lanes[0].process(&job, 0, y);
            return;
        }
        let mut tail = y;
        let mut chunks: [&mut [Iq]; MAX_THREADS] = std::array::from_fn(|lane| {
            if lane >= active {
                return &mut [] as &mut [Iq];
            }
            let begin = (job.boundary(lane) * hop).min(n);
            let end = (job.boundary(lane + 1) * hop).min(n);
            let block = std::mem::take(&mut tail).split_at_mut(end - begin);
            tail = block.1;
            block.0
        });
        {
            let mut work = lanes[..active].iter_mut().zip(&mut chunks);
            let mut items: [Option<(&mut Lane, &mut &mut [Iq])>; MAX_THREADS] =
                std::array::from_fn(|_| work.next());
            pool.run(&mut items[..active], |id, item| {
                let (lane, out) = item.as_mut().unwrap();
                lane.process(&job, id, out);
            });
        }
        if add && left > 0 {
            // Each lane owns its output. Merge the next lane's staged prefix at
            // this lane's end after all transforms have completed.
            let edges: [&[Iq]; MAX_THREADS] = std::array::from_fn(|id| {
                if id + 1 < active {
                    &lanes[id + 1].edge[..left]
                } else {
                    &[]
                }
            });
            pool.run(&mut chunks[..active - 1], |id, out| {
                let first = job.boundary(id) * hop;
                let start = job.boundary(id + 1) * hop - left - first;
                if let Some(tail) = out.get_mut(start..) {
                    for (dst, &edge) in tail.iter_mut().zip(edges[id]) {
                        dst.add_assign(edge);
                    }
                }
            });
        }
    }

    #[cfg(test)]
    fn first_plan(&self) -> NonNull<c_void> {
        self.workspace.lanes[0].plans[self.slot]
            .as_ref()
            .unwrap()
            .0
            .0
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn caches_plans_by_size_across_filters() {
        let mut workspace = FftWorkspace::default();
        for size in [256, 8192] {
            let first = workspace
                .prepare(&[Iq { re: 1.0, im: 0.0 }], size, 1)
                .unwrap()
                .first_plan();
            let changed = [Iq { re: 0.0, im: 1.0 }; 7];
            let cached = workspace.prepare(&changed, size, 2).unwrap().first_plan();
            assert_eq!(first, cached);
        }
    }
}
