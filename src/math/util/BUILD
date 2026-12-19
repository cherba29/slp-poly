load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "prime",
    strip_include_prefix = "/src",
    srcs = [
        "prime.cpp",
    ],
    hdrs = [
        "prime.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
        "//src/math:__pkg__",
        "//src/math/field:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        ":modular-x86",
        ":random",
        "//src/math:base",
        "@boost//:config",
    ],
)

cc_library(
    name = "random",
    strip_include_prefix = "/src",
    hdrs = [
        "random.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
        "//src/math/field:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        "@boost//:random",
    ],
)

cc_library(
    name = "modular-x86",
    strip_include_prefix = "/src",
    hdrs = [
        "avx2-mod32.h",
        "modular-x86.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
        "//src/math:__pkg__",
        "//src/math/fft:__pkg__",
        "//src/math/field:__pkg__",
        "//src/math/vandermonde:__pkg__",
    ],
    deps = [
        "//src/math:base",
        "//src/util:smart_assert",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "static",
    strip_include_prefix = "/src",
    hdrs = [
        "static.h",
    ],
    visibility = [
        "//src/math/field:__pkg__",
    ],
    deps = [
        "@boost//:static_assert",
    ],
)
