load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "algorithm",
    strip_include_prefix = "/src",
    srcs = [
        "algorithm.cpp",
    ],
    hdrs = [
        "algorithm.h",
        "algorithm-impl.h",
    ],
    visibility = [
        "//src/math/vandermonde:__pkg__",
    ],
    deps = [
        "//src/math:base",
        "//src/math/util:modular-x86",
        "//src/util:log",
        "//src/util:smart_assert",
        "//src/util:thread_pool",
        "@boost//:smart_ptr",
    ],
)
