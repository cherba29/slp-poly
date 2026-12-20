#ifndef NTRP_MATH_FIELD_FIELD_TRAITS_H
#define NTRP_MATH_FIELD_FIELD_TRAITS_H

/**
 * @file FieldTraits.h
 * @brief C++17 compile-time field contract traits and static_assert helpers.
 *
 * Enforces the finite-field interface expected by Vandermonde solvers,
 * bytecode evaluators, polynomial containers, and the sparse interpolator so
 * invalid template arguments fail immediately with a clear diagnostic rather
 * than deep template instantiation backtraces.
 */

#include <ostream>
#include <random>
#include <type_traits>
#include <utility>

namespace math::field {

namespace detail {

template <typename F, typename = void>
struct has_base_types : std::false_type {};

template <typename F>
struct has_base_types<
    F, std::void_t<typename F::ubase_type, typename F::sbase_type> >
    : std::bool_constant<std::is_integral_v<typename F::ubase_type> &&
                         std::is_integral_v<typename F::sbase_type> > {};

template <typename F, typename = void>
struct has_identity_ops : std::false_type {};

template <typename F>
struct has_identity_ops<
    F, std::void_t<decltype(std::declval<F&>().template setTo<0>()),
                   decltype(std::declval<F&>().template setTo<1>()),
                   decltype(static_cast<bool>(
                       std::declval<const F&>().template is<0>()))> >
    : std::true_type {};

template <typename F, typename = void>
struct has_arithmetic_ops : std::false_type {};

template <typename F>
struct has_arithmetic_ops<
    F, std::void_t<
           decltype(std::declval<const F&>() + std::declval<const F&>()),
           decltype(std::declval<const F&>() - std::declval<const F&>()),
           decltype(std::declval<const F&>() * std::declval<const F&>()),
           decltype(std::declval<const F&>() / std::declval<const F&>()),
           decltype(-std::declval<const F&>()),
           decltype(std::declval<F&>() += std::declval<const F&>()),
           decltype(std::declval<F&>() -= std::declval<const F&>()),
           decltype(std::declval<F&>() *= std::declval<const F&>()),
           decltype(std::declval<F&>() /= std::declval<const F&>()),
           decltype(static_cast<bool>(std::declval<const F&>() ==
                                      std::declval<const F&>())),
           decltype(static_cast<bool>(std::declval<const F&>() !=
                                      std::declval<const F&>())),
           decltype(std::declval<std::ostream&>() << std::declval<const F&>())> >
    : std::true_type {};

template <typename F, typename = void>
struct has_inverse_ops : std::false_type {};

template <typename F>
struct has_inverse_ops<
    F, std::void_t<
           decltype(static_cast<bool>(std::declval<const F&>().hasInverse())),
           decltype(std::declval<const F&>().getInverse())> >
    : std::true_type {};

template <typename F, typename = void>
struct has_static_eval_ops : std::false_type {};

template <typename F>
struct has_static_eval_ops<
    F, std::void_t<
           decltype(F::add(std::declval<F*>(), std::declval<const F&>(),
                           std::declval<const F&>())),
           decltype(F::subtract(std::declval<F*>(), std::declval<const F&>(),
                                std::declval<const F&>())),
           decltype(F::multiply(std::declval<F*>(), std::declval<const F&>(),
                                std::declval<const F&>())),
           decltype(F::divide(std::declval<F*>(), std::declval<const F&>(),
                              std::declval<const F&>())),
           decltype(F::neg(std::declval<F*>(), std::declval<const F&>())),
           decltype(F::pow(std::declval<F*>(), std::declval<const F&>(), 2u)),
           decltype(std::declval<F&>().swap(std::declval<F&>())),
           decltype(std::declval<F&>().negate())> > : std::true_type {};

template <typename F, typename = void>
struct has_fft_roots : std::false_type {};

template <typename F>
struct has_fft_roots<
    F, std::void_t<decltype(static_cast<const F*>(F::getPrimRoots())),
                   decltype(static_cast<const F*>(F::getPrimRootInvs()))> >
    : std::true_type {};

template <typename F, typename = void>
struct has_interpolator_ops : std::false_type {};

template <typename F>
struct has_interpolator_ops<
    F, std::void_t<decltype(static_cast<long double>(F::getSize())),
                   decltype(std::declval<F&>().setTo(1)),
                   decltype(std::declval<const F&>().getPow(2u)),
                   decltype(std::declval<F&>().invertableRandom(
                       std::declval<std::mt19937_64&>()))> >
    : std::true_type {};

}  // namespace detail

template <typename F>
inline constexpr bool has_base_types_v = detail::has_base_types<F>::value;

template <typename F>
inline constexpr bool has_identity_ops_v = detail::has_identity_ops<F>::value;

template <typename F>
inline constexpr bool has_arithmetic_ops_v =
    detail::has_arithmetic_ops<F>::value;

template <typename F>
inline constexpr bool has_inverse_ops_v = detail::has_inverse_ops<F>::value;

template <typename F>
inline constexpr bool has_static_eval_ops_v =
    detail::has_static_eval_ops<F>::value;

template <typename F>
inline constexpr bool has_fft_roots_v = detail::has_fft_roots<F>::value;

template <typename F>
inline constexpr bool has_interpolator_ops_v =
    detail::has_interpolator_ops<F>::value;

template <typename F>
inline constexpr bool is_field_v =
    std::is_default_constructible_v<F> && std::is_copy_constructible_v<F> &&
    std::is_copy_assignable_v<F> && has_base_types_v<F> &&
    has_identity_ops_v<F> && has_arithmetic_ops_v<F> && has_inverse_ops_v<F>;

template <typename F>
inline constexpr bool is_evaluator_field_v =
    is_field_v<F> && has_static_eval_ops_v<F>;

template <typename F>
inline constexpr bool is_fft_field_v = is_field_v<F> && has_fft_roots_v<F>;

template <typename F>
inline constexpr bool is_interpolator_field_v =
    is_evaluator_field_v<F> && is_fft_field_v<F> && has_interpolator_ops_v<F>;

}  // namespace math::field

#define NTRP_ASSERT_FIELD_CONTRACT(F)                                         \
  static_assert(std::is_default_constructible_v<F> &&                         \
                    std::is_copy_constructible_v<F> &&                        \
                    std::is_copy_assignable_v<F>,                             \
                "Field type F must be default-constructible and copyable");   \
  static_assert(::math::field::has_base_types_v<F>,                           \
                "Field type F must define integral ubase_type and sbase_type"); \
  static_assert(::math::field::has_identity_ops_v<F>,                         \
                "Field type F must provide setTo<0>(), setTo<1>(), and is<0>()"); \
  static_assert(                                                              \
      ::math::field::has_arithmetic_ops_v<F>,                                 \
      "Field type F must provide +, -, *, /, unary -, +=, -=, *=, /=, ==, !=, <<"); \
  static_assert(::math::field::has_inverse_ops_v<F>,                          \
                "Field type F must provide hasInverse() and getInverse()")

#define NTRP_ASSERT_FFT_FIELD_CONTRACT(F)                           \
  NTRP_ASSERT_FIELD_CONTRACT(F);                                    \
  static_assert(::math::field::has_fft_roots_v<F>,                  \
                "FFT field type F must provide static getPrimRoots() and " \
                "getPrimRootInvs()")

#define NTRP_ASSERT_EVALUATOR_FIELD_CONTRACT(F)                               \
  NTRP_ASSERT_FIELD_CONTRACT(F);                                              \
  static_assert(::math::field::has_static_eval_ops_v<F>,                      \
                "Evaluator field type F must provide static add/subtract/"    \
                "multiply/divide/neg/pow plus swap() and negate()")

#define NTRP_ASSERT_INTERPOLATOR_FIELD_CONTRACT(F)                            \
  NTRP_ASSERT_EVALUATOR_FIELD_CONTRACT(F);                                    \
  static_assert(::math::field::has_fft_roots_v<F>,                            \
                "Interpolator field type F must provide static getPrimRoots() " \
                "and getPrimRootInvs()");                                     \
  static_assert(::math::field::has_interpolator_ops_v<F>,                     \
                "Interpolator field type F must provide static getSize(), "   \
                "setTo(int), getPow(unsigned int), and invertableRandom(Rng&)")

#endif  // NTRP_MATH_FIELD_FIELD_TRAITS_H
