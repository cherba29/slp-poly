#ifndef NTRP_MATH_VANDERMONDE_FFT_SOLVER_H
#error "Do not include this file. This is used internaly by FFTSolver.h"
#endif

/**
 * @file FFTSolver-Impl.h
 * @brief Implementation of Fast Fourier Vandermonde solver with intra-solver
 *        multi-threading (subtree-parallel + top-level parallel subproduct tree
 *        construction, subtree-parallel + top-level parallel multipoint
 *        evaluation, and parallel top-level FFT polynomial multiplication).
 */

#include "math/fft/algorithm.h"
#include "math/util/modular-x86.h"
#include "util/ThreadPool.h"

#include <algorithm>
#include <atomic>
#include <boost/scoped_array.hpp>
#include <sstream>
#include <stdexcept>

namespace math::vandermonde {

namespace detail {

// Minimum matrix size where intra-solver parallelism in FFTSolver outweighs
// thread-pool dispatch overhead.
template <typename F>
constexpr unsigned int fftParMinSize() {
  return (sizeof(F) == 4) ? 256u : 128u;
}

// Minimum half-block length where 2 top-level polyDivMod calls are faster
// executed sequentially with inner parallel FFTs across all pool cores rather
// than 2-way task parallelism leaving (numThreads - 2) cores idle.
template <typename F>
constexpr unsigned int fftTopDivInnerParMinLen() {
  return (sizeof(F) == 4) ? 4096u : 1024u;
}

// Picks the largest subtree split level kSplit in [2, logsize - 1] such that
// partitioning [0, size) into subtrees of size S = 2^kSplit yields at least
// numThreads independent subtrees. Returns 1 if no such level exists.
inline unsigned int chooseSubtreeSplitLevel(unsigned int size,
                                            unsigned int logsize,
                                            unsigned int numThreads) {
  if (logsize < 3u) {
    return 1u;
  }
  for (unsigned int k = logsize - 1u; k >= 2u; --k) {
    const unsigned int subtreeSize = 1u << k;
    const unsigned int numSubtrees = (size + subtreeSize - 1u) / subtreeSize;
    if (numSubtrees >= numThreads) {
      return k;
    }
  }
  return 1u;
}

// Pre-warms cached primitive roots and bit-reversal tables on the main thread
// before dispatching parallel FFT tasks.
template <typename F>
inline void prewarmFftTables(unsigned int logsize) {
  (void)F::getPrimRoots();
  (void)F::getPrimRootInvs();
  if constexpr (math::has_mont_kernel<F>::value) {
    (void)F::getMontMod();
    (void)F::getPrimRootsMont();
    (void)F::getPrimRootInvsMont();
  }
  const unsigned int maxBitrev = std::min(logsize + 2u, 24u);
  for (unsigned int l = 1u; l <= maxBitrev; ++l) {
    (void)math::fft::cachedBitrevPerm(l);
  }
}

}  // namespace detail

template <class F>
FFTSolver<F>::FFTSolver(unsigned int size, const F* entries,
                        util::ThreadPool* pool)
    : size_(size),
      logsize_(math::intlog(size_)),  // size_ <= 2^logsize_
      pool_((pool != nullptr) ? pool : &util::ThreadPool::global()) {
  if (size == 0) {
    throw std::invalid_argument("FFTSolver: cannot initialize with zero size");
  }

  unsigned int i;

  // Compute B(z)=prod_i (z-entries[i]) using subproduct tree multiplication
  // (page 281 of Modern Computer Algebra).
  subprods_.resize(logsize_ + 1u);

  subprods_[0].resize(size_);
  F* subprod = subprods_[0].data();
  for (i = 0; i < size_; ++i) {
    subprod[i] = -entries[i];
  }

  if (logsize_ > 0) {
    subprods_[1].resize(size_);
    for (i = 0; i < size_; i += 2) {
      if (i + 1 >= size_)
        subprods_[1][i] = subprod[i];
      else {
        subprods_[1][i] = subprod[i] * subprod[i + 1];
        subprods_[1][i + 1] = subprod[i] + subprod[i + 1];
      }
    }

    for (unsigned int k = 2; k <= logsize_; ++k) {
      subprods_[k].resize(size_);
    }

    const bool useParallel =
        pool_->size() > 1u && !util::ThreadPool::inWorker() &&
        size_ >= detail::fftParMinSize<F>();

    if (useParallel && logsize_ >= 2u) {
      detail::prewarmFftTables<F>(logsize_);

      // Bottom subtree phase (k = 2..kSplit): each subtree of size S = 2^kSplit
      // builds all its local levels consecutively in L1/L2 cache with one
      // single thread-pool dispatch and zero inter-level barriers.
      const unsigned int kSplit =
          detail::chooseSubtreeSplitLevel(size_, logsize_, pool_->size());
      if (kSplit >= 2u) {
        const unsigned int subtreeSize = 1u << kSplit;
        const unsigned int numSubtrees =
            (size_ + subtreeSize - 1u) / subtreeSize;
        std::atomic<unsigned int> nextSubtree(0u);
        const unsigned int active = std::min(pool_->size(), numSubtrees);
        pool_->parallelRun(active, [&](unsigned int) {
          for (;;) {
            const unsigned int b =
                nextSubtree.fetch_add(1u, std::memory_order_relaxed);
            if (b >= numSubtrees) {
              break;
            }
            const unsigned int start = b * subtreeSize;
            const unsigned int subLen = std::min(subtreeSize, size_ - start);
            for (unsigned int k = 2u, len = 2u; k <= kSplit; ++k, len <<= 1) {
              math::fft::rootsToPolyStage<F>(subLen, len,
                                             subprods_[k - 1].data() + start,
                                             subprods_[k].data() + start,
                                             nullptr);
            }
          }
        });
      }

      // Top levels (k = kSplit+1..logsize_): parallel across independent tree
      // nodes, automatically switching to inner parallel FFTs at the root.
      const unsigned int topStart = (kSplit >= 2u) ? (kSplit + 1u) : 2u;
      for (unsigned int k = topStart; k <= logsize_; ++k) {
        const unsigned int len = 1u << (k - 1u);
        math::fft::rootsToPolyStage<F>(size_, len, subprods_[k - 1].data(),
                                       subprods_[k].data(), pool_);
      }
    } else {
      for (unsigned int k = 2, len = 2; k <= logsize_; ++k, len <<= 1) {
        math::fft::rootsToPolyStage<F>(size_, len, subprods_[k - 1].data(),
                                       subprods_[k].data(), nullptr);
      }
    }
  }
  // subprods_[logsize_] holds prod_i (x - entries[i]) (monic, leading x^size_
  // implicit).

  // Precalculate scalars alpha_i = prod_{i<>j}(entries[i] - entries[j])
  //                              = B'(entries[i]) via multipoint evaluation.
  std::vector<F> deriv(size_);
  for (i = 0; i < size_ - 1; ++i) {
    deriv[i] = subprods_[logsize_][i + 1] * F(i + 1);
  }
  deriv[size_ - 1].setTo(size_);

  scalars_.resize(size_);
  this->evaluate(deriv.data(), scalars_.data());

  for (i = 0; i < size_; ++i) {
    if (!scalars_[i].hasInverse()) {
      std::ostringstream errs;
      errs << "FFTSolver: entry " << i << " divisor " << scalars_[i]
           << " has no inverse";
      throw std::runtime_error(errs.str());
    }
  }
  // Batch-invert all alpha_i once via Montgomery's trick (1 inversion + O(n)
  // multiplications) so solveTranspose only performs a bulk multiply.
  math::batchInvert<F>(scalars_.data(), size_);
}

template <typename F>
void FFTSolver<F>::solveTranspose(const F* values, F* result) const {
  boost::scoped_array<F> right(new F[2 * size_ + 1]);
  boost::scoped_array<F> prod(new F[2 * size_ + 1]);

  unsigned int i;
  for (i = 0; i < size_; i++) {
    prod[i] = subprods_[logsize_][i];
    right[size_ - i] = values[i];
  }
  prod[size_].template setTo<1>();
  right[0].template setTo<0>();
  for (++i; i <= (size_ << 1); ++i) {
    prod[i].template setTo<0>();
    right[i].template setTo<0>();
  }

  util::ThreadPool* activePool =
      (pool_->size() > 1u && !util::ThreadPool::inWorker() &&
       size_ >= detail::fftParMinSize<F>())
          ? pool_
          : nullptr;
  if (activePool != nullptr) {
    detail::prewarmFftTables<F>(logsize_ + 1u);
  }
  math::fft::polyProduct<F>(2 * size_ + 1, prod.get(), right.get(), prod.get(),
                            activePool);

  evaluate(prod.get() + (size_ + 1), result);

  // scalars_ stores precomputed alpha_i^{-1} from constructor batch inversion.
  math::BulkOps<F>::mulInPlace(result, scalars_.data(), size_);
}

// See for reference Modern Computer Algebra Algorithm 10.7 on page 283
// n = 2^k
// 1. if n == 1 then return coeff[0]
// 2. r_0 = f % M_{k-1,0}, r_1 = f % M_{k-1,1}
// 3. evaluate r_0 on entries for i=0,...,n/2-1
// 4. evaluate r_1 on entries for i=n/2,...,n-1
// 5. return r_0(e_0),...,r_0(e_{n/2-1}),r_1(e_{n/2}),...,r_1(e_{n-1})
// M_{k-1,0} = prod_{i=0}^{n/2-1} (x-e_i) i.e. subprods_[k-1] coeffs 0...n/2-1
// M_{k-1,1} = prod_{i=n/2}^{n-1} (x-e_i) i.e. subprods_[k-1] coeffs n/2...n-1

template <typename F>
void FFTSolver<F>::evaluate(const F* coeffs, F* result) const {
  if (size_ == 0) {
    return;
  }
  if (logsize_ <= 1u) {
    for (unsigned int i = 0; i < size_; ++i) {
      result[i] = coeffs[i];
    }
    for (unsigned int i = 0; i + 1u < size_; i += 2u) {
      const F xCoeff = result[i + 1u];
      result[i + 1u] = result[i] - xCoeff * subprods_[0][i + 1u];
      result[i] -= xCoeff * subprods_[0][i];
    }
    return;
  }

  // Ping-pong work buffers (copying coeffs up front also makes evaluate(x, x)
  // in-place safe under both sequential and multi-threaded execution).
  boost::scoped_array<F> buf0(new F[size_]);
  boost::scoped_array<F> buf1(new F[size_]);
  F* cur = buf0.get();
  F* next = buf1.get();
  for (unsigned int i = 0; i < size_; ++i) {
    cur[i] = coeffs[i];
  }

  const bool useParallel =
      pool_->size() > 1u && !util::ThreadPool::inWorker() &&
      size_ >= detail::fftParMinSize<F>();

  if (!useParallel) {
    const unsigned int maxLen = 1u << (logsize_ - 1u);
    boost::scoped_array<F> curDiv(new F[maxLen + 1u]);
    boost::scoped_array<F> curRem(new F[2u * maxLen]);

    for (unsigned int k = logsize_; k > 1u; --k) {
      const unsigned int len = 1u << (k - 1u);
      const unsigned int stride = len << 1;
      for (unsigned int i = 0; i < size_; i += stride) {
        if (i + len >= size_) {
          for (unsigned int j = i; j < size_; ++j) {
            next[j] = cur[j];
          }
          continue;
        }
        const unsigned int deg = (i + stride < size_) ? len : (size_ - i - len);

        for (unsigned int j = 0; j < deg; ++j) {
          curDiv[j] = subprods_[k - 1][i + len + j];
        }
        curDiv[deg].template setTo<1>();
        math::fft::polyDivMod<F>(len + deg, cur + i, deg + 1u, curDiv.get(),
                                 curRem.get(), nullptr);
        for (unsigned int j = 0; j < deg; ++j) {
          next[i + len + j] = curRem[j];
        }

        for (unsigned int j = 0; j < len; ++j) {
          curDiv[j] = subprods_[k - 1][i + j];
        }
        curDiv[len].template setTo<1>();
        math::fft::polyDivMod<F>(len + deg, cur + i, len + 1u, curDiv.get(),
                                 curRem.get(), nullptr);
        for (unsigned int j = 0; j < len; ++j) {
          next[i + j] = curRem[j];
        }
      }
      std::swap(cur, next);
    }

    for (unsigned int i = 0; i < size_; ++i) {
      result[i] = cur[i];
    }
    for (unsigned int i = 0; i + 1u < size_; i += 2u) {
      const F xCoeff = result[i + 1u];
      result[i + 1u] = result[i] - xCoeff * subprods_[0][i + 1u];
      result[i] -= xCoeff * subprods_[0][i];
    }
    return;
  }

  // Parallel multipoint evaluation:
  //  1) Top levels (k = logsize_ .. kSplit+1): dispatch all independent left
  //     and right polyDivMod tasks across pool_ (or use inner parallel FFTs on
  //     the 2 huge root divisions when len >= fftTopDivInnerParMinLen).
  //  2) Bottom levels (k = kSplit .. 1): one single parallelRun over disjoint
  //     subtrees of size S = 2^kSplit, each running all remaining levels down
  //     to the leaves completely in L1/L2 cache with zero barriers.
  detail::prewarmFftTables<F>(logsize_);
  const unsigned int kSplit =
      detail::chooseSubtreeSplitLevel(size_, logsize_, pool_->size());

  for (unsigned int k = logsize_; k > kSplit; --k) {
    const unsigned int len = 1u << (k - 1u);
    const unsigned int stride = len << 1;
    // Blocks b in [0, numSplitBlocks) have i + len < size_.
    const unsigned int numSplitBlocks =
        (size_ > len) ? ((size_ + len - 1u) / stride) : 0u;
    const unsigned int iTail = numSplitBlocks * stride;
    if (iTail < size_) {
      for (unsigned int j = iTail; j < size_; ++j) {
        next[j] = cur[j];
      }
    }

    const unsigned int nDivTasks = 2u * numSplitBlocks;
    auto runDivTask = [&](unsigned int taskId, F* curDiv, F* curRem,
                          util::ThreadPool* innerPool) {
      const unsigned int blk = taskId >> 1;
      const bool isLeft = (taskId & 1u) != 0u;
      const unsigned int i = blk * stride;
      const unsigned int deg = (i + stride < size_) ? len : (size_ - i - len);

      if (!isLeft) {
        for (unsigned int j = 0; j < deg; ++j) {
          curDiv[j] = subprods_[k - 1][i + len + j];
        }
        curDiv[deg].template setTo<1>();
        math::fft::polyDivMod<F>(len + deg, cur + i, deg + 1u, curDiv, curRem,
                                 innerPool);
        for (unsigned int j = 0; j < deg; ++j) {
          next[i + len + j] = curRem[j];
        }
      } else {
        for (unsigned int j = 0; j < len; ++j) {
          curDiv[j] = subprods_[k - 1][i + j];
        }
        curDiv[len].template setTo<1>();
        math::fft::polyDivMod<F>(len + deg, cur + i, len + 1u, curDiv, curRem,
                                 innerPool);
        for (unsigned int j = 0; j < len; ++j) {
          next[i + j] = curRem[j];
        }
      }
    };

    if (nDivTasks == 2u && len >= detail::fftTopDivInnerParMinLen<F>() &&
        pool_->size() >= 4u) {
      boost::scoped_array<F> curDiv(new F[len + 1u]);
      boost::scoped_array<F> curRem(new F[stride]);
      runDivTask(0u, curDiv.get(), curRem.get(), pool_);
      runDivTask(1u, curDiv.get(), curRem.get(), pool_);
    } else if (nDivTasks > 0u) {
      std::atomic<unsigned int> nextTask(0u);
      const unsigned int active = std::min(pool_->size(), nDivTasks);
      pool_->parallelRun(active, [&](unsigned int) {
        boost::scoped_array<F> curDiv(new F[len + 1u]);
        boost::scoped_array<F> curRem(new F[stride]);
        for (;;) {
          const unsigned int t =
              nextTask.fetch_add(1u, std::memory_order_relaxed);
          if (t >= nDivTasks) {
            break;
          }
          runDivTask(t, curDiv.get(), curRem.get(), nullptr);
        }
      });
    }

    std::swap(cur, next);
  }

  if (kSplit >= 2u) {
    const unsigned int subtreeSize = 1u << kSplit;
    const unsigned int numSubtrees = (size_ + subtreeSize - 1u) / subtreeSize;
    std::atomic<unsigned int> nextSubtree(0u);
    const unsigned int active = std::min(pool_->size(), numSubtrees);

    pool_->parallelRun(active, [&](unsigned int) {
      // Allocate worker-local buffers once and reuse across all subtrees.
      boost::scoped_array<F> locA(new F[subtreeSize]);
      boost::scoped_array<F> locB(new F[subtreeSize]);
      boost::scoped_array<F> curDiv(new F[(subtreeSize >> 1) + 1u]);
      boost::scoped_array<F> curRem(new F[subtreeSize]);

      for (;;) {
        const unsigned int b =
            nextSubtree.fetch_add(1u, std::memory_order_relaxed);
        if (b >= numSubtrees) {
          break;
        }
        const unsigned int start = b * subtreeSize;
        const unsigned int subLen = std::min(subtreeSize, size_ - start);

        F* src = locA.get();
        F* dst = locB.get();
        for (unsigned int j = 0; j < subLen; ++j) {
          src[j] = cur[start + j];
        }

        for (unsigned int k = kSplit; k > 1u; --k) {
          const unsigned int len = 1u << (k - 1u);
          const unsigned int stride = len << 1;
          for (unsigned int i = 0; i < subLen; i += stride) {
            if (i + len >= subLen) {
              for (unsigned int j = i; j < subLen; ++j) {
                dst[j] = src[j];
              }
              continue;
            }
            const unsigned int deg =
                (i + stride < subLen) ? len : (subLen - i - len);

            for (unsigned int j = 0; j < deg; ++j) {
              curDiv[j] = subprods_[k - 1][start + i + len + j];
            }
            curDiv[deg].template setTo<1>();
            math::fft::polyDivMod<F>(len + deg, src + i, deg + 1u, curDiv.get(),
                                     curRem.get(), nullptr);
            for (unsigned int j = 0; j < deg; ++j) {
              dst[i + len + j] = curRem[j];
            }

            for (unsigned int j = 0; j < len; ++j) {
              curDiv[j] = subprods_[k - 1][start + i + j];
            }
            curDiv[len].template setTo<1>();
            math::fft::polyDivMod<F>(len + deg, src + i, len + 1u, curDiv.get(),
                                     curRem.get(), nullptr);
            for (unsigned int j = 0; j < len; ++j) {
              dst[i + j] = curRem[j];
            }
          }
          std::swap(src, dst);
        }

        // Leaf evaluation (k = 1) directly into result[start .. start+subLen).
        F* out = result + start;
        const F* roots = subprods_[0].data() + start;
        unsigned int i = 0;
        for (; i + 1u < subLen; i += 2u) {
          const F xCoeff = src[i + 1u];
          out[i + 1u] = src[i] - xCoeff * roots[i + 1u];
          out[i] = src[i] - xCoeff * roots[i];
        }
        if (i < subLen) {
          out[i] = src[i];
        }
      }
    });
    return;
  }

  // Fallback when kSplit == 1 (top loop already ran all k = logsize_..2).
  for (unsigned int i = 0; i < size_; ++i) {
    result[i] = cur[i];
  }
  for (unsigned int i = 0; i + 1u < size_; i += 2u) {
    const F xCoeff = result[i + 1u];
    result[i + 1u] = result[i] - xCoeff * subprods_[0][i + 1u];
    result[i] -= xCoeff * subprods_[0][i];
  }
}

}  // namespace math::vandermonde
