use crate::affinity::{CallerPin, Placement};
use std::any::Any;
use std::io;
use std::panic::{AssertUnwindSafe, catch_unwind, resume_unwind};
use std::sync::{Arc, Condvar, Mutex};
use std::thread::{self, JoinHandle};

pub const MAX_THREADS: usize = 64;
type Panic = Box<dyn Any + Send>;

#[derive(Clone, Copy)]
struct Task {
    context: *const (),
    call: unsafe fn(*const (), usize),
}

// SAFETY: run creates Task only for T: Send and F: Sync. The borrowed context
// is live until every activated helper has returned. Each lane owns its item.
unsafe impl Send for Task {}

struct Context<'a, T, F> {
    items: *mut T,
    function: &'a F,
}

unsafe fn call<T, F: Fn(usize, &mut T)>(context: *const (), lane: usize) {
    // SAFETY: run publishes this exact Context and invokes each valid lane once.
    let context = unsafe { &*context.cast::<Context<'_, T, F>>() };
    let item = unsafe { &mut *context.items.add(lane) };
    (context.function)(lane, item);
}

struct State {
    stopping: bool,
    task: Option<Task>,
    ready: u64,
    remaining: usize,
    panics: [Option<Panic>; MAX_THREADS],
}

struct Shared {
    state: Mutex<State>,
    complete: Condvar,
    wake: Vec<Condvar>,
}

/// A synchronous pool. Lane 0 runs on the caller; helpers live for the pool's lifetime.
pub struct WorkerPool {
    shared: Arc<Shared>,
    helpers: Vec<JoinHandle<()>>,
    _caller_pin: Option<CallerPin>,
}

impl WorkerPool {
    pub fn new(width: usize) -> io::Result<Self> {
        if !(1..=MAX_THREADS).contains(&width) {
            return Err(io::Error::new(
                io::ErrorKind::InvalidInput,
                "worker pool width",
            ));
        }
        let shared = Arc::new(Shared {
            state: Mutex::new(State {
                stopping: false,
                task: None,
                ready: 0,
                remaining: 0,
                panics: std::array::from_fn(|_| None),
            }),
            complete: Condvar::new(),
            wake: (1..width).map(|_| Condvar::new()).collect(),
        });
        let placement = Placement::detect(width).map(Arc::new);
        let mut pool = Self {
            shared,
            helpers: Vec::with_capacity(width - 1),
            _caller_pin: None,
        };
        for lane in 1..width {
            let shared = Arc::clone(&pool.shared);
            let placement = placement.clone();
            pool.helpers
                .push(
                    thread::Builder::new()
                        .name(format!("nce-{lane}"))
                        .spawn(move || {
                            if let Some(placement) = placement {
                                placement.pin(lane);
                            }
                            worker(&shared, lane);
                        })?,
                );
        }
        pool._caller_pin = placement.and_then(|placement| placement.pin_caller());
        Ok(pool)
    }

    pub fn width(&self) -> usize {
        self.helpers.len() + 1
    }

    pub fn run<T: Send, F: Fn(usize, &mut T) + Sync>(&mut self, items: &mut [T], function: F) {
        assert!(items.len() <= self.width(), "too many active workers");
        if items.len() <= 1 {
            if let Some(item) = items.first_mut() {
                function(0, item);
            }
            return;
        }

        // ZST slice elements need not have distinct addresses.
        if size_of::<T>() == 0 {
            for (lane, item) in items.iter_mut().enumerate() {
                function(lane, item);
            }
            return;
        }

        let active = items.len();
        let ctx = Context {
            items: items.as_mut_ptr(),
            function: &function,
        };
        let task = Task {
            context: (&raw const ctx).cast(),
            call: call::<T, F>,
        };
        let shared = &self.shared;
        let mut state = shared.state.lock().unwrap();
        state.task = Some(task);
        state.remaining = active - 1;
        for lane in 1..active {
            state.ready |= 1 << lane;
            shared.wake[lane - 1].notify_one();
        }
        drop(state);
        // SAFETY: lane 0 is reserved to the caller, with the same live context.
        let result = catch_unwind(AssertUnwindSafe(|| unsafe { (task.call)(task.context, 0) }));
        let state = shared.state.lock().unwrap();
        let mut state = shared
            .complete
            .wait_while(state, |s| s.remaining != 0)
            .unwrap();
        state.task = None;
        let panics = std::mem::replace(&mut state.panics, std::array::from_fn(|_| None));
        drop(state);
        if let Some(payload) = result.err().or_else(|| panics.into_iter().flatten().next()) {
            resume_unwind(payload);
        }
    }
}

fn worker(shared: &Shared, lane: usize) {
    let mask = 1 << lane;
    let mut state = shared.state.lock().unwrap();
    loop {
        state = shared.wake[lane - 1]
            .wait_while(state, |s| !s.stopping && s.ready & mask == 0)
            .unwrap();
        if state.stopping {
            return;
        }
        state.ready &= !mask;
        let task = state.task.unwrap();
        drop(state);
        // SAFETY: the ready bit uniquely assigns this live task to this lane.
        let outcome = catch_unwind(AssertUnwindSafe(|| unsafe {
            (task.call)(task.context, lane)
        }));
        state = shared.state.lock().unwrap();
        state.panics[lane] = outcome.err();
        state.remaining -= 1;
        if state.remaining == 0 {
            shared.complete.notify_one();
        }
    }
}

impl Drop for WorkerPool {
    fn drop(&mut self) {
        self.shared.state.lock().unwrap().stopping = true;
        for wake in &self.shared.wake {
            wake.notify_one();
        }
        for helper in self.helpers.drain(..) {
            let _ = helper.join();
        }
    }
}
