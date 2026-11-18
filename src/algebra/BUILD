load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("@rules_cc//cc:cc_test.bzl", "cc_test")

cc_library(
    name = "polynomial",
    srcs = [
        "Polynomial.cpp",
    ],
    hdrs = [
        "Polynomial.h",
        "Polynomial-impl.h",
    ],
    visibility = ["//interp:__pkg__"],
    deps = [
    ],
)

cc_library(
    name = "partial_polynomial",
    srcs = [
        "PartialPolynomial.cpp",
    ],
    hdrs = [
        "PartialPolynomial.h",
    ],
    visibility = [
        "//interp:__pkg__",
    ],
    deps = [
        ":polynomial",
        "//util:smart_assert",
        "@boost//:function",
        "@boost//:smart_ptr",
    ],
)

cc_test(
    name = "partial_polynomial_test",
    srcs = ["PartialPolynomial.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":partial_polynomial",
        "//operation/field:setup",
        "@boost//:test.so",
    ],
)
