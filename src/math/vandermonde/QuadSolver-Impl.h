#ifndef NTRP_MATH_VANDERMONDE_QUAD_SOLVER_H
#error "Do not include this file. This is used internaly by QuadSolver.h"
#endif

/**
 * @file QuadSolver-Impl.h
 * @brief Implementation of quadratic Vandermonde solver with intra-solver
 *        multi-threading (divide-and-conquer setup, row-parallel
 *        solveTranspose with per-thread batch inversion, and point-parallel
 *        Horner evaluate).
 */

#include "math/fft/algorithm.h"
#include "math/util/modular-x86.h"
#include "util/ThreadPool.h"

#include <algorithm>
#include <boost/scoped_array.hpp>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace math::vandermonde {

namespace detail {

// Minimum matrix sizes where intra-solver multi-threading outweighs thread
// wake-up overhead. AVX2 31/30-bit kernels run ~6x faster per core so use a
// higher threshold than scalar/64-bit/CRT paths.
template <typename F>
constexpr unsigned int quadParSolveMinSize() {
  return (sizeof(F) == 4) ? 256u : 128u;
}

template <typename F>
constexpr unsigned int quadParEvalMinSize() {
  return (sizeof(F) == 4) ? 256u : 128u;
}

template <typename F>
constexpr unsigned int quadParSetupMinSize() {
  return 512u;
}

// Builds the monic degree-len polynomial prod_{i=0}^{len-1} (x - chunk[i])
// into outPoly[0..len-1] (implicit leading x^len coefficient is 1).
template <class F>
void buildMonicRootPolySeq(const F* __restrict__ chunk, unsigned int len,
                           F* __restrict__ outPoly) {
  if (len == 0) {
    return;
  }
#ifdef __LP64__
  // Specialized Goldilocks path: 1-multiply GoldilocksMod::mul in standard form.
  if constexpr (math::is_goldilocks_field<F>::value) {
    for (unsigned int i = 0; i < len; ++i) {
      const uint64_t ei = chunk[i].rawVal();
      const uint64_t negE = ei ? (math::GoldilocksMod::P - ei) : UINT64_C(0);
      outPoly[i].setRawVal(negE);
      for (unsigned int j = i; j > 0; --j) {
        const uint64_t prev = outPoly[j - 1].rawVal();
        outPoly[j].setRawVal(math::GoldilocksMod::add(outPoly[j].rawVal(), prev));
        outPoly[j - 1].setRawVal(math::GoldilocksMod::mul(prev, negE));
      }
    }
    return;
  }
#endif

  // Fast Montgomery path (with 8-wide AVX2 inner sweep for 31/30-bit primes).
  if constexpr (math::has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U r2 = mont.r2;
#if NTRP_HAS_AVX2_DISPATCH
      bool useAvx2 = false;
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        useAvx2 = len >= 9 && math::avx2::isOddMod31(m) &&
                  math::avx2::avx2Supported();
      }
#endif
      for (unsigned int i = 0; i < len; ++i) {
        const U ei = chunk[i].rawVal();
        const U negE = ei ? (m - ei) : U(0);
        const U coeffMont = math::MontMod<U>::mul(negE, r2, m, m_inv);
#if NTRP_HAS_AVX2_DISPATCH
        if constexpr (std::is_same_v<U, uint32_t> &&
                      sizeof(F) == sizeof(uint32_t)) {
          if (useAvx2 && i >= 9) {
            math::avx2::quadSetupStepAvx2(reinterpret_cast<uint32_t*>(outPoly),
                                          i, negE, coeffMont, m, m_inv);
            continue;
          }
        }
#endif
        outPoly[i].setRawVal(negE);
        for (unsigned int j = i; j > 0; --j) {
          const U prev = outPoly[j - 1].rawVal();
          outPoly[j].setRawVal(math::addNorm(outPoly[j].rawVal(), prev, m));
          outPoly[j - 1].setRawVal(
              math::MontMod<U>::mul(prev, coeffMont, m, m_inv));
        }
      }
      return;
    }
  }

  // Generic path (Field_uint2x, CRT, CRT2).
  F coeff;
  for (unsigned int i = 0; i < len; ++i) {
    outPoly[i] = coeff = -chunk[i];
    for (unsigned int j = i; j > 0; --j) {
      outPoly[j] += outPoly[j - 1];
      outPoly[j - 1] *= coeff;
    }
  }
}

// Checks whether field F supports FFT polynomial multiplication of size
// 2^logdeg (so arbitrary low-order dynamic primes safely fall back to
// schoolbook convolution instead of reading past primRoots[]).
template <class F>
bool fieldSupportsFftOrder(unsigned int logdeg) {
#ifdef __LP64__
  if constexpr (math::is_goldilocks_field<F>::value) {
    return logdeg <= 32u;
  }
#endif
  if constexpr (math::has_mont_kernel<F>::value) {
    const auto m = F::getModulus();
    if (m < 3 || (m & 1) == 0) {
      return false;
    }
    return math::field::getPrimeFourierOrder(static_cast<uint64_t>(m)) >=
           logdeg;
  } else {
    return math::field::getFourierOrder<F>() >= logdeg;
  }
}

// Multiplies two monic polynomials A (degree degA, length degA+1) and B
// (degree degB, length degB+1) into monic C (degree degA+degB, length
// degA+degB+1). Uses FFT polyProduct when the field supports the required
// Fourier order, otherwise falls back to exact schoolbook convolution.
template <class F>
void multiplyMonicPolys(const F* a, unsigned int degA, const F* b,
                        unsigned int degB, F* out, bool canUseFft) {
  const unsigned int degC = degA + degB;
  const unsigned int nCoeffs = degC + 1;
  if (canUseFft && degC >= 64u) {
    boost::scoped_array<F> padBuf(new F[nCoeffs << 1]);
    F* aPad = padBuf.get();
    F* bPad = aPad + nCoeffs;
    for (unsigned int i = 0; i <= degA; ++i) aPad[i] = a[i];
    for (unsigned int i = degA + 1; i < nCoeffs; ++i)
      aPad[i].template setTo<0>();
    for (unsigned int i = 0; i <= degB; ++i) bPad[i] = b[i];
    for (unsigned int i = degB + 1; i < nCoeffs; ++i)
      bPad[i].template setTo<0>();
    math::fft::polyProduct<F>(nCoeffs, aPad, bPad, out);
    out[degC].template setTo<1>();
    return;
  }

  // Exact schoolbook convolution fallback (works for any prime/ring regardless
  // of 2-adic Fourier order).
  for (unsigned int k = 0; k < degC; ++k) {
    const unsigned int iStart = (k > degB) ? (k - degB) : 0u;
    const unsigned int iEnd = std::min(k, degA);
    F acc;
    acc.template setTo<0>();
    for (unsigned int i = iStart; i <= iEnd; ++i) {
      acc += a[i] * b[k - i];
    }
    out[k] = acc;
  }
  out[degC].template setTo<1>();
}

}  // namespace detail

//==============================================================================
// Constructor: build rootPoly_(x) = prod_{i=0}^{size-1} (x - entries[i])
//==============================================================================
template <class F>
QuadSolver<F>::QuadSolver(unsigned int size, const F* entries,
                          util::ThreadPool* pool)
    : size_(size),
      entries_(new F[size_]),
      rootPoly_(new F[size_]),
      pool_((pool != nullptr) ? pool : &util::ThreadPool::global()) {
  for (unsigned int i = 0; i < size_; ++i) {
    entries_[i] = entries[i];
  }
  if (size_ == 0) {
    return;
  }

  // Parallel divide-and-conquer setup for large sizes when called outside a
  // pool worker: splits roots into P chunks of size ~n/P (cutting quadratic
  // work per worker by P^2), builds each chunk polynomial concurrently, then
  // multiplies the P chunk polynomials in a parallel binary tree.
  const bool useParallel =
      pool_->size() > 1u && !util::ThreadPool::inWorker() &&
      size_ >= detail::quadParSetupMinSize<F>();
  if (!useParallel) {
    detail::buildMonicRootPolySeq<F>(entries_, size_, rootPoly_);
    return;
  }

  // Keep chunks large enough that leaf work outweighs FFT tree-merge barrier
  // overhead (32-bit AVX2 leaf sweeps are ~8x faster per element than 64-bit).
  const unsigned int minChunkLen = (sizeof(F) == 4) ? 512u : 256u;
  const unsigned int maxChunks = std::max(2u, size_ / minChunkLen);
  const unsigned int numChunks = std::min(pool_->size(), maxChunks);

  // Check once whether FFT polyProduct can merge up to final degree size_.
  const unsigned int maxMergeLogDeg = 1u + math::intlog(size_ + 1u);
  const bool canUseFft = detail::fieldSupportsFftOrder<F>(maxMergeLogDeg);
  if (canUseFft) {
    // Pre-initialize primitive roots on the main thread before spawning tasks.
    (void)F::getPrimRoots();
    (void)F::getPrimRootInvs();
  }

  // Step 1: build numChunks independent monic chunk polynomials in parallel.
  std::vector<std::vector<F> > polys(numChunks);
  pool_->parallelRun(numChunks, [&](unsigned int w) {
    const unsigned int start =
        static_cast<unsigned int>((static_cast<uint64_t>(size_) * w) / numChunks);
    const unsigned int end = static_cast<unsigned int>(
        (static_cast<uint64_t>(size_) * (w + 1u)) / numChunks);
    const unsigned int len = end - start;
    polys[w].resize(len + 1u);
    detail::buildMonicRootPolySeq<F>(entries_ + start, len, polys[w].data());
    polys[w][len].template setTo<1>();
  });

  // Step 2: parallel binary tree merge of the chunk polynomials.
  while (polys.size() > 1u) {
    const unsigned int nPairs = static_cast<unsigned int>(polys.size() / 2u);
    const bool hasOdd = (polys.size() & 1u) != 0u;
    std::vector<std::vector<F> > nextPolys(nPairs + (hasOdd ? 1u : 0u));

    pool_->parallelFor(0u, nPairs, [&](unsigned int k) {
      const std::vector<F>& left = polys[2u * k];
      const std::vector<F>& right = polys[2u * k + 1u];
      const unsigned int degA = static_cast<unsigned int>(left.size() - 1u);
      const unsigned int degB = static_cast<unsigned int>(right.size() - 1u);
      nextPolys[k].resize(degA + degB + 1u);
      detail::multiplyMonicPolys<F>(left.data(), degA, right.data(), degB,
                                    nextPolys[k].data(), canUseFft);
    });
    if (hasOdd) {
      nextPolys[nPairs] = std::move(polys.back());
    }
    polys.swap(nextPolys);
  }

  // Copy degree 0..size_-1 coefficients (leading x^size_ == 1 is implicit).
  const std::vector<F>& finalPoly = polys[0];
  for (unsigned int i = 0; i < size_; ++i) {
    rootPoly_[i] = finalPoly[i];
  }
}

template <class F>
QuadSolver<F>::~QuadSolver() {
  delete[] rootPoly_;
  delete[] entries_;
}

//==============================================================================
// solveTranspose: row-parallel across [0, size_) with per-thread batch inversion
//==============================================================================
template <class F>
void QuadSolver<F>::solveTranspose(const F* values, F* result) const {
  if (size_ == 0) {
    return;
  }
  if (size_ == 1) {
    result[0] = values[0];
    return;
  }

  const bool useParallel =
      pool_->size() > 1u && !util::ThreadPool::inWorker() &&
      size_ >= detail::quadParSolveMinSize<F>();

#ifdef __LP64__
  // Specialized Goldilocks path: 1-multiply synthetic division + per-chunk
  // batch inversion via unsigned Extended Euclidean GCD.
  if constexpr (math::is_goldilocks_field<F>::value) {
    constexpr unsigned int kStackCap = 256;
    uint64_t stackVal[kStackCap];
    boost::scoped_array<uint64_t> heapVal;
    uint64_t* __restrict__ valCopy = stackVal;
    if (size_ > kStackCap) {
      heapVal.reset(new uint64_t[size_]);
      valCopy = heapVal.get();
    }
    for (unsigned int j = 0; j < size_; ++j) {
      valCopy[j] = values[j].rawVal();
    }
    const uint64_t lastVal = valCopy[size_ - 1];
    const F* __restrict__ ent = entries_;
    const F* __restrict__ rp = rootPoly_;
    F* __restrict__ res = result;

    auto solveChunk = [&](unsigned int rowBegin, unsigned int rowEnd) {
      const unsigned int chunkLen = rowEnd - rowBegin;
      if (chunkLen == 0) {
        return;
      }
      uint64_t stackBuf[kStackCap * 2];
      boost::scoped_array<uint64_t> heapBuf;
      uint64_t* buf = stackBuf;
      if (chunkLen > kStackCap) {
        heapBuf.reset(new uint64_t[chunkLen * 2]);
        buf = heapBuf.get();
      }
      uint64_t* __restrict__ divs = buf;
      uint64_t* __restrict__ pref = buf + chunkLen;

      for (unsigned int idx = 0; idx < chunkLen; ++idx) {
        const unsigned int i = rowBegin + idx;
        uint64_t coeff = 1u;
        uint64_t div = 1u;
        uint64_t acc = lastVal;
        const uint64_t e = ent[i].rawVal();
        for (unsigned int j = size_ - 1; j > 0; --j) {
          coeff = math::GoldilocksMod::add(math::GoldilocksMod::mul(coeff, e),
                                           rp[j].rawVal());
          div =
              math::GoldilocksMod::add(math::GoldilocksMod::mul(div, e), coeff);
          acc = math::GoldilocksMod::add(
              acc, math::GoldilocksMod::mul(valCopy[j - 1], coeff));
        }
        if (div == 0) {
          F zeroDiv;
          zeroDiv.setRawVal(0);
          std::ostringstream errs;
          errs << "QuadVandermonde.solveTranspose: divisor " << zeroDiv
               << " has no inverse";
          throw std::runtime_error(errs.str());
        }
        res[i].setRawVal(acc);
        divs[idx] = div;
        pref[idx] = (idx == 0) ? div
                               : math::GoldilocksMod::mul(pref[idx - 1], div);
      }

      uint64_t invProd = math::ModOp<uint64_t>::inv_unsigned(
          pref[chunkLen - 1], math::GoldilocksMod::P);
      for (unsigned int idx = chunkLen - 1; idx > 0; --idx) {
        const unsigned int i = rowBegin + idx;
        const uint64_t invI = math::GoldilocksMod::mul(invProd, pref[idx - 1]);
        res[i].setRawVal(math::GoldilocksMod::mul(res[i].rawVal(), invI));
        invProd = math::GoldilocksMod::mul(invProd, divs[idx]);
      }
      res[rowBegin].setRawVal(
          math::GoldilocksMod::mul(res[rowBegin].rawVal(), invProd));
    };

    if (!useParallel) {
      solveChunk(0u, size_);
      return;
    }

    const unsigned int active =
        std::min(pool_->size(), (size_ + 7u) / 8u);
    const unsigned int rawChunk = (size_ + active - 1u) / active;
    // Align chunk size to 8 elements (64-byte cache line for 64-bit Goldilocks).
    const unsigned int chunk = ((rawChunk + 7u) / 8u) * 8u;
    pool_->parallelRun(active, [&](unsigned int w) {
      const unsigned int rowBegin = w * chunk;
      if (rowBegin < size_) {
        solveChunk(rowBegin, std::min(rowBegin + chunk, size_));
      }
    });
    return;
  }
#endif

  // Fast Montgomery path (with 8-row AVX2 lockstep solver for 31/30-bit primes):
  // pre-scales values[] once (O(n)), then runs row-parallel chunks with local
  // Montgomery's-trick batch inversion per thread.
  if constexpr (math::has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U r2 = mont.r2;

      constexpr unsigned int kStackCap = 256;
      U stackVal[kStackCap];
      boost::scoped_array<U> heapVal;
      U* __restrict__ valuesMont = stackVal;
      if (size_ > kStackCap) {
        heapVal.reset(new U[size_]);
        valuesMont = heapVal.get();
      }

      // Copy & pre-scale values[] before writing result[] (in-place safe).
      const U lastVal = values[size_ - 1].rawVal();
      for (unsigned int j = 0; j < size_; ++j) {
        valuesMont[j] = math::MontMod<U>::mul(values[j].rawVal(), r2, m, m_inv);
      }

      const F* __restrict__ ent = entries_;
      const F* __restrict__ rp = rootPoly_;
      F* __restrict__ res = result;
#if NTRP_HAS_AVX2_DISPATCH
      bool useAvx2 = false;
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        useAvx2 = math::avx2::isOddMod31(m) && math::avx2::avx2Supported();
      }
#endif

      auto solveChunk = [&](unsigned int rowBegin, unsigned int rowEnd) {
        const unsigned int chunkLen = rowEnd - rowBegin;
        if (chunkLen == 0) {
          return;
        }
        U stackBuf[kStackCap * 2];
        boost::scoped_array<U> heapBuf;
        U* buf = stackBuf;
        if (chunkLen > kStackCap) {
          heapBuf.reset(new U[chunkLen * 2]);
          buf = heapBuf.get();
        }
        U* __restrict__ divMont = buf;
        U* __restrict__ pref = buf + chunkLen;

        unsigned int idx = 0;
#if NTRP_HAS_AVX2_DISPATCH
        if constexpr (std::is_same_v<U, uint32_t> &&
                      sizeof(F) == sizeof(uint32_t)) {
          if (useAvx2 && chunkLen >= 8u) {
            // Process 8 rows at a time in YMM registers, broadcasting shared
            // rp[j] and valuesMont[j-1] across all 8 lanes.
            for (; idx + 8u <= chunkLen; idx += 8u) {
              const unsigned int rowBase = rowBegin + idx;
              uint32_t eMont8[8];
              uint32_t acc8[8];
              uint32_t div8[8];
              for (unsigned int k = 0; k < 8u; ++k) {
                eMont8[k] = math::MontMod<uint32_t>::mul(
                    ent[rowBase + k].rawVal(), r2, m, m_inv);
              }
              math::avx2::quadSolveTranspose8RowsAvx2(
                  size_, eMont8, reinterpret_cast<const uint32_t*>(rp),
                  valuesMont, lastVal, acc8, div8, m, m_inv);
              for (unsigned int k = 0; k < 8u; ++k) {
                const uint32_t div = div8[k];
                if (div == 0) {
                  F zeroDiv;
                  zeroDiv.setRawVal(0);
                  std::ostringstream errs;
                  errs << "QuadVandermonde.solveTranspose: divisor " << zeroDiv
                       << " has no inverse";
                  throw std::runtime_error(errs.str());
                }
                res[rowBase + k].setRawVal(acc8[k]);
                const uint32_t dMont =
                    math::MontMod<uint32_t>::mul(div, r2, m, m_inv);
                divMont[idx + k] = dMont;
                pref[idx + k] = (idx + k == 0)
                                    ? dMont
                                    : math::MontMod<uint32_t>::mul(
                                          pref[idx + k - 1], dMont, m, m_inv);
              }
            }
          }
        }
#endif

        for (; idx < chunkLen; ++idx) {
          const unsigned int i = rowBegin + idx;
          U coeff = 1u;
          U div = 1u;
          U acc = lastVal;
          const U eMont = math::MontMod<U>::mul(ent[i].rawVal(), r2, m, m_inv);
          for (unsigned int j = size_ - 1; j > 0; --j) {
            coeff = math::addNorm(math::MontMod<U>::mul(coeff, eMont, m, m_inv),
                                  rp[j].rawVal(), m);
            div = math::addNorm(math::MontMod<U>::mul(div, eMont, m, m_inv),
                                coeff, m);
            const U term =
                math::MontMod<U>::mul(valuesMont[j - 1], coeff, m, m_inv);
            acc = math::addNorm(acc, term, m);
          }
          if (div == 0) {
            F zeroDiv;
            zeroDiv.setRawVal(0);
            std::ostringstream errs;
            errs << "QuadVandermonde.solveTranspose: divisor " << zeroDiv
                 << " has no inverse";
            throw std::runtime_error(errs.str());
          }
          res[i].setRawVal(acc);
          const U dMont = math::MontMod<U>::mul(div, r2, m, m_inv);
          divMont[idx] = dMont;
          pref[idx] = (idx == 0)
                          ? dMont
                          : math::MontMod<U>::mul(pref[idx - 1], dMont, m, m_inv);
        }

        // Per-chunk batch inversion via Montgomery's trick (1 inversion).
        const U totalStd =
            math::MontMod<U>::fromMont(pref[chunkLen - 1], m, m_inv);
        U invProdMont = math::MontMod<U>::mul(
            math::ModOp<U>::inv_unsigned(totalStd, m), r2, m, m_inv);
        for (unsigned int k = chunkLen - 1; k > 0; --k) {
          const unsigned int i = rowBegin + k;
          const U invIMont =
              math::MontMod<U>::mul(invProdMont, pref[k - 1], m, m_inv);
          res[i].setRawVal(
              math::MontMod<U>::mul(res[i].rawVal(), invIMont, m, m_inv));
          invProdMont =
              math::MontMod<U>::mul(invProdMont, divMont[k], m, m_inv);
        }
        res[rowBegin].setRawVal(
            math::MontMod<U>::mul(res[rowBegin].rawVal(), invProdMont, m, m_inv));
      };

      if (!useParallel) {
        solveChunk(0u, size_);
        return;
      }

      // Align chunk size to 16 (32-bit, 64B cache line & 2x AVX2 tiles) or 8
      // (64-bit, 64B cache line) to avoid false sharing and partial AVX2 tiles.
      const unsigned int align = (sizeof(U) == 4) ? 16u : 8u;
      const unsigned int active =
          std::min(pool_->size(), (size_ + align - 1u) / align);
      const unsigned int rawChunk = (size_ + active - 1u) / active;
      const unsigned int chunk = ((rawChunk + align - 1u) / align) * align;
      pool_->parallelRun(active, [&](unsigned int w) {
        const unsigned int rowBegin = w * chunk;
        if (rowBegin < size_) {
          solveChunk(rowBegin, std::min(rowBegin + chunk, size_));
        }
      });
      return;
    }
  }

  // Generic path (Field_uint2x, CRT, CRT2) with row-parallel per-chunk batch
  // inversion. Snapshot values if result overlaps values for in-place safety.
  const F* valSrc = values;
  boost::scoped_array<F> valCopy;
  if (!math::detail::rangesDisjoint(result, values, size_)) {
    valCopy.reset(new F[size_]);
    for (unsigned int i = 0; i < size_; ++i) valCopy[i] = values[i];
    valSrc = valCopy.get();
  }

  auto solveGenericChunk = [&](unsigned int rowBegin, unsigned int rowEnd) {
    const unsigned int chunkLen = rowEnd - rowBegin;
    if (chunkLen == 0) {
      return;
    }
    boost::scoped_array<F> divs(new F[chunkLen]);
    F coeff;
    F div;
    for (unsigned int idx = 0; idx < chunkLen; ++idx) {
      const unsigned int i = rowBegin + idx;
      coeff.template setTo<1>();
      div.template setTo<1>();
      result[i] = valSrc[size_ - 1];
      for (unsigned int j = size_ - 1; j > 0; --j) {
        coeff *= entries_[i];
        coeff += rootPoly_[j];
        div *= entries_[i];
        div += coeff;
        result[i] += valSrc[j - 1] * coeff;
      }
      if (!div.hasInverse()) {
        std::ostringstream errs;
        errs << "QuadVandermonde.solveTranspose: divisor " << div
             << " has no inverse";
        throw std::runtime_error(errs.str());
      }
      divs[idx] = div;
    }
    math::batchDivideInPlace<F>(result + rowBegin, divs.get(), chunkLen);
  };

  if (!useParallel) {
    solveGenericChunk(0u, size_);
    return;
  }

  const unsigned int align = 8u;
  const unsigned int active =
      std::min(pool_->size(), (size_ + align - 1u) / align);
  const unsigned int rawChunk = (size_ + active - 1u) / active;
  const unsigned int chunk = ((rawChunk + align - 1u) / align) * align;
  pool_->parallelRun(active, [&](unsigned int w) {
    const unsigned int rowBegin = w * chunk;
    if (rowBegin < size_) {
      solveGenericChunk(rowBegin, std::min(rowBegin + chunk, size_));
    }
  });
}

//==============================================================================
// evaluate: point-parallel Horner evaluation across contiguous slices of j
//==============================================================================
template <class F>
void QuadSolver<F>::evaluate(const F* coeffs, F* result) const {
  if (size_ == 0) {
    return;
  }

  const bool useParallel =
      pool_->size() > 1u && !util::ThreadPool::inWorker() &&
      size_ >= detail::quadParEvalMinSize<F>();

  // Copy coeffs if result overlaps coeffs so workers read an immutable array.
  const F* coeffSrc = coeffs;
  boost::scoped_array<F> coeffCopy;
  if (!math::detail::rangesDisjoint(result, coeffs, size_)) {
    coeffCopy.reset(new F[size_]);
    for (unsigned int j = 0; j < size_; ++j) coeffCopy[j] = coeffs[j];
    coeffSrc = coeffCopy.get();
  }

#ifdef __LP64__
  // Specialized Goldilocks Horner evaluation: 1-multiply GoldilocksMod::mul.
  if constexpr (math::is_goldilocks_field<F>::value) {
    F* __restrict__ res = result;
    const F* __restrict__ ent = entries_;
    const uint64_t lastCoeff = coeffSrc[size_ - 1].rawVal();

    auto evalChunk = [&](unsigned int jBegin, unsigned int jEnd) {
      for (unsigned int j = jBegin; j < jEnd; ++j) {
        res[j].setRawVal(lastCoeff);
      }
      for (unsigned int i = size_ - 1; i > 0; --i) {
        const uint64_t c = coeffSrc[i - 1].rawVal();
        for (unsigned int j = jBegin; j < jEnd; ++j) {
          const uint64_t prod =
              math::GoldilocksMod::mul(res[j].rawVal(), ent[j].rawVal());
          res[j].setRawVal(math::GoldilocksMod::add(prod, c));
        }
      }
    };

    if (!useParallel) {
      evalChunk(0u, size_);
      return;
    }

    const unsigned int active =
        std::min(pool_->size(), (size_ + 7u) / 8u);
    const unsigned int rawChunk = (size_ + active - 1u) / active;
    const unsigned int chunk = ((rawChunk + 7u) / 8u) * 8u;
    pool_->parallelRun(active, [&](unsigned int w) {
      const unsigned int jBegin = w * chunk;
      if (jBegin < size_) {
        evalChunk(jBegin, std::min(jBegin + chunk, size_));
      }
    });
    return;
  }
#endif

  // Fast Montgomery Horner evaluation (8-wide AVX2 for 31/30-bit primes).
  if constexpr (math::has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U r2 = mont.r2;

      constexpr unsigned int kStackCap = 256;
      U stackEnt[kStackCap];
      boost::scoped_array<U> heapEnt;
      U* __restrict__ entriesMont = stackEnt;
      if (size_ > kStackCap) {
        heapEnt.reset(new U[size_]);
        entriesMont = heapEnt.get();
      }
      for (unsigned int j = 0; j < size_; ++j) {
        entriesMont[j] =
            math::MontMod<U>::mul(entries_[j].rawVal(), r2, m, m_inv);
      }

      F* __restrict__ res = result;
#if NTRP_HAS_AVX2_DISPATCH
      bool useAvx2 = false;
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        useAvx2 = math::avx2::isOddMod31(m) && math::avx2::avx2Supported();
      }
#endif
      const U lastCoeff = coeffSrc[size_ - 1].rawVal();

      auto evalChunk = [&](unsigned int jBegin, unsigned int jEnd) {
        const unsigned int chunkLen = jEnd - jBegin;
        if (chunkLen == 0) {
          return;
        }
#if NTRP_HAS_AVX2_DISPATCH
        if constexpr (std::is_same_v<U, uint32_t> &&
                      sizeof(F) == sizeof(uint32_t)) {
          if (useAvx2 && chunkLen >= 8u) {
            math::avx2::quadEvaluateAvx2(
                size_, chunkLen, reinterpret_cast<const uint32_t*>(coeffSrc),
                entriesMont + jBegin,
                reinterpret_cast<uint32_t*>(res + jBegin), m, m_inv);
            return;
          }
        }
#endif
        for (unsigned int j = jBegin; j < jEnd; ++j) {
          res[j].setRawVal(lastCoeff);
        }
        for (unsigned int i = size_ - 1; i > 0; --i) {
          const U c = coeffSrc[i - 1].rawVal();
          for (unsigned int j = jBegin; j < jEnd; ++j) {
            const U prod =
                math::MontMod<U>::mul(res[j].rawVal(), entriesMont[j], m, m_inv);
            res[j].setRawVal(math::addNorm(prod, c, m));
          }
        }
      };

      if (!useParallel) {
        evalChunk(0u, size_);
        return;
      }

      const unsigned int align = (sizeof(U) == 4) ? 16u : 8u;
      const unsigned int active =
          std::min(pool_->size(), (size_ + align - 1u) / align);
      const unsigned int rawChunk = (size_ + active - 1u) / active;
      const unsigned int chunk = ((rawChunk + align - 1u) / align) * align;
      pool_->parallelRun(active, [&](unsigned int w) {
        const unsigned int jBegin = w * chunk;
        if (jBegin < size_) {
          evalChunk(jBegin, std::min(jBegin + chunk, size_));
        }
      });
      return;
    }
  }

  // Generic Horner evaluation (Field_uint2x, CRT, CRT2).
  auto evalGenericChunk = [&](unsigned int jBegin, unsigned int jEnd) {
    for (unsigned int j = jBegin; j < jEnd; ++j) {
      result[j] = coeffSrc[size_ - 1];
    }
    for (unsigned int i = size_ - 1; i > 0; --i) {
      for (unsigned int j = jBegin; j < jEnd; ++j) {
        result[j] *= entries_[j];
        result[j] += coeffSrc[i - 1];
      }
    }
  };

  if (!useParallel) {
    evalGenericChunk(0u, size_);
    return;
  }

  const unsigned int align = 8u;
  const unsigned int active =
      std::min(pool_->size(), (size_ + align - 1u) / align);
  const unsigned int rawChunk = (size_ + active - 1u) / active;
  const unsigned int chunk = ((rawChunk + align - 1u) / align) * align;
  pool_->parallelRun(active, [&](unsigned int w) {
    const unsigned int jBegin = w * chunk;
    if (jBegin < size_) {
      evalGenericChunk(jBegin, std::min(jBegin + chunk, size_));
    }
  });
}

}  // namespace math::vandermonde
