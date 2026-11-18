load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "algorithm",
    srcs = [
        "algorithm.cpp",
    ],
    hdrs = [
        "algorithm.h",
        "algorithm-impl.h",
    ],
    visibility = [
        "//math/vandermonde:__pkg__",
    ],
    deps = [
        "//math:base",
        "//util:log",
        "//util:smart_assert",
        "@boost//:smart_ptr",
    ],
)
