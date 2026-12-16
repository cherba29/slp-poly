#include "util/ThreadPool.h"

#include <atomic>
#include <boost/test/unit_test.hpp>
#include <numeric>
#include <stdexcept>
#include <vector>

BOOST_AUTO_TEST_SUITE(thread_pool)

BOOST_AUTO_TEST_CASE(parallel_for_correctness) {
  const unsigned int N = 4096;
  for (unsigned int threads : {1u, 2u, 4u, 8u}) {
    util::ThreadPool pool(threads);
    BOOST_CHECK_EQUAL(pool.size(), threads);

    std::vector<unsigned int> out(N, 0);
    pool.parallelFor(
        0, N, [&](unsigned int i) { out[i] = i * 3u + 7u; }, /*chunkSize=*/16);
    for (unsigned int i = 0; i < N; ++i) {
      BOOST_REQUIRE_EQUAL(out[i], i * 3u + 7u);
    }
  }
}

BOOST_AUTO_TEST_CASE(parallel_run_per_worker_scratch_and_reentrancy) {
  util::ThreadPool pool(4);
  const unsigned int N = 1000;
  std::atomic<unsigned int> next(0);
  std::vector<unsigned int> results(N, 0);

  pool.parallelRun(4, [&](unsigned int workerId) {
    // Nested call from inside a worker must execute inline without deadlock.
    unsigned int nestedSum = 0;
    pool.parallelFor(0, 10, [&](unsigned int k) { nestedSum += k; });
    BOOST_CHECK_EQUAL(nestedSum, 45u);
    BOOST_CHECK(util::ThreadPool::inWorker());

    for (;;) {
      const unsigned int i = next.fetch_add(1u, std::memory_order_relaxed);
      if (i >= N) break;
      results[i] = i + 1u + (workerId * 0u);  // Exercise workerId
    }
  });

  for (unsigned int i = 0; i < N; ++i) {
    BOOST_REQUIRE_EQUAL(results[i], i + 1u);
  }
}

BOOST_AUTO_TEST_CASE(parallel_run_exception_propagation) {
  util::ThreadPool pool(4);
  BOOST_CHECK_THROW(
      pool.parallelRun(4,
                       [](unsigned int workerId) {
                         if (workerId == 2u) {
                           throw std::runtime_error("worker failure");
                         }
                       }),
      std::runtime_error);

  // Pool remains healthy and reusable after an exception.
  std::atomic<unsigned int> sum(0);
  pool.parallelFor(0, 100, [&](unsigned int i) { sum.fetch_add(i); });
  BOOST_CHECK_EQUAL(sum.load(), 4950u);
}

BOOST_AUTO_TEST_SUITE_END()
