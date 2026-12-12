#ifndef NTRP_MATH_VANDERMONDE_QUAD_SOLVER_H
#error "Do not include this file. This is used internaly by QuadSolver.h"
#endif

/**
 * @file QuadSolver-Impl.h
 * @brief Implementation of quadratic vandermonde solver
 */

#include "math/util/modular-x86.h"

#include <boost/scoped_array.hpp>
#include <sstream>
#include <stdexcept>

namespace math::vandermonde {

template <class F>
QuadSolver<F>::QuadSolver(unsigned int size, const F* entries) {
  size_ = size;
  entries_ = new F[size_];
  rootPoly_ = new F[size_];

  // Lagrange polynomial rootPoly_(x) ==
  //   (x - entries[0])*...*(x - entries[size-1])
  // Fast Montgomery path: pre-scales coeff = -entries[i] by R once per outer
  // iteration so the O(n^2) inner loop keeps rootPoly_ in standard form while
  // using 6-instruction montMul and hoisted register constants.
  if constexpr (math::has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U r2 = mont.r2;
      F* __restrict__ ent = entries_;
      F* __restrict__ rp = rootPoly_;
      for (unsigned int i = 0; i < size; ++i) {
        const U ei = entries[i].rawVal();
        ent[i].setRawVal(ei);
        const U negE = ei ? (m - ei) : U(0);  // -entries[i] mod m
        rp[i].setRawVal(negE);
        // Convert coeff = -entries[i] into Montgomery form once for the j loop.
        const U coeffMont = math::MontMod<U>::mul(negE, r2, m, m_inv);
        for (unsigned int j = i; j > 0; --j) {
          const U prev = rp[j - 1].rawVal();  // Load rootPoly_[j - 1] once
          rp[j].setRawVal(math::addNorm(rp[j].rawVal(), prev, m));
          // montMul(prev_std, coeff * R) == prev * coeff mod m (standard form).
          rp[j - 1].setRawVal(math::MontMod<U>::mul(prev, coeffMont, m, m_inv));
        }
      }
      return;
    }
  }

  F coeff;
  for (unsigned int i = 0; i < size; i++) {
    entries_[i] = entries[i];
    rootPoly_[i] = coeff = -entries[i];
    for (unsigned int j = i; j > 0; j--) {
      rootPoly_[j] += rootPoly_[j - 1];
      rootPoly_[j - 1] *= coeff;
    }
  }
}

template <class F>
QuadSolver<F>::~QuadSolver() {
  delete[] rootPoly_;
  delete[] entries_;
}

template <class F>
void QuadSolver<F>::solveTranspose(const F* values, F* result) {
  if (size_ == 0) {
    return;
  }
  if (size_ == 1) {
    result[0] = values[0];
    return;
  }

  // Fast Montgomery path: converts values[] once (O(n)) and entries_[i] once
  // per row so all 3 inner-loop multiplies use 6-instruction montMul while
  // accumulators stay in standard form, then replaces size_ divisions with a
  // single batch inversion via Montgomery's trick.
  if constexpr (math::has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U r2 = mont.r2;

      // Single scratch buffer split into 3 arrays of length size_:
      // valuesMont, divMont, and Montgomery prefix products pref.
      constexpr unsigned int kStackCap = 256;
      U stackBuf[kStackCap * 3];
      boost::scoped_array<U> heapBuf;
      U* buf = stackBuf;
      if (size_ > kStackCap) {
        heapBuf.reset(new U[size_ * 3]);
        buf = heapBuf.get();
      }
      U* __restrict__ valuesMont = buf;
      U* __restrict__ divMont = buf + size_;
      U* __restrict__ pref = buf + (size_ << 1);

      // Copy & pre-scale values[] before writing result[], which also makes
      // in-place calls (values == result) aliasing-safe.
      const U lastVal = values[size_ - 1].rawVal();
      for (unsigned int j = 0; j < size_; ++j) {
        valuesMont[j] = math::MontMod<U>::mul(values[j].rawVal(), r2, m, m_inv);
      }

      const F* __restrict__ ent = entries_;
      const F* __restrict__ rp = rootPoly_;
      F* __restrict__ res = result;

      for (unsigned int i = 0; i < size_; ++i) {
        U coeff = 1u;      // Leading coefficient of Q_i(x) = rootPoly(x)/(x - e_i)
        U div = 1u;        // Accumulates Q_i(e_i) = rootPoly'(e_i)
        U acc = lastVal;   // Accumulates dot(values, coeffs of Q_i)
        const U eMont = math::MontMod<U>::mul(ent[i].rawVal(), r2, m, m_inv);
        for (unsigned int j = size_ - 1; j > 0; --j) {
          // Synthetic division step: coeff = coeff * e_i + rootPoly_[j]
          coeff = math::addNorm(math::MontMod<U>::mul(coeff, eMont, m, m_inv),
                                rp[j].rawVal(), m);
          // Horner evaluation of Q_i(e_i): div = div * e_i + coeff
          div = math::addNorm(math::MontMod<U>::mul(div, eMont, m, m_inv),
                              coeff, m);
          // Accumulate inner product: acc += values[j - 1] * coeff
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
        // Lift div into Montgomery form and extend prefix product pref[i].
        const U dMont = math::MontMod<U>::mul(div, r2, m, m_inv);
        divMont[i] = dMont;
        pref[i] =
            (i == 0) ? dMont : math::MontMod<U>::mul(pref[i - 1], dMont, m, m_inv);
      }

      // Batch inversion via Montgomery's trick: 1 inversion for all size_ rows.
      // invProdMont stays in Montgomery form so invIMont * res[i] yields
      // standard-form res[i] / div_i directly.
      const U totalStd = math::MontMod<U>::fromMont(pref[size_ - 1], m, m_inv);
      U invProdMont = math::MontMod<U>::mul(
          math::ModOp<U>::inv_unsigned(totalStd, m), r2, m, m_inv);
      for (unsigned int i = size_ - 1; i > 0; --i) {
        const U invIMont =
            math::MontMod<U>::mul(invProdMont, pref[i - 1], m, m_inv);
        res[i].setRawVal(
            math::MontMod<U>::mul(res[i].rawVal(), invIMont, m, m_inv));
        invProdMont = math::MontMod<U>::mul(invProdMont, divMont[i], m, m_inv);
      }
      res[0].setRawVal(
          math::MontMod<U>::mul(res[0].rawVal(), invProdMont, m, m_inv));
      return;
    }
  }

  // Generic path (Field_uint2x, CRT, CRT2) with batch inversion.
  // Snapshot values if result overlaps values so in-place calls stay safe.
  const F* valSrc = values;
  boost::scoped_array<F> valCopy;
  if (!math::detail::rangesDisjoint(result, values, size_)) {
    valCopy.reset(new F[size_]);
    for (unsigned int i = 0; i < size_; ++i) valCopy[i] = values[i];
    valSrc = valCopy.get();
  }
  boost::scoped_array<F> divs(new F[size_]);
  F coeff;
  F div;
  for (unsigned int i = 0; i < size_; ++i) {
    coeff.template setTo<1>();
    div.template setTo<1>();
    result[i] = valSrc[size_ - 1];
    for (unsigned int j = size_ - 1; j > 0; j--) {
      // coeff == coefficient of x^j of rootPoly_[i](x)
      //       == rootPoly_(x)/(x - entries_[i])
      coeff *= entries_[i];
      coeff += rootPoly_[j];
      div *= entries_[i];
      div += coeff;
      result[i] += valSrc[j - 1] * coeff;
    }
    // div = _rootPoly[i](_entries[i])
    if (!div.hasInverse()) {
      std::ostringstream errs;
      errs << "QuadVandermonde.solveTranspose: divisor " << div
           << " has no inverse";
      throw std::runtime_error(errs.str());
    }
    divs[i] = div;
  }
  // Divide all size_ rows using 1 field inversion instead of size_ inversions.
  math::batchDivideInPlace<F>(result, divs.get(), size_);
}

template <class F>
void QuadSolver<F>::evaluate(const F* coeffs, F* result) {
  if (size_ == 0) {
    return;
  }

  // Fast Montgomery Horner evaluation: converts entries_[] once (O(n)) so the
  // O(n^2) inner loop uses 6-instruction montMul with hoisted modulus constants.
  if constexpr (math::has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U r2 = mont.r2;

      // Pre-scale evaluation points entries_[j] into Montgomery form once.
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

      // Copy coeffs if result overlaps coeffs so res can be __restrict__.
      const F* coeffSrc = coeffs;
      boost::scoped_array<F> coeffCopy;
      if (!math::detail::rangesDisjoint(result, coeffs, size_)) {
        coeffCopy.reset(new F[size_]);
        for (unsigned int j = 0; j < size_; ++j) coeffCopy[j] = coeffs[j];
        coeffSrc = coeffCopy.get();
      }

      F* __restrict__ res = result;
      const U lastCoeff = coeffSrc[size_ - 1].rawVal();
      for (unsigned int j = 0; j < size_; ++j) {
        res[j].setRawVal(lastCoeff);
      }
      // Horner's rule across all size_ points simultaneously (unit-stride in j).
      for (unsigned int i = size_ - 1; i > 0; --i) {
        const U c = coeffSrc[i - 1].rawVal();
        for (unsigned int j = 0; j < size_; ++j) {
          const U prod =
              math::MontMod<U>::mul(res[j].rawVal(), entriesMont[j], m, m_inv);
          res[j].setRawVal(math::addNorm(prod, c, m));
        }
      }
      return;
    }
  }

  unsigned int i, j;
  for (j = 0; j < size_; ++j) result[j] = coeffs[size_ - 1];
  for (i = size_ - 1; i > 0; i--) {
    for (j = 0; j < size_; ++j) {
      result[j] *= entries_[j];
      result[j] += coeffs[i - 1];
    }
  }
}

}  // namespace math::vandermonde
