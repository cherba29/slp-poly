#ifndef NTRP_MATH_FIELD_UINT_H_
#error "Do not include this file. This is used internally by Field_uint.h"
#endif

/**
 * @file Field_uint64-Impl.h Implementation of math::Field_uint64<MOD>
 */

#include "math/util/modular-x86.h"

#include <cstdio>  // for snprintf

namespace math::field {

// Constructor for base type
// template <typename UIntType, UIntType MOD> __forceinline
// Field_uint<UIntType,MOD>::Field_uint(typename
// Field_uint<UIntType,MOD>::ubase_type v) {
//  val_ = v % MOD;
//}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>::Field_uint(
    typename Field_uint<UIntType, MOD>::sbase_type v) {
  setTo(v);
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::setTo(
    typename Field_uint<UIntType, MOD>::sbase_type v) {
  if (v < 0) {
    const ubase_type neg =
        static_cast<ubase_type>(0) - static_cast<ubase_type>(v);
    const ubase_type rem = (neg < MOD) ? neg : (neg % MOD);
    val_ = (rem == 0) ? 0 : (MOD - rem);
  } else {
    const ubase_type uv = static_cast<ubase_type>(v);
    val_ = (uv < MOD) ? uv : (uv % MOD);
  }
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>& Field_uint<UIntType, MOD>::operator+=(
    const Field_uint<UIntType, MOD>& right) {
  val_ = math::addNorm(val_, right.val_, MOD);
  return *this;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD> Field_uint<UIntType, MOD>::operator+(
    const Field_uint<UIntType, MOD>& right) const {
  Field_uint<UIntType, MOD> A;
  A.val_ = math::addNorm(val_, right.val_, MOD);
  return A;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD> Field_uint<UIntType, MOD>::operator-(
    const Field_uint<UIntType, MOD>& right) const {
  Field_uint<UIntType, MOD> A;
  A.val_ = math::subNorm(val_, right.val_, MOD);
  return A;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD> Field_uint<UIntType, MOD>::operator*(
    const Field_uint<UIntType, MOD>& right) const {
  Field_uint<UIntType, MOD> r;
  r.val_ = math::mulConst<UIntType, MOD>(val_, right.val_);
  return r;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD> Field_uint<UIntType, MOD>::operator/(
    const Field_uint<UIntType, MOD>& right) const {
  return ((right.getInverse()) *= *this);
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>& Field_uint<UIntType, MOD>::random() {
  val_ = math::random<typename Field_uint::ubase_type>::get() % MOD;
  return *this;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>&
Field_uint<UIntType, MOD>::invertableRandom() {
  do {
    random();
  } while (is<0>());
  return *this;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::divide(
    Field_uint<UIntType, MOD>* dest, const Field_uint<UIntType, MOD>& src1,
    const Field_uint<UIntType, MOD>& src2) {
  Field_uint<UIntType, MOD>::multiply(dest, src1, src2.getInverse());
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline bool Field_uint<UIntType, MOD>::operator==(
    const Field_uint<UIntType, MOD>& right) const {
  return val_ == right.val_;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline bool Field_uint<UIntType, MOD>::operator!=(
    const Field_uint<UIntType, MOD>& right) const {
  return val_ != right.val_;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD> Field_uint<UIntType, MOD>::operator-()
    const {
  Field_uint<UIntType, MOD> r;
  if (val_)
    r.val_ = MOD - val_;
  else
    r.val_ = 0;
  return r;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>& Field_uint<UIntType, MOD>::operator-=(
    const Field_uint<UIntType, MOD>& right) {
  val_ = math::subNorm(val_, right.val_, MOD);
  return *this;
}

//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>& Field_uint<UIntType, MOD>::operator*=(
    const Field_uint<UIntType, MOD>& m) {
  val_ = math::mulConst<UIntType, MOD>(val_, m.val_);
  return *this;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD> Field_uint<UIntType, MOD>::getPow(
    ubase_type p) const {
  Field_uint<UIntType, MOD> A;
  if (p == 1) {
    A.val_ = val_;
    return A;
  }
  A.val_ = 1;
  if (p == 0) {
    return A;
  }

  Field_uint<UIntType, MOD> r(*this);
  // r.val_ = val_;

  ubase_type pw = p;
  for (;;) {
    if (pw & 1) A *= r;
    pw >>= 1;
    if (!pw) break;
    r.sqr();
  };
  return A;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>& Field_uint<UIntType, MOD>::sqr() {
  val_ = math::mulConst<UIntType, MOD>(val_, val_);
  return *this;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>& Field_uint<UIntType, MOD>::invert() {
  ASSERT0(val_ != 0).msg("Can't invert zero element");
  val_ = ModOp<UIntType>::inv_unsigned(val_, MOD);

  ASSERT1(val_ != 0).msg("Inversion resulted in zero");
  return *this;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>& Field_uint<UIntType, MOD>::powerBy(
    unsigned int p) {
  if (p == 1) {
    return *this;
  }
  if (p == 0) {
    val_ = 1;
    return *this;
  }

  Field_uint<UIntType, MOD> r(*this);
  val_ = 1;
  for (;;) {
    if (p & 1) operator*=(r);
    p >>= 1;
    if (!p) break;
    r.sqr();
  }
  return *this;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD> Field_uint<UIntType, MOD>::getSqrt()
    const {
  Field_uint<UIntType, MOD> a;
  a.val_ = ModOp<UIntType>::sqrt(val_, MOD);
  return a;
}

//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::multiply(
    Field_uint<UIntType, MOD>* dest, const Field_uint<UIntType, MOD>& src1,
    const Field_uint<UIntType, MOD>& src2) {
  dest->val_ = math::mulConst<UIntType, MOD>(src1.val_, src2.val_);
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::multiply(
    Field_uint<UIntType, MOD>* dest, const Field_uint<UIntType, MOD>* src1,
    const Field_uint<UIntType, MOD>* src2, int n) {
  if (n > 0) {
    math::BulkOps<Field_uint<UIntType, MOD>>::mul(dest, src1, src2,
                                                  static_cast<unsigned int>(n));
  }
}

//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::multiply(
    Field_uint<UIntType, MOD>* dest, const Field_uint<UIntType, MOD>* src1,
    const Field_uint<UIntType, MOD>& src2, int n) {
  if (n > 0) {
    math::BulkOps<Field_uint<UIntType, MOD>>::mulScalar(
        dest, src1, src2, static_cast<unsigned int>(n));
  }
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::multiply(
    Field_uint<UIntType, MOD>* dest, const Field_uint<UIntType, MOD>* src1,
    int n) {
  if (n > 0) {
    math::BulkOps<Field_uint<UIntType, MOD>>::mulInPlace(
        dest, src1, static_cast<unsigned int>(n));
  }
}

//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::add(
    Field_uint<UIntType, MOD>* dest, const Field_uint<UIntType, MOD>& src1,
    const Field_uint<UIntType, MOD>& src2) {
  dest->val_ = math::addNorm(src1.val_, src2.val_, MOD);
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::add(
    Field_uint<UIntType, MOD>* dest, const Field_uint<UIntType, MOD>* src1,
    const Field_uint<UIntType, MOD>* src2, int n) {
  if (n > 0) {
    math::BulkOps<Field_uint<UIntType, MOD>>::add(dest, src1, src2,
                                                  static_cast<unsigned int>(n));
  }
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::add(
    Field_uint<UIntType, MOD>* dest, const Field_uint<UIntType, MOD>* src1,
    const Field_uint<UIntType, MOD>& src2, int n) {
  if (n > 0) {
    math::BulkOps<Field_uint<UIntType, MOD>>::addScalar(
        dest, src1, src2, static_cast<unsigned int>(n));
  }
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::add(
    Field_uint<UIntType, MOD>* dest, const Field_uint<UIntType, MOD>* src1,
    int n) {
  if (n > 0) {
    math::BulkOps<Field_uint<UIntType, MOD>>::addInPlace(
        dest, src1, static_cast<unsigned int>(n));
  }
}

//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::subtract(Field_uint* dest,
                                                       const Field_uint& src1,
                                                       const Field_uint& src2) {
  dest->val_ = math::subNorm(src1.val_, src2.val_, MOD);
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::subtract(
    Field_uint* dest, const Field_uint* src1, const Field_uint* src2, int n) {
  if (n > 0) {
    math::BulkOps<Field_uint<UIntType, MOD>>::sub(dest, src1, src2,
                                                  static_cast<unsigned int>(n));
  }
}
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::subtract(
    Field_uint* dest, const Field_uint* src1, const Field_uint& src2, int n) {
  if (n > 0) {
    math::BulkOps<Field_uint<UIntType, MOD>>::subScalar(
        dest, src1, src2, static_cast<unsigned int>(n));
  }
}
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::subtract(
    Field_uint* dest, const Field_uint* src1, int n) {
  if (n > 0) {
    math::BulkOps<Field_uint<UIntType, MOD>>::subInPlace(
        dest, src1, static_cast<unsigned int>(n));
  }
}

//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::neg(
    Field_uint<UIntType, MOD>* dest, const Field_uint<UIntType, MOD>& src) {
  if (src.val_) {
    dest->val_ = MOD - src.val_;
  } else {
    dest->val_ = 0;
  }
}

//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::pow(
    Field_uint<UIntType, MOD>* dest, const Field_uint<UIntType, MOD>& src,
    unsigned int p) {
  if (p == 1) {
    dest->val_ = src.val_;
    return;
  }
  if (p == 0) {
    dest->val_ = 1;
    return;
  }
  Field_uint<UIntType, MOD> r;
  r.val_ = src.val_;
  dest->val_ = 1;
  unsigned int pw = p;
  for (;;) {
    if (pw & 1) *dest *= r;
    pw >>= 1;
    if (!pw) break;
    r.sqr();
  };
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>* Field_uint<UIntType, MOD>::alloc(
    unsigned int size) {
  return new Field_uint[size];
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline void Field_uint<UIntType, MOD>::dealloc(Field_uint* p) {
  delete[] p;
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>* Field_uint<UIntType, MOD>::allocSq(
    unsigned int size) {
  return new Field_uint[size * size];
}
//*****************************************************************************
template <typename UIntType, UIntType MOD>
__forceinline Field_uint<UIntType, MOD>* Field_uint<UIntType, MOD>::allocSq2p(
    unsigned int size) {
  const unsigned int szLog = math::intlog(size);
  return new Field_uint[static_cast<unsigned int>(1) << (szLog << 1)];
}
//*****************************************************************************

// template <typename UIntType, UIntType MOD>
// typename Field_uint<UIntType,MOD>::ubase_type
// Field_uint<UIntType,MOD>::modulus = MOD;

template <typename UIntType, UIntType MOD>
Field_uint<UIntType, MOD> Field_uint<UIntType, MOD>::primRoots[
    sizeof(Field_uint<UIntType, MOD>::sbase_type) * 8];

template <typename UIntType, UIntType MOD>
Field_uint<UIntType, MOD> Field_uint<UIntType, MOD>::primRootInvs[
    sizeof(Field_uint<UIntType, MOD>::sbase_type) * 8];

template <typename UIntType, UIntType MOD>
typename Field_uint<UIntType, MOD>::ubase_type
    Field_uint<UIntType, MOD>::primRootsMont[
        sizeof(Field_uint<UIntType, MOD>::sbase_type) * 8];

template <typename UIntType, UIntType MOD>
typename Field_uint<UIntType, MOD>::ubase_type
    Field_uint<UIntType, MOD>::primRootInvsMont[
        sizeof(Field_uint<UIntType, MOD>::sbase_type) * 8];

template <typename UIntType, UIntType MOD>
std::once_flag Field_uint<UIntType, MOD>::initOnce;

template <typename UIntType, UIntType MOD>
bool Field_uint<UIntType, MOD>::init() {
  std::call_once(initOnce, []() {
    constexpr unsigned int kMaxOrder =
        sizeof(Field_uint<UIntType, MOD>::sbase_type) * 8;
    const unsigned int order = computePrimitiveRoots<Field_uint<UIntType, MOD> >(
        Field_uint<UIntType, MOD>(-1), primRoots, primRootInvs, kMaxOrder);
    // Pre-scale primitive roots and their inverses by R mod MOD once so FFT
    // butterflies can multiply standard residues via 6-instruction montMul.
    constexpr auto mont = math::MontMod<ubase_type>::fromModulus(MOD);
    if constexpr (mont.isValid()) {
      for (unsigned int i = 0; i < order; ++i) {
        primRootsMont[i] = mont.toMont(primRoots[i].rawVal());
        primRootInvsMont[i] = mont.toMont(primRootInvs[i].rawVal());
      }
    }
  });
  return true;
}

template <typename UIntType, UIntType MOD>
bool Field_uint<UIntType, MOD>::initialized = Field_uint<UIntType, MOD>::init();

template <typename UIntType, UIntType MOD>
void Field_uint<UIntType, MOD>::toString(char* buffer) const {
#ifdef __LP64__
  const char* formatStr = "%lld";
#else
  const char* formatStr = "%ld";
#endif

#ifdef _MSC_VER
  sprintf_s
#else
  snprintf
#endif
      (buffer, getMaxStringRepLength(), formatStr,
       (val_ <= POS) ? static_cast<long>(val_)
                     : -static_cast<long>(MOD - val_));
}

}  // namespace math::field
