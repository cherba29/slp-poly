load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "prime",
    srcs = [
        "prime.cpp",
    ],
    hdrs = [
        "prime.h",
    ],
    visibility = [
        "//interp:__pkg__",
        "//math:__pkg__",
        "//math/field:__pkg__",
        "//run:__pkg__",
    ],
    deps = [
        ":modular-x86",
        ":random",
        "//math:base",
        "@boost//:config",
    ],
)

cc_library(
    name = "random",
    hdrs = [
        "random.h",
    ],
    visibility = [
        "//math/field:__pkg__",
        "//run:__pkg__",
    ],
    deps = [
        "@boost//:random",
    ],
)

cc_library(
    name = "modular-x86",
    hdrs = [
        "modular-x86.h",
    ],
    visibility = [
        "//math:__pkg__",
        "//math/fft:__pkg__",
        "//math/field:__pkg__",
        "//math/vandermonde:__pkg__",
    ],
    deps = [
        "//math:base",
        "//util:smart_assert",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "static",
    hdrs = [
        "static.h",
    ],
    visibility = [
        "//math/field:__pkg__",
    ],
    deps = [
        "@boost//:static_assert",
    ],
)
