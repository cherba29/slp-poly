load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "benchmark",
    hdrs = [
        "benchmark.h",
    ],
    visibility = [
        "//run:__pkg__",
    ],
    deps = [
        "//complexity:equation",
        "//complexity:tracker",
        "//math:base",
        "//math/vandermonde:fft_solver",
        "//math/vandermonde:quad_solver",
        "@boost//:smart_ptr",
        "@boost//:timer",
    ],
)
