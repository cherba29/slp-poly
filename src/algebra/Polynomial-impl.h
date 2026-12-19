#ifndef NTRP_ALGEBRA_POLYNOMIAL_H
#error "Do not include this file. This is used internally by Polynomial.h"
#endif

/**
 * @file Polynomial-Impl.h
 */

#include <sstream>

namespace algebra {

template <typename F>
Polynomial<F>::Polynomial(const std::vector<std::string>& varNames,
                          unsigned int nTerms)
    : nTerms_(nTerms),
      nVars_(static_cast<unsigned int>(varNames.size())),
      varNames_(varNames),
      terms_(static_cast<size_t>(nTerms) * static_cast<size_t>(nVars_)),
      coeffs_(static_cast<size_t>(nTerms)) {}

template <typename F>
F Polynomial<F>::monValue(int t, const F* vals) const {
  F prod;
  prod.template setTo<1>();
  const int* term =
      terms_.data() + static_cast<size_t>(t) * static_cast<size_t>(nVars_);
  for (unsigned int i = 0; i < nVars_; i++) {
    prod *= vals[i].getPow(term[i]);
  }
  return prod;
}

template <typename F>
F Polynomial<F>::operator()(const F* vals) const {
  F sum;
  sum.template setTo<0>();
  if (nTerms_ == 0) {
    return sum;
  }
  if (nVars_ == 0) {
    for (unsigned int i = 0; i < nTerms_; ++i) {
      sum += coeffs_[i];
    }
    return sum;
  }

  // Precompute per-variable power tables powTable[j][0..maxDeg[j]] once per
  // evaluation when worthwhile, turning O(nTerms * nVars * log(deg)) repeated
  // binary exponentiations into O(1) L1-cache lookups.
  constexpr int kMaxTableDeg = 4096;
  std::vector<int> maxDeg(nVars_, 0);
  std::vector<size_t> varOffset(nVars_, 0);
  std::vector<bool> useTable(nVars_, false);
  size_t totalTableSize = 0;

  if (nTerms_ > 2u) {
    const int* term = terms_.data();
    for (unsigned int i = 0; i < nTerms_; ++i, term += nVars_) {
      for (unsigned int j = 0; j < nVars_; ++j) {
        if (term[j] > maxDeg[j]) {
          maxDeg[j] = term[j];
        }
      }
    }
    for (unsigned int j = 0; j < nVars_; ++j) {
      if (maxDeg[j] >= 0 && maxDeg[j] <= kMaxTableDeg) {
        useTable[j] = true;
        varOffset[j] = totalTableSize;
        totalTableSize += static_cast<size_t>(maxDeg[j]) + 1u;
      }
    }
  }

  std::vector<F> powTable(totalTableSize);
  for (unsigned int j = 0; j < nVars_; ++j) {
    if (!useTable[j]) {
      continue;
    }
    F* tbl = powTable.data() + varOffset[j];
    tbl[0].template setTo<1>();
    const int md = maxDeg[j];
    for (int d = 1; d <= md; ++d) {
      tbl[d] = tbl[d - 1] * vals[j];
    }
  }

  const int* term = terms_.data();
  for (unsigned int i = 0; i < nTerms_; ++i, term += nVars_) {
    F prod = coeffs_[i];
    for (unsigned int j = 0; j < nVars_; ++j) {
      const int deg = term[j];
      if (deg == 0) {
        continue;
      }
      if (useTable[j] && deg > 0) {
        prod *= powTable[varOffset[j] + static_cast<size_t>(deg)];
      } else {
        prod *= vals[j].getPow(deg);
      }
    }
    sum += prod;
  }
  return sum;
}

template <typename F>
int Polynomial<F>::getMaxDegree(int varIdx) const {
  if (nTerms_ < 1) return -1;
  const int* term = terms_.data() + varIdx;
  int max = *term;  // Degree in first term
  for (unsigned int i = 1; i < nTerms_; ++i) {
    term += nVars_;
    max = std::max(max, *term);
  }
  return max;
}

template <typename F>
int Polynomial<F>::getTotDegree() const {
  int max = -1;
  const int* term = terms_.data();
  for (unsigned int i = 0; i < nTerms_; ++i) {
    int deg = 0;
    for (unsigned int j = 0; j < nVars_; ++j, ++term) {
      deg += *term;
    }
    max = std::max(max, deg);
  }
  return max;
}

template <typename F>
std::string Polynomial<F>::getShortName() const {
  std::ostringstream oss;
  oss << '[';
  for (size_t i = 0; i < nVars_; i++) {
    if (i) {
      oss << ",";
    }
    oss << varNames_[i];
  }
  oss << ']';
  return oss.str();
}

template <typename F>
int Polynomial<F>::getMinDegree(int varIdx) const {
  if (nTerms_ < 1) return -1;
  const int* term = terms_.data() + varIdx;
  int min = *term;
  for (unsigned int i = 1; i < nTerms_; ++i) {
    term += nVars_;
    min = std::min(min, *term);
  }
  return min;
}

template <typename F>
void Polynomial<F>::removeZeroTerms() {
  unsigned int i = 0;
  for (unsigned int t = 0; t < nTerms_; ++t) {
    if (!coeffs_[t].template is<0>()) {
      if (t != i) {  // copy t term to i term
        coeffs_[i] = coeffs_[t];
        const size_t dstBase = static_cast<size_t>(nVars_) * i;
        const size_t srcBase = static_cast<size_t>(nVars_) * t;
        for (unsigned int j = 0; j < nVars_; ++j) {
          terms_[dstBase + j] = terms_[srcBase + j];
        }
      }
      ++i;
    }
  }
  nTerms_ = i;
  coeffs_.resize(nTerms_);
  terms_.resize(static_cast<size_t>(nTerms_) * static_cast<size_t>(nVars_));
}

template <typename F>
std::ostream& operator<<(std::ostream& os, const algebra::Polynomial<F>& p) {
  unsigned int n = p.getNumberOfTerms();
  unsigned int nVars = p.getNumberOfVariables();
  //  for (int i = 0; i < n; i++) {
  //    os << '+' << p.getCoeff(i);
  //    for (int j = 0; j < nVars; j++) {
  //      os << '*' << p.getVarName(j) << '^' << p.getDegree(i,j);
  //    }
  //  }
  //  return os;
  for (unsigned int i = 0; i < n; i++) {
    bool firstItem = true;
    F coeff = p.getCoeff(i);
    if (coeff.template is<-1>()) {
      os << '-';
    } else if (coeff.template is<1>()) {
      if (i) {
        os << '+';
      }
    } else {
      if (coeff.isPositive() && i) {
        os << '+';
      }
      os << coeff;
      firstItem = false;
    }
    for (unsigned int j = 0; j < nVars; ++j) {
      int deg = p.getDegree(i, j);
      if (deg != 0) {
        if (firstItem) {
          firstItem = false;
        } else {
          os << '*';
        }
        os << p.getVarName(j);
        if (deg != 1) {
          os << '^' << deg;
        }
      }
    }
    if (firstItem) {
      os << 1;
    }
  }
  if (n < 1) {
    os << 0;
  }
  return os;
}

}  // namespace algebra
