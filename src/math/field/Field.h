#ifndef INTERP_MATH_FIELD_H
#define INTERP_MATH_FIELD_H

#include "math/Base.h"
#include "math/util/modular-x86.h"

#include <boost/scoped_array.hpp>

/**
 * @file: Field.h interface for the Field<Uint> class.
 */

namespace math::field {

namespace detail {

/**
 * @brief Cache-line-aligned read-only modulus parameters for Field<T>.
 *
 * Grouping modulus, pos, Barrett/Möller-Granlund constants, and Montgomery
 * constants into a single alignas(64) struct keeps all parameters in one L1
 * cache line (avoiding split loads and false sharing) and lets bulk/FFT/solver
 * kernels copy them into local registers to avoid strict-aliasing reloads.
 */
template <typename U>
struct FieldModParams;

template <>
struct alignas(64) FieldModParams<uint32_t> {
  uint32_t modulus = 0;    // Active prime modulus p
  uint32_t pos = 0;        // floor(p / 2); values <= pos are treated as positive
  uint64_t fastMu = 0;     // 64-bit Barrett reciprocal floor((2^64 - 1) / p)
  uint32_t montInv = 0;    // +p^{-1} mod 2^32 for Montgomery REDC
  uint32_t montR2 = 0;     // 2^64 mod p for toMont()
  uint32_t montOne = 0;    // 2^32 mod p (Montgomery representation of 1)
  uint32_t montValid = 0;  // 1 if p is odd >= 3 (Montgomery-capable), else 0

  // Clears all parameters when Field<uint32_t>::reset() is called.
  void reset() { *this = FieldModParams(); }

  // Precomputes all Barrett and Montgomery constants once for prime mod.
  void setPrime(uint32_t mod) {
    modulus = mod;
    pos = mod >> 1;
    const auto fm = math::FastMod<uint32_t>::fromModulus(mod);
    fastMu = fm.mu;
    const auto mm = math::MontMod<uint32_t>::fromModulus(mod);
    montInv = mm.m_inv;
    montR2 = mm.r2;
    montOne = mm.one;
    montValid = mm.isValid() ? 1u : 0u;
  }

  // Reconstructs a value-type FastMod<uint32_t> so callers hoist it in registers.
  __forceinline math::FastMod<uint32_t> fastMod() const {
    return math::FastMod<uint32_t>(modulus, fastMu);
  }

  // Reconstructs a value-type MontMod<uint32_t> (m == 0 if montValid == 0).
  __forceinline math::MontMod<uint32_t> montMod() const {
    return math::MontMod<uint32_t>(montValid ? modulus : 0u, montInv, montR2,
                                   montOne);
  }
};

#ifdef __LP64__
template <>
struct alignas(64) FieldModParams<uint64_t> {
  uint64_t modulus = 0;    // Active prime modulus p
  uint64_t pos = 0;        // floor(p / 2); values <= pos are treated as positive
  uint64_t fastD = 0;      // Normalized modulus d = p << clz(p) for M-G Barrett
  uint64_t fastV = 0;      // Reciprocal floor((2^128 - 1) / d) - 2^64
  uint64_t montInv = 0;    // +p^{-1} mod 2^64 for Montgomery REDC
  uint64_t montR2 = 0;     // 2^128 mod p for toMont()
  uint64_t montOne = 0;    // 2^64 mod p (Montgomery representation of 1)
  uint32_t fastShift = 0;  // Leading zero count clz(p) in [0, 62]
  uint32_t montValid = 0;  // 1 if p is odd >= 3 (Montgomery-capable), else 0

  // Clears all parameters when Field<uint64_t>::reset() is called.
  void reset() { *this = FieldModParams(); }

  // Precomputes all Möller-Granlund Barrett and Montgomery constants once.
  void setPrime(uint64_t mod) {
    modulus = mod;
    pos = mod >> 1;
    const auto fm = math::FastMod<uint64_t>::fromModulus(mod);
    fastD = fm.d;
    fastV = fm.v;
    fastShift = fm.shift;
    const auto mm = math::MontMod<uint64_t>::fromModulus(mod);
    montInv = mm.m_inv;
    montR2 = mm.r2;
    montOne = mm.one;
    montValid = mm.isValid() ? 1u : 0u;
  }

  // Reconstructs a value-type FastMod<uint64_t> for register hoisting.
  __forceinline math::FastMod<uint64_t> fastMod() const {
    return math::FastMod<uint64_t>(fastD, fastV, fastShift);
  }

  // Reconstructs a value-type MontMod<uint64_t> (m == 0 if montValid == 0).
  __forceinline math::MontMod<uint64_t> montMod() const {
    return math::MontMod<uint64_t>(montValid ? modulus : 0u, montInv, montR2,
                                   montOne);
  }
};
static_assert(sizeof(FieldModParams<uint64_t>) == 64,
              "FieldModParams<uint64_t> must fit in a single 64-byte cache line");
#endif  // __LP64__
static_assert(sizeof(FieldModParams<uint32_t>) == 64,
              "FieldModParams<uint32_t> must fit in a single 64-byte cache line");

}  // namespace detail

template <typename T>
class Field;

template <typename IntType>
Field<IntType> operator+(const Field<IntType>& left,
                         const Field<IntType>& right);

template <typename IntType>
Field<IntType> operator-(const Field<IntType>& left,
                         const Field<IntType>& right);

template <typename IntType>
Field<IntType> operator*(const Field<IntType>& left,
                         const Field<IntType>& right);

template <typename IntType>
Field<IntType> operator/(const Field<IntType>& left,
                         const Field<IntType>& right);

template <typename IntType>
bool operator==(const Field<IntType>& left,
                const Field<IntType>& right);

template <typename IntType>
bool operator!=(const Field<IntType>& left,
                const Field<IntType>& right);

template <typename T>
class Field {
 public:
  typedef typename TypeInfo<T>::signed_type sbase_type;
  typedef typename TypeInfo<T>::unsigned_type ubase_type;
  // Opts Field<T> into hoisted BulkOps / Montgomery FFT & Vandermonde kernels.
  static constexpr bool kHasMontKernel = true;

  Field() = default;  // Do not set to 0
  // Field(base_type v);
  explicit Field(sbase_type v);
  // Field(unsigned int v);

  // Direct access to the normalized residue val_ in [0, modulus) for kernels.
  __forceinline ubase_type rawVal() const { return val_; }
  __forceinline void setRawVal(ubase_type v) { val_ = v; }

  template <sbase_type VAL>
  void setTo() {
    const ubase_type m = params_.modulus;
    if (VAL < 0) {
      if (static_cast<T>(-VAL) < m)
        val_ = m + VAL;
      else
        val_ = m - (VAL + m);
    } else {
      if (static_cast<T>(VAL) < m)
        val_ = VAL;
      else
        val_ = VAL - m;
    }
  }

  void setTo(sbase_type v);
  Field& random();
  Field& invertableRandom();

  template <typename Rng>
  Field& random(Rng& rng) {
    val_ = static_cast<ubase_type>(rng()) % params_.modulus;
    return *this;
  }

  template <typename Rng>
  Field& invertableRandom(Rng& rng) {
    do {
      random(rng);
    } while (!hasInverse());
    return *this;
  }

  template <sbase_type VAL>
  [[nodiscard]] bool is() const {
    const ubase_type m = params_.modulus;
    return (VAL >= 0) ? (val_ == VAL % m) : (val_ == (m - ((-VAL) % m)));
  }
  bool is(sbase_type val) const;
  bool isPositive() const { return val_ <= params_.pos; }
  bool isNegative() const { return val_ > params_.pos; }
  bool hasInverse() const;

  Field& negate() {
    if (val_) val_ = params_.modulus - val_;
    return *this;
  }
  Field& swap(Field& v) {
    ubase_type tmp = val_;
    val_ = v.val_;
    v.val_ = tmp;
    return *this;
  }
  Field& invert();
  Field& sqr();
  Field& powerBy(unsigned int p);

  Field getSqrt() const;
  Field getInverse() const {
    Field A(*this);
    A.invert();
    return A;
  }
  Field getPow(unsigned int p) const;

  int toString(char* buffer) const;
  int toDebugString(char* buffer) const;

  Field operator-() const;

  Field& operator+=(const Field& right);
  Field& operator-=(const Field& right);
  Field& operator*=(const Field& right);
  Field& operator/=(const Field& right) {
    return operator*=(right.getInverse());
  }

  template <typename IntType>
  friend Field<IntType> operator+(const Field<IntType>& left,
                                  const Field<IntType>& right);

  template <typename IntType>
  friend Field<IntType> operator-(const Field<IntType>& left,
                                  const Field<IntType>& right);

  template <typename IntType>
  friend Field<IntType> operator*(const Field<IntType>& left,
                                  const Field<IntType>& right);

  template <typename IntType>
  friend Field<IntType> operator/(const Field<IntType>& left,
                                  const Field<IntType>& right);

  template <typename IntType>
  friend bool operator==(const Field<IntType>& left,
                         const Field<IntType>& right);

  template <typename IntType>
  friend bool operator!=(const Field<IntType>& left,
                         const Field<IntType>& right);

  static int getMaxStringRepLength() { return sizeof(ubase_type) * 5; };
  static T getSize() { return params_.modulus; };

  static void neg(Field* dest, const Field& src);
  static void add(Field* dest, const Field& src1, const Field& src2);
  // Bulk array kernels (hoisted modulus parameters, __restrict__ when disjoint)
  static void add(Field* dest, const Field* src1, const Field* src2,
                  unsigned int n);
  static void add(Field* dest, const Field* src1, const Field& src2,
                  unsigned int n);
  static void add(Field* dest, const Field* src1, unsigned int n);
  static void subtract(Field* dest, const Field& src1, const Field& src2);
  static void subtract(Field* dest, const Field* src1, const Field* src2,
                       unsigned int n);
  static void subtract(Field* dest, const Field* src1, const Field& src2,
                       unsigned int n);
  static void subtract(Field* dest, const Field* src1, unsigned int n);
  static void multiply(Field* dest, const Field& src1, const Field& src2);
  static void multiply(Field* dest, const Field* src1, const Field* src2,
                       unsigned int n);
  static void multiply(Field* dest, const Field* src1, const Field& src2,
                       unsigned int n);
  static void multiply(Field* dest, const Field* src1, unsigned int n);
  static void multiply(Field* dest, const Field& scalar, unsigned int n);
  static void divide(Field* dest, const Field& src1, const Field& src2);
  static void pow(Field* dest, const Field& src, unsigned int p);

  static Field* alloc(unsigned int size) { return new Field[size]; }
  static void dealloc(Field* buff) { delete[] buff; }
  static Field* allocSq(unsigned int size);
  static Field* allocSq2p(unsigned int size);

  static const Field* getPrimRoots() { return primRoots.get(); }
  static const Field* getPrimRootInvs() { return primRootInvs.get(); }
  // Precomputed primitive roots and inverses in Montgomery form (root * R mod p)
  // used directly by math::fft::detail::butterfliesMont.
  static const ubase_type* getPrimRootsMont() { return primRootsMont.get(); }
  static const ubase_type* getPrimRootInvsMont() {
    return primRootInvsMont.get();
  }

  __forceinline static const char* getName() {
    static const char* name = computeName();
    return name;
  }

  __forceinline static const char* getId() {
    static const char* name = getName();  // todo: will change to computeId
    return name;
  }

  static void setPrime(ubase_type mod);
  static __forceinline ubase_type getModulus() { return params_.modulus; }
  // Accessors returning local copies of reduction contexts for loop hoisting.
  static __forceinline math::FastMod<ubase_type> getFastMod() {
    return params_.fastMod();
  }
  static __forceinline math::MontMod<ubase_type> getMontMod() {
    return params_.montMod();
  }
  static const detail::FieldModParams<ubase_type>& getModParams() {
    return params_;
  }
  static void reset();

 private:
  static detail::FieldModParams<ubase_type> params_;  // 64B-aligned params
  static boost::scoped_array<Field> primRoots;
  static boost::scoped_array<Field> primRootInvs;
  static boost::scoped_array<ubase_type> primRootsMont;
  static boost::scoped_array<ubase_type> primRootInvsMont;
  ubase_type val_;

  static const char* computeName() {
    const int BUF_SIZE = 80;
    static char buff[BUF_SIZE] = "FieldXX_";
    buff[5] = '0' + ((sizeof(ubase_type) * 8) / 10) % 10;
    buff[6] = '0' + (sizeof(ubase_type) * 8) % 10;
    ubase_type num = params_.modulus;
    int i = BUF_SIZE - 2;  // place it at the end
    while (num > 0) {
      buff[i--] = '0' + (num % 10);
      num /= 10;
    }
    int j;  // move over
    for (j = 8, i++; i < BUF_SIZE - 1; ++i, ++j) {
      buff[j] = buff[i];
    }
    buff[j] = '\0';
    return buff;
  }
};
}  // namespace math::field

#include "math/field/Field-Impl.h"

#endif /* INTERP_MATH_FIELD_H */
