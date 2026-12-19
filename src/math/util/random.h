#ifndef NTRP_MATH_RANDOM_H
#define NTRP_MATH_RANDOM_H

#include <boost/random.hpp>
#include <cstdint>
#include <mutex>

#ifdef max
#undef max
#endif

namespace math {

/**
 * @brief Derives a well-mixed 64-bit seed from (baseSeed, streamId) via the
 *        SplitMix64 finalizer so independent tasks/threads can construct their
 *        own lock-free std::mt19937_64 instances deterministically.
 */
inline uint64_t deriveSeed(uint64_t baseSeed, uint64_t streamId) {
  uint64_t z =
      baseSeed + UINT64_C(0x9e3779b97f4a7c15) * (streamId + UINT64_C(1));
  z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
  z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
  return z ^ (z >> 31);
}

template <typename UIntType>
class random {
  static std::mutex& getMutex() {
    static std::mutex mtx;
    return mtx;
  }

  static boost::mt19937& getRgen() {
    static boost::mt19937 rng;
    return rng;
  }

  static boost::variate_generator<boost::mt19937&,
                                  boost::uniform_int<UIntType> >&
  getGenerator() {
    // static typename boost::uniform_int<UIntType> distribution;
    static boost::variate_generator<boost::mt19937&,
                                    boost::uniform_int<UIntType> >
        // by default range is 0..9, set to maximum range
        gen(getRgen(), boost::uniform_int<UIntType>(
                           0, std::numeric_limits<UIntType>::max()));
    return gen;
  }

 public:
  static void setSeed(unsigned int seed) {
    std::lock_guard<std::mutex> lock(getMutex());
    getRgen().seed(static_cast<boost::uint32_t>(seed));
    // random<UIntType>::getGenerator().seed(seed);
  }

  static UIntType get() {
    std::lock_guard<std::mutex> lock(getMutex());
    return random<UIntType>::getGenerator()();
  }
  static UIntType get(UIntType minVal, UIntType maxVal) {
    std::lock_guard<std::mutex> lock(getMutex());
    // static boost::mt19937 rng;
    // typename boost::uniform_int<UIntType> distribution(minVal, maxVal);
    boost::variate_generator<boost::mt19937&, boost::uniform_int<UIntType> >
        gen(getRgen(), boost::uniform_int<UIntType>(minVal, maxVal));

    return gen();
  }
};
}  // namespace math

#endif  // NTRP_MATH_RANDOM_H
