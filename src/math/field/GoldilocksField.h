#ifndef NTRP_MATH_FIELD_GOLDILOCKS_FIELD_H_
#define NTRP_MATH_FIELD_GOLDILOCKS_FIELD_H_

/**
 * @file GoldilocksField.h
 * @brief Specialized 64-bit finite field modulo the Goldilocks prime
 *        p = 2^64 - 2^32 + 1 = 0xFFFFFFFF00000001 (18446744069414584321).
 *
 * Key advantages over generic 64-bit prime fields:
 *  - Exact multiplication-free 128-bit reduction (2^64 == 2^32 - 1, 2^96 == -1
 *    mod p): each field multiply uses only 1 hardware 64x64->128 multiply
 *    instead of 3 multiplies in Montgomery REDC or Barrett reduction.
 *  - Standard [0, p) representation throughout FFT, Vandermonde, and bulk
 *    kernels with zero Montgomery domain conversion overhead.
 *  - Branchless, division-free addition-chain inversion (a^(p-2) mod p).
 *  - O(1) inverse of 2^k for inverse FFT scaling (Fourier order 32).
 */

#include "math/Base.h"
#include "math/util/modular-x86.h"
#include "math/util/random.h"
#include "math/util/static.h"

#include <mutex>

#ifdef __LP64__

namespace math::field {

class GoldilocksField {
 public:
  typedef int64_t sbase_type;
  typedef uint64_t ubase_type;

  // Prime parameters for p = 2^64 - 2^32 + 1.
  static constexpr uint64_t MOD = math::GoldilocksMod::P;
  static constexpr uint64_t EPSILON = math::GoldilocksMod::EPSILON;
  static constexpr uint64_t POS = math::GoldilocksMod::POS;

  // Opts GoldilocksField into dedicated 1-multiply Goldilocks kernels in
  // BulkOps, batchInvert, math::fft, and math::vandermonde::QuadSolver.
  static constexpr bool kIsGoldilocks = true;
  // Disable 3-multiply Montgomery REDC kernels since Goldilocks 1-multiply
  // reduction is strictly faster and keeps standard [0, P) form.
  static constexpr bool kHasMontKernel = false;

  // Direct access to the normalized residue val_ in [0, MOD) for fast kernels.
  __forceinline ubase_type rawVal() const { return val_; }
  __forceinline void setRawVal(ubase_type v) { val_ = v; }

  static constexpr ubase_type getModulus() { return MOD; }

  //### Initializers ###########################################################
  // Default constructor leaves val_ uninitialized (matching Field_uint).
  __forceinline GoldilocksField() = default;

  // Initializes element from a signed 64-bit integer modulo MOD.
  __forceinline explicit GoldilocksField(sbase_type v);

  // Sets element to a compile-time constant VAL mod MOD.
  template <sbase_type VAL>
  __forceinline void setTo() {
    val_ = math::mod<VAL, MOD>::VALUE;
  }

  // Sets element to a runtime signed integer v mod MOD.
  __forceinline void setTo(sbase_type v);

  // Sets element to a uniform random residue in [0, MOD).
  __forceinline GoldilocksField& random();

  // Sets element to a random non-zero (invertible) residue in [1, MOD).
  __forceinline GoldilocksField& invertableRandom();

  template <typename Rng>
  __forceinline GoldilocksField& random(Rng& rng) {
    const ubase_type r = static_cast<ubase_type>(rng());
    val_ = (r >= MOD) ? (r - MOD) : r;
    return *this;
  }

  template <typename Rng>
  __forceinline GoldilocksField& invertableRandom(Rng& rng) {
    do {
      random(rng);
    } while (val_ == 0);
    return *this;
  }

  //### Property checks ########################################################
  template <int VAL>
  __forceinline bool is() const {
    return val_ == math::mod<VAL, MOD>::VALUE;
  }

  __forceinline bool is(sbase_type val) const {
    if (val >= 0) {
      const ubase_type uv = static_cast<ubase_type>(val);
      return val_ == ((uv < MOD) ? uv : (uv % MOD));
    }
    const ubase_type neg =
        static_cast<ubase_type>(0) - static_cast<ubase_type>(val);
    const ubase_type rem = (neg < MOD) ? neg : (neg % MOD);
    return val_ == ((rem == 0) ? 0 : (MOD - rem));
  }

  __forceinline bool isPositive() const { return val_ <= POS; }
  __forceinline bool isNegative() const { return val_ > POS; }
  __forceinline bool hasInverse() const { return val_ != 0; }

  //### Modifiers ##############################################################
  __forceinline GoldilocksField& negate() {
    if (val_) val_ = MOD - val_;
    return *this;
  }

  __forceinline void swap(GoldilocksField& f) {
    const ubase_type tmp = val_;
    val_ = f.val_;
    f.val_ = tmp;
  }

  // Multiplicative inverse via unsigned Extended Euclidean GCD mod P.
  __forceinline GoldilocksField& invert();
  __forceinline GoldilocksField& sqr();
  __forceinline GoldilocksField& powerBy(unsigned int p);

  //### Calculators ############################################################
  __forceinline GoldilocksField getSqrt() const;

  __forceinline GoldilocksField getInverse() const {
    GoldilocksField a(*this);
    a.invert();
    return a;
  }

  __forceinline GoldilocksField getPow(ubase_type p) const;

  void toString(char* buffer) const;
  void toDebugString(char* buffer) const { toString(buffer); }

  //### Operators ##############################################################
  __forceinline GoldilocksField operator-() const;
  __forceinline GoldilocksField& operator+=(const GoldilocksField& right);
  __forceinline GoldilocksField& operator-=(const GoldilocksField& right);
  __forceinline GoldilocksField& operator*=(const GoldilocksField& right);
  __forceinline GoldilocksField& operator/=(const GoldilocksField& right) {
    return operator*=(right.getInverse());
  }

  __forceinline GoldilocksField operator+(const GoldilocksField& right) const;
  __forceinline GoldilocksField operator-(const GoldilocksField& right) const;
  __forceinline GoldilocksField operator*(const GoldilocksField& right) const;
  __forceinline GoldilocksField operator/(const GoldilocksField& right) const;

  __forceinline bool operator==(const GoldilocksField& right) const {
    return val_ == right.val_;
  }
  __forceinline bool operator!=(const GoldilocksField& right) const {
    return val_ != right.val_;
  }

  //### Static members #########################################################
  static int getMaxStringRepLength() { return sizeof(ubase_type) * 5; }
  static int getMaxDebugStringRepLength() { return sizeof(ubase_type) * 5; }
  static long double getSize() { return static_cast<long double>(MOD); }

  static __forceinline void add(GoldilocksField* dest,
                                const GoldilocksField& src1,
                                const GoldilocksField& src2);
  static __forceinline void add(GoldilocksField* dest,
                                const GoldilocksField* src1,
                                const GoldilocksField* src2, int n);
  static __forceinline void add(GoldilocksField* dest,
                                const GoldilocksField* src1,
                                const GoldilocksField& src2, int n);
  static __forceinline void add(GoldilocksField* dest,
                                const GoldilocksField* src1, int n);

  static __forceinline void subtract(GoldilocksField* dest,
                                     const GoldilocksField& src1,
                                     const GoldilocksField& src2);
  static __forceinline void subtract(GoldilocksField* dest,
                                     const GoldilocksField* src1,
                                     const GoldilocksField* src2, int n);
  static __forceinline void subtract(GoldilocksField* dest,
                                     const GoldilocksField* src1,
                                     const GoldilocksField& src2, int n);
  static __forceinline void subtract(GoldilocksField* dest,
                                     const GoldilocksField* src1, int n);

  static __forceinline void neg(GoldilocksField* dest,
                                const GoldilocksField& src);

  static __forceinline void multiply(GoldilocksField* dest,
                                     const GoldilocksField& src1,
                                     const GoldilocksField& src2);
  static __forceinline void multiply(GoldilocksField* dest,
                                     const GoldilocksField* src1,
                                     const GoldilocksField* src2, int n);
  static __forceinline void multiply(GoldilocksField* dest,
                                     const GoldilocksField* src1,
                                     const GoldilocksField& src2, int n);
  static __forceinline void multiply(GoldilocksField* dest,
                                     const GoldilocksField* src1, int n);

  static __forceinline void divide(GoldilocksField* dest,
                                   const GoldilocksField& src1,
                                   const GoldilocksField& src2);

  static __forceinline void pow(GoldilocksField* dest,
                                const GoldilocksField& src, unsigned int p);

  static __forceinline GoldilocksField* alloc(unsigned int size) {
    return new GoldilocksField[size];
  }
  static __forceinline void dealloc(GoldilocksField* p) { delete[] p; }
  static __forceinline GoldilocksField* allocSq(unsigned int size) {
    return new GoldilocksField[size * size];
  }
  static __forceinline GoldilocksField* allocSq2p(unsigned int size) {
    const unsigned int szLog = math::intlog(size);
    return new GoldilocksField[static_cast<unsigned int>(1) << (szLog << 1)];
  }

  // Precomputed 2^k-th primitive roots of unity (k = 0..31) and their inverses.
  static __forceinline const GoldilocksField* getPrimRoots() {
    init();
    return primRoots_;
  }
  static __forceinline const GoldilocksField* getPrimRootInvs() {
    init();
    return primRootInvs_;
  }

  static __forceinline const char* getName() {
    return "Goldilocks64_18446744069414584321";
  }
  static __forceinline const char* getId() { return getName(); }

 private:
  // Fourier order of Goldilocks prime is 32 (2^32 | P - 1).
  static constexpr unsigned int kMaxOrder = 64;
  static GoldilocksField primRoots_[kMaxOrder];
  static GoldilocksField primRootInvs_[kMaxOrder];
  inline static std::once_flag initOnce_;

  static bool init();

  ubase_type val_;  // Canonical residue in [0, MOD)
};

// Out-of-class inline definitions (GoldilocksField is now a complete type).
inline GoldilocksField GoldilocksField::primRoots_[GoldilocksField::kMaxOrder];
inline GoldilocksField
    GoldilocksField::primRootInvs_[GoldilocksField::kMaxOrder];

}  // namespace math::field

#include "math/field/GoldilocksField-Impl.h"

#endif  // __LP64__

#endif  // NTRP_MATH_FIELD_GOLDILOCKS_FIELD_H_
