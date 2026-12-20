load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("@rules_cc//cc:cc_test.bzl", "cc_test")

cc_library(
    name = "polynomial",
    strip_include_prefix = "/src",
    srcs = [
        "Polynomial.cpp",
    ],
    hdrs = [
        "Polynomial.h",
        "Polynomial-impl.h",
    ],
    visibility = ["//src/interp:__pkg__"],
    deps = [
        "//src/math/field:field_traits",
    ],
)

cc_library(
    name = "partial_polynomial",
    strip_include_prefix = "/src",
    srcs = [
        "PartialPolynomial.cpp",
    ],
    hdrs = [
        "PartialPolynomial.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
    ],
    deps = [
        ":polynomial",
        "//src/util:smart_assert",
        "@boost//:function",
        "@boost//:smart_ptr",
    ],
)

cc_test(
    name = "partial_polynomial_test",
    size = "small",
    srcs = ["PartialPolynomial.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":partial_polynomial",
        "//src/operation/field:setup",
        "@boost//:test.so",
    ],
)
