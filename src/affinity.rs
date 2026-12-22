#[cfg(target_os = "linux")]
mod linux {
    use crate::MAX_THREADS;
    use std::{ffi::c_int, fs, marker::PhantomData, rc::Rc};

    const WORDS: usize = 1024 / usize::BITS as usize;
    type Mask = [usize; WORDS];

    unsafe extern "C" {
        fn sched_getaffinity(pid: c_int, size: usize, mask: *mut usize) -> c_int;
        fn sched_setaffinity(pid: c_int, size: usize, mask: *const usize) -> c_int;
    }

    pub(super) struct Placement {
        original: Mask,
        cpus: Vec<usize>,
    }

    pub(super) struct CallerPin {
        original: Mask,
        // A Linux affinity mask belongs to the calling OS thread.
        _same_thread: PhantomData<Rc<()>>,
    }

    impl Placement {
        pub(super) fn detect(width: usize) -> Option<Self> {
            if width <= 1 || std::env::var_os("NCE_AFFINITY").is_some_and(|p| p != "auto") {
                return None;
            }
            let mut original = [0; WORDS];
            // SAFETY: the mask points to its full writable storage; pid 0 is this thread.
            if unsafe { sched_getaffinity(0, size_of::<Mask>(), original.as_mut_ptr()) } != 0 {
                return None;
            }
            let mut cores = Vec::with_capacity(width);
            let mut cpus = Vec::with_capacity(width);
            let mut siblings = Vec::with_capacity(width);
            for cpu in 0..1024 {
                let bits = usize::BITS as usize;
                if original[cpu / bits] & (1 << (cpu % bits)) == 0 {
                    continue;
                }
                let topology = |name| -> Option<i32> {
                    fs::read_to_string(format!("/sys/devices/system/cpu/cpu{cpu}/topology/{name}"))
                        .ok()?
                        .trim()
                        .parse()
                        .ok()
                        .filter(|&value| value >= 0)
                };
                let core = (topology("physical_package_id")?, topology("core_id")?);
                if cores.contains(&core) {
                    if siblings.len() < width {
                        siblings.push(cpu);
                    }
                } else {
                    cores.push(core);
                    cpus.push(cpu);
                    if cpus.len() == width {
                        break;
                    }
                }
            }
            cpus.extend(siblings.into_iter().take(width - cpus.len()));
            (cpus.len() == width && width <= MAX_THREADS).then_some(Self { original, cpus })
        }

        pub(super) fn pin(&self, lane: usize) -> bool {
            let mut mask = [0; WORDS];
            let bits = usize::BITS as usize;
            let cpu = self.cpus[lane];
            mask[cpu / bits] = 1 << (cpu % bits);
            set_mask(&mask)
        }

        pub(super) fn pin_caller(&self) -> Option<CallerPin> {
            self.pin(0).then(|| CallerPin {
                original: self.original,
                _same_thread: PhantomData,
            })
        }
    }

    fn set_mask(mask: &Mask) -> bool {
        // SAFETY: the kernel reads exactly one mask from valid storage.
        unsafe { sched_setaffinity(0, size_of::<Mask>(), mask.as_ptr()) == 0 }
    }

    impl Drop for CallerPin {
        fn drop(&mut self) {
            let _ = set_mask(&self.original);
        }
    }
}

#[cfg(not(target_os = "linux"))]
mod linux {
    pub(super) struct Placement;
    pub(super) struct CallerPin;

    impl Placement {
        pub(super) fn detect(_: usize) -> Option<Self> {
            None
        }

        pub(super) fn pin(&self, _: usize) -> bool {
            false
        }

        pub(super) fn pin_caller(&self) -> Option<CallerPin> {
            None
        }
    }
}

pub(crate) struct Placement(linux::Placement);
pub(crate) struct CallerPin {
    _guard: linux::CallerPin,
}

impl Placement {
    pub(crate) fn detect(width: usize) -> Option<Self> {
        linux::Placement::detect(width).map(Self)
    }

    pub(crate) fn pin(&self, lane: usize) {
        let _ = self.0.pin(lane);
    }

    pub(crate) fn pin_caller(&self) -> Option<CallerPin> {
        self.0.pin_caller().map(|guard| CallerPin { _guard: guard })
    }
}
