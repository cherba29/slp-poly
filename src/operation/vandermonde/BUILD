load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "benchmark",
    strip_include_prefix = "/src",
    hdrs = [
        "benchmark.h",
    ],
    visibility = [
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/complexity:equation",
        "//src/complexity:tracker",
        "//src/math:base",
        "//src/math/vandermonde:fft_solver",
        "//src/math/vandermonde:quad_solver",
        "@boost//:smart_ptr",
    ],
)
