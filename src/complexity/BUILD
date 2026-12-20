load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("@rules_cc//cc:cc_test.bzl", "cc_test")
load("//third_party:cppenum.bzl", "gen_cppenum")

gen_cppenum(
    enum_file = "AlgEnum.yaml",
    visibility = [
        "//src/interp:__pkg__",
        "//src/run:__pkg__",
    ],
)

cc_library(
    name = "equation",
    strip_include_prefix = "/src",
    srcs = [
        "Equation.cpp",
    ],
    hdrs = [
        "Equation.h",
    ],
    visibility = [
        "//src/operation/eval:__pkg__",
        "//src/operation/field:__pkg__",
        "//src/operation/vandermonde:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/util:log",
    ],
)

cc_library(
    name = "estimator",
    strip_include_prefix = "/src",
    srcs = [
        "Estimator.cpp",
    ],
    hdrs = [
        "Estimator.h",
    ],
    visibility = [
        "//src/run:__pkg__",
    ],
    deps = [
        ":tracker",
        "//src/math:base",
        "//src/math/numeric:svd",
        "//src/util:log",
        "@boost//:function",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "perf_registry",
    strip_include_prefix = "/src",
    srcs = [
        "PerfRegistry.cpp",
    ],
    hdrs = [
        "PerfRegistry.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        ":estimator",
        ":tracker",
        "//src/util:log",
        "@boost//:function",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "perf",
    strip_include_prefix = "/src",
    srcs = [
        "Perf.cpp",
    ],
    hdrs = [
        "Perf.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        ":perf_registry",
        ":tracker",
        "//src/util:log",
    ],
)

cc_test(
    name = "perf_test",
    size = "small",
    srcs = [
        "Perf.t.cpp",
    ],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":perf",
        "//src/complexity:AlgEnum",
        "@boost//:test.so",
    ],
)

cc_library(
    name = "perf_alg",
    strip_include_prefix = "/src",
    srcs = [
    ],
    hdrs = [
        "PerfAlg.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
    ],
    deps = [
        ":perf_registry",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "tracker",
    strip_include_prefix = "/src",
    srcs = [
        "Tracker.cpp",
    ],
    hdrs = [
        "Tracker.h",
    ],
    visibility = [
        "//src/operation/eval:__pkg__",
        "//src/operation/field:__pkg__",
        "//src/operation/vandermonde:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        ":equation",
        "//src/math/numeric:svd",
        "//src/util:log",
        "@boost//:smart_ptr",
    ],
)
