#pragma once

#include "affinity.h"
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace nce {
// Single producer, synchronous jobs. Lane 0 runs on the calling thread.
// Callbacks are non-throwing and non-recursive and may borrow caller storage.
class WorkerPool {
    typedef void (*Task)(void *, int);
    std::mutex mutex_;
    std::condition_variable done_;
    std::vector<std::condition_variable> wake_;
    std::vector<std::thread> threads_;
    NcePlacement placement_;
    bool ready_[NCE_MAX_THREADS] = {};
    bool stopping_ = false, pinned_ = false;
    int pending_ = 0;
    Task task_ = nullptr;
    void *context_ = nullptr;

    void worker(int id) {
        nce_pin(&placement_, id);
        std::unique_lock<std::mutex> lock(mutex_);
        for (;;) {
            wake_[id - 1].wait(lock, [&] { return stopping_ || ready_[id]; });
            if (stopping_)
                return;
            ready_[id] = false;
            Task task = task_;
            void *context = context_;
            lock.unlock();
            task(context, id);
            lock.lock();
            if (--pending_ == 0)
                done_.notify_one();
        }
    }

    void stop() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
            for (size_t i = 0; i < threads_.size(); ++i)
                wake_[i].notify_one();
        }
        for (auto &t : threads_)
            t.join();
        if (pinned_)
            nce_restore(&placement_);
    }

  public:
    explicit WorkerPool(int width)
        : wake_(width >= 1 && width <= NCE_MAX_THREADS ? width - 1 : 0) {
        if (width < 1 || width > NCE_MAX_THREADS)
            throw std::invalid_argument("worker pool width");
        nce_place_init(&placement_, width);
        threads_.reserve(width - 1);
        try {
            for (int id = 1; id < width; ++id)
                threads_.emplace_back(&WorkerPool::worker, this, id);
        } catch (...) {
            stop();
            throw;
        }
        // Spawn first, so every helper inherits the full allowed CPU mask.
        pinned_ = nce_pin(&placement_, 0) != 0;
    }

    WorkerPool(const WorkerPool &) = delete;
    WorkerPool &operator=(const WorkerPool &) = delete;
    ~WorkerPool() { stop(); }

    int width() const { return static_cast<int>(threads_.size()) + 1; }

    template <class F> void run(int active, F f) {
        if (active == 1) {
            f(0);
            return;
        }
        if (active < 1 || active > width())
            throw std::invalid_argument("active worker count");
        std::unique_lock<std::mutex> lock(mutex_);
        task_ = [](void *ptr, int id) { (*static_cast<F *>(ptr))(id); };
        context_ = &f;
        pending_ = active - 1;
        for (int id = 1; id < active; ++id) {
            ready_[id] = true;
            wake_[id - 1].notify_one();
        }
        lock.unlock();
        f(0);
        lock.lock();
        done_.wait(lock, [&] { return pending_ == 0; });
        context_ = nullptr;
    }
};
} // namespace nce
