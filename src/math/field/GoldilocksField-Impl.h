#ifndef NTRP_MATH_FIELD_GOLDILOCKS_FIELD_H_
#error "Do not include this file. This is used internally by GoldilocksField.h"
#endif

/**
 * @file GoldilocksField-Impl.h
 * @brief Implementation of math::field::GoldilocksField (p = 2^64 - 2^32 + 1).
 */

#include <cstdio>  // snprintf

namespace math::field {

__forceinline GoldilocksField::GoldilocksField(sbase_type v) { setTo(v); }

__forceinline void GoldilocksField::setTo(sbase_type v) {
  if (v < 0) {
    // Negate in unsigned arithmetic to handle INT64_MIN without signed UB.
    const ubase_type neg =
        static_cast<ubase_type>(0) - static_cast<ubase_type>(v);
    const ubase_type rem = (neg < MOD) ? neg : (neg % MOD);
    val_ = (rem == 0) ? 0 : (MOD - rem);
  } else {
    const ubase_type uv = static_cast<ubase_type>(v);
    val_ = (uv < MOD) ? uv : (uv % MOD);
  }
}

__forceinline GoldilocksField& GoldilocksField::random() {
  // Single conditional subtract covers [0, 2^64) -> [0, MOD) without division
  // (MOD = 2^64 - 2^32 + 1, so only the top 2^32 - 1 values exceed MOD).
  const ubase_type r = math::random<ubase_type>::get();
  val_ = (r >= MOD) ? (r - MOD) : r;
  return *this;
}

__forceinline GoldilocksField& GoldilocksField::invertableRandom() {
  do {
    random();
  } while (val_ == 0);
  return *this;
}

__forceinline GoldilocksField GoldilocksField::operator-() const {
  GoldilocksField r;
  r.val_ = val_ ? (MOD - val_) : 0;
  return r;
}

__forceinline GoldilocksField& GoldilocksField::operator+=(
    const GoldilocksField& right) {
  val_ = math::GoldilocksMod::add(val_, right.val_);
  return *this;
}

__forceinline GoldilocksField& GoldilocksField::operator-=(
    const GoldilocksField& right) {
  val_ = math::GoldilocksMod::sub(val_, right.val_);
  return *this;
}

__forceinline GoldilocksField& GoldilocksField::operator*=(
    const GoldilocksField& right) {
  val_ = math::GoldilocksMod::mul(val_, right.val_);
  return *this;
}

__forceinline GoldilocksField GoldilocksField::operator+(
    const GoldilocksField& right) const {
  GoldilocksField r;
  r.val_ = math::GoldilocksMod::add(val_, right.val_);
  return r;
}

__forceinline GoldilocksField GoldilocksField::operator-(
    const GoldilocksField& right) const {
  GoldilocksField r;
  r.val_ = math::GoldilocksMod::sub(val_, right.val_);
  return r;
}

__forceinline GoldilocksField GoldilocksField::operator*(
    const GoldilocksField& right) const {
  GoldilocksField r;
  r.val_ = math::GoldilocksMod::mul(val_, right.val_);
  return r;
}

__forceinline GoldilocksField GoldilocksField::operator/(
    const GoldilocksField& right) const {
  return (right.getInverse() *= *this);
}

__forceinline GoldilocksField& GoldilocksField::sqr() {
  val_ = math::GoldilocksMod::sqr(val_);
  return *this;
}

__forceinline GoldilocksField& GoldilocksField::invert() {
  ASSERT0(val_ != 0).msg("Can't invert zero element");
  val_ = math::ModOp<ubase_type>::inv_unsigned(val_, MOD);
  ASSERT1(val_ != 0).msg("Inversion resulted in zero");
  return *this;
}

__forceinline GoldilocksField& GoldilocksField::powerBy(unsigned int p) {
  if (p == 1) {
    return *this;
  }
  if (p == 0) {
    val_ = 1;
    return *this;
  }
  ubase_type base = val_;
  ubase_type acc = 1;
  for (;;) {
    if (p & 1u) acc = math::GoldilocksMod::mul(acc, base);
    p >>= 1u;
    if (!p) break;
    base = math::GoldilocksMod::sqr(base);
  }
  val_ = acc;
  return *this;
}

__forceinline GoldilocksField GoldilocksField::getPow(ubase_type p) const {
  GoldilocksField r;
  if (p == 1) {
    r.val_ = val_;
    return r;
  }
  if (p == 0) {
    r.val_ = 1;
    return r;
  }
  ubase_type base = val_;
  ubase_type acc = 1;
  for (;;) {
    if (p & 1u) acc = math::GoldilocksMod::mul(acc, base);
    p >>= 1u;
    if (!p) break;
    base = math::GoldilocksMod::sqr(base);
  }
  r.val_ = acc;
  return r;
}

__forceinline GoldilocksField GoldilocksField::getSqrt() const {
  GoldilocksField a;
  a.val_ = math::ModOp<ubase_type>::sqrt(val_, MOD);
  return a;
}

__forceinline void GoldilocksField::add(GoldilocksField* dest,
                                        const GoldilocksField& src1,
                                        const GoldilocksField& src2) {
  dest->val_ = math::GoldilocksMod::add(src1.val_, src2.val_);
}

__forceinline void GoldilocksField::add(GoldilocksField* dest,
                                        const GoldilocksField* src1,
                                        const GoldilocksField* src2, int n) {
  if (n > 0) {
    math::BulkOps<GoldilocksField>::add(dest, src1, src2,
                                        static_cast<unsigned int>(n));
  }
}

__forceinline void GoldilocksField::add(GoldilocksField* dest,
                                        const GoldilocksField* src1,
                                        const GoldilocksField& src2, int n) {
  if (n > 0) {
    math::BulkOps<GoldilocksField>::addScalar(dest, src1, src2,
                                              static_cast<unsigned int>(n));
  }
}

__forceinline void GoldilocksField::add(GoldilocksField* dest,
                                        const GoldilocksField* src1, int n) {
  if (n > 0) {
    math::BulkOps<GoldilocksField>::addInPlace(dest, src1,
                                               static_cast<unsigned int>(n));
  }
}

__forceinline void GoldilocksField::subtract(GoldilocksField* dest,
                                             const GoldilocksField& src1,
                                             const GoldilocksField& src2) {
  dest->val_ = math::GoldilocksMod::sub(src1.val_, src2.val_);
}

__forceinline void GoldilocksField::subtract(GoldilocksField* dest,
                                             const GoldilocksField* src1,
                                             const GoldilocksField* src2,
                                             int n) {
  if (n > 0) {
    math::BulkOps<GoldilocksField>::sub(dest, src1, src2,
                                        static_cast<unsigned int>(n));
  }
}

__forceinline void GoldilocksField::subtract(GoldilocksField* dest,
                                             const GoldilocksField* src1,
                                             const GoldilocksField& src2,
                                             int n) {
  if (n > 0) {
    math::BulkOps<GoldilocksField>::subScalar(dest, src1, src2,
                                              static_cast<unsigned int>(n));
  }
}

__forceinline void GoldilocksField::subtract(GoldilocksField* dest,
                                             const GoldilocksField* src1,
                                             int n) {
  if (n > 0) {
    math::BulkOps<GoldilocksField>::subInPlace(dest, src1,
                                               static_cast<unsigned int>(n));
  }
}

__forceinline void GoldilocksField::neg(GoldilocksField* dest,
                                        const GoldilocksField& src) {
  dest->val_ = src.val_ ? (MOD - src.val_) : 0;
}

__forceinline void GoldilocksField::multiply(GoldilocksField* dest,
                                             const GoldilocksField& src1,
                                             const GoldilocksField& src2) {
  dest->val_ = math::GoldilocksMod::mul(src1.val_, src2.val_);
}

__forceinline void GoldilocksField::multiply(GoldilocksField* dest,
                                             const GoldilocksField* src1,
                                             const GoldilocksField* src2,
                                             int n) {
  if (n > 0) {
    math::BulkOps<GoldilocksField>::mul(dest, src1, src2,
                                        static_cast<unsigned int>(n));
  }
}

__forceinline void GoldilocksField::multiply(GoldilocksField* dest,
                                             const GoldilocksField* src1,
                                             const GoldilocksField& src2,
                                             int n) {
  if (n > 0) {
    math::BulkOps<GoldilocksField>::mulScalar(dest, src1, src2,
                                              static_cast<unsigned int>(n));
  }
}

__forceinline void GoldilocksField::multiply(GoldilocksField* dest,
                                             const GoldilocksField* src1,
                                             int n) {
  if (n > 0) {
    math::BulkOps<GoldilocksField>::mulInPlace(dest, src1,
                                               static_cast<unsigned int>(n));
  }
}

__forceinline void GoldilocksField::divide(GoldilocksField* dest,
                                           const GoldilocksField& src1,
                                           const GoldilocksField& src2) {
  dest->val_ =
      math::GoldilocksMod::mul(src1.val_, src2.getInverse().rawVal());
}

__forceinline void GoldilocksField::pow(GoldilocksField* dest,
                                        const GoldilocksField& src,
                                        unsigned int p) {
  *dest = src;
  dest->powerBy(p);
}

inline void GoldilocksField::toString(char* buffer) const {
  snprintf(buffer, getMaxStringRepLength(), "%lld",
           (val_ <= POS) ? static_cast<long long>(val_)
                         : -static_cast<long long>(MOD - val_));
}

inline bool GoldilocksField::init() {
  if (!initialized_) {
    // Compute 2^k-th primitive roots of unity (k = 1..32) and their inverses.
    // Standard form is used directly in Goldilocks FFT butterflies (no R scale).
    computePrimitiveRoots<GoldilocksField>(GoldilocksField(-1), primRoots_,
                                           primRootInvs_, kMaxOrder);
    initialized_ = true;
  }
  return true;
}

}  // namespace math::field
