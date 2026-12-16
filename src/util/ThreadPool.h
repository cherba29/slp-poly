#ifndef NTRP_UTIL_THREAD_POOL_H_
#define NTRP_UTIL_THREAD_POOL_H_

/**
 * @file ThreadPool.h
 * @brief Lightweight persistent C++17 thread pool for data-parallel loops and
 *        batch Vandermonde solves.
 *
 * Design highlights:
 *  - Spawns (numThreads - 1) persistent worker threads; the calling thread
 *    participates as worker 0 so no thread sits idle during parallelRun().
 *  - Zero-overhead inline execution when numThreads <= 1 or when invoked
 *    re-entrantly from inside a pool worker (prevents deadlock and nested
 *    thread oversubscription when inner solver parallelism is added later).
 *  - Captures and rethrows the first exception raised by any worker thread.
 *  - Supports per-worker scratch allocation via parallelRun() and dynamic
 *    load-balanced loops via parallelFor().
 */

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__)
#include <immintrin.h>
#endif

namespace util {

namespace detail {
inline void cpuRelax() noexcept {
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__)
  _mm_pause();
#elif defined(__aarch64__) || defined(__arm__)
  asm volatile("yield" ::: "memory");
#else
  std::this_thread::yield();
#endif
}
}  // namespace detail

class ThreadPool {
 public:
  // Returns the default thread count: honours SLP_POLY_THREADS env var if set
  // to a positive integer, otherwise std::thread::hardware_concurrency() (>= 1).
  static unsigned int defaultThreadCount() {
    if (const char* env = std::getenv("SLP_POLY_THREADS")) {
      const long parsed = std::strtol(env, nullptr, 10);
      if (parsed >= 1 && parsed <= 1024) {
        return static_cast<unsigned int>(parsed);
      }
    }
    const unsigned int hw = std::thread::hardware_concurrency();
    return (hw > 0u) ? hw : 1u;
  }

  // Resolves a user-requested thread count (0 = auto-detect) to >= 1.
  static unsigned int resolveThreadCount(unsigned int requested) {
    return (requested == 0u) ? defaultThreadCount() : requested;
  }

  // Process-wide persistent thread pool used by standalone callers (e.g.,
  // QuadSolver when constructed without an explicit ThreadPool*).
  static ThreadPool& global() {
    static ThreadPool instance(defaultThreadCount());
    return instance;
  }

  explicit ThreadPool(unsigned int numThreads = defaultThreadCount())
      : numThreads_(numThreads > 0u ? numThreads : 1u),
        stop_(false),
        remaining_(0u),
        callerSleeping_(false) {
    // Spawn (numThreads_ - 1) persistent workers; caller executes worker 0.
    const unsigned int bgWorkers = numThreads_ - 1u;
    slots_.reserve(bgWorkers);
    for (unsigned int i = 0; i < bgWorkers; ++i) {
      slots_.emplace_back(std::make_unique<WorkerSlot>());
    }
    workers_.reserve(bgWorkers);
    for (unsigned int w = 1; w <= bgWorkers; ++w) {
      workers_.emplace_back(&ThreadPool::workerLoop, this, w);
    }
  }

  ~ThreadPool() {
    stop_.store(true, std::memory_order_seq_cst);
    for (auto& slot : slots_) {
      {
        std::lock_guard<std::mutex> lock(slot->mtx);
      }
      slot->cv.notify_one();
    }
    for (std::thread& t : workers_) {
      if (t.joinable()) {
        t.join();
      }
    }
  }

  ThreadPool(const ThreadPool&) = delete;
  ThreadPool& operator=(const ThreadPool&) = delete;

  // Total concurrency (background workers + calling thread).
  unsigned int size() const { return numThreads_; }

  // Returns true if the current thread is executing inside a ThreadPool batch.
  static bool inWorker() { return tlsInWorker_; }

  // Executes task(workerId) concurrently for workerId in [0, activeWorkers),
  // where activeWorkers = min(maxWorkers, numThreads_).
  // Calling thread runs workerId == 0; pool threads run [1, activeWorkers).
  // If numThreads_ == 1, maxWorkers <= 1, or called re-entrantly, runs
  // task(0) directly on the calling thread with zero synchronization.
  template <typename Fn>
  void parallelRun(unsigned int maxWorkers, Fn&& task) {
    if (maxWorkers == 0u) {
      return;
    }
    const unsigned int active = std::min(maxWorkers, numThreads_);
    if (active <= 1u || tlsInWorker_) {
      task(0u);
      return;
    }

    // Serialize concurrent external callers so the single dispatch slot stays
    // race-free; re-entrant calls from workers already returned above.
    std::lock_guard<std::mutex> callerLock(dispatchMutex_);

    std::function<void(unsigned int)> boundTask = std::ref(task);
    std::exception_ptr firstException = nullptr;
    std::mutex excMutex;

    std::function<void(unsigned int)> runSafe = [&](unsigned int workerId) {
      try {
        boundTask(workerId);
      } catch (...) {
        std::lock_guard<std::mutex> elock(excMutex);
        if (!firstException) {
          firstException = std::current_exception();
        }
      }
    };

    const unsigned int bgCount = active - 1u;
    remaining_.store(bgCount, std::memory_order_relaxed);
    // Wake only the bgCount needed workers via private cache-line slots,
    // avoiding futex wakeups for idle workers and mutex contention on hot runs.
    for (unsigned int i = 0; i < bgCount; ++i) {
      WorkerSlot& slot = *slots_[i];
      slot.task = &runSafe;
      slot.gen.fetch_add(1u, std::memory_order_seq_cst);
      if (slot.sleeping.load(std::memory_order_seq_cst)) {
        {
          std::lock_guard<std::mutex> lock(slot.mtx);
        }
        slot.cv.notify_one();
      }
    }

    // Participate as worker 0 on the calling thread.
    struct Guard {
      bool prev;
      Guard() : prev(tlsInWorker_) { tlsInWorker_ = true; }
      ~Guard() { tlsInWorker_ = prev; }
    } guard;
    runSafe(0u);

    // Hybrid spin-then-sleep wait for all active background workers to finish.
    for (int spin = 0; spin < kCallerSpinIters; ++spin) {
      if (remaining_.load(std::memory_order_acquire) == 0u) {
        break;
      }
      detail::cpuRelax();
    }
    if (remaining_.load(std::memory_order_acquire) != 0u) {
      std::unique_lock<std::mutex> lock(doneMutex_);
      callerSleeping_.store(true, std::memory_order_seq_cst);
      cvDone_.wait(lock, [this]() {
        return remaining_.load(std::memory_order_acquire) == 0u;
      });
      callerSleeping_.store(false, std::memory_order_relaxed);
    }

    if (firstException) {
      std::rethrow_exception(firstException);
    }
  }

  // Runs fn(i) for all i in [begin, end) across pool threads using dynamic
  // atomic chunk grabbing for load balance.
  template <typename Fn>
  void parallelFor(unsigned int begin, unsigned int end, Fn&& fn,
                   unsigned int chunkSize = 1u) {
    if (begin >= end) {
      return;
    }
    const unsigned int total = end - begin;
    const unsigned int step = (chunkSize > 0u) ? chunkSize : 1u;
    const unsigned int maxWorkers = (total + step - 1u) / step;
    if (maxWorkers <= 1u || numThreads_ <= 1u || tlsInWorker_) {
      for (unsigned int i = begin; i < end; ++i) {
        fn(i);
      }
      return;
    }

    std::atomic<unsigned int> nextIdx(begin);
    parallelRun(maxWorkers, [&](unsigned int /*workerId*/) {
      for (;;) {
        const unsigned int start =
            nextIdx.fetch_add(step, std::memory_order_relaxed);
        if (start >= end) {
          break;
        }
        const unsigned int stop = std::min(start + step, end);
        for (unsigned int i = start; i < stop; ++i) {
          fn(i);
        }
      }
    });
  }

 private:
  static constexpr int kWorkerSpinIters = 20000;
  static constexpr int kCallerSpinIters = 20000;

  // Per-worker cache-line-padded wakeup slot: avoids false sharing and never
  // wakes idle workers when activeWorkers < numThreads_.
  struct alignas(64) WorkerSlot {
    std::atomic<uint64_t> gen{0u};
    std::atomic<bool> sleeping{false};
    std::function<void(unsigned int)>* task{nullptr};
    std::mutex mtx;
    std::condition_variable cv;
  };

  void workerLoop(unsigned int workerId) {
    tlsInWorker_ = true;
    WorkerSlot& slot = *slots_[workerId - 1u];
    uint64_t seenGen = 0u;
    for (;;) {
      for (int spin = 0; spin < kWorkerSpinIters; ++spin) {
        if (slot.gen.load(std::memory_order_acquire) != seenGen ||
            stop_.load(std::memory_order_acquire)) {
          break;
        }
        detail::cpuRelax();
      }
      if (slot.gen.load(std::memory_order_acquire) == seenGen &&
          !stop_.load(std::memory_order_acquire)) {
        std::unique_lock<std::mutex> lock(slot.mtx);
        slot.sleeping.store(true, std::memory_order_seq_cst);
        slot.cv.wait(lock, [this, &slot, seenGen]() {
          return slot.gen.load(std::memory_order_acquire) != seenGen ||
                 stop_.load(std::memory_order_acquire);
        });
        slot.sleeping.store(false, std::memory_order_relaxed);
      }
      if (stop_.load(std::memory_order_acquire)) {
        return;
      }
      seenGen = slot.gen.load(std::memory_order_acquire);
      (*slot.task)(workerId);
      // Decrement active background counter; last worker wakes caller if needed.
      if (remaining_.fetch_sub(1u, std::memory_order_seq_cst) == 1u) {
        if (callerSleeping_.load(std::memory_order_seq_cst)) {
          std::lock_guard<std::mutex> dlock(doneMutex_);
          cvDone_.notify_one();
        }
      }
    }
  }

  inline static thread_local bool tlsInWorker_ = false;

  unsigned int numThreads_;
  std::vector<std::unique_ptr<WorkerSlot> > slots_;
  std::vector<std::thread> workers_;

  std::mutex dispatchMutex_;
  std::atomic<bool> stop_;

  std::mutex doneMutex_;
  std::condition_variable cvDone_;
  std::atomic<unsigned int> remaining_;
  std::atomic<bool> callerSleeping_;
};

}  // namespace util

#endif  // NTRP_UTIL_THREAD_POOL_H_
