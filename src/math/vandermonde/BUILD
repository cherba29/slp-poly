load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "solver",
    strip_include_prefix = "/src",
    hdrs = [
        "Solver.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
    ],
)

cc_library(
    name = "fft_solver",
    strip_include_prefix = "/src",
    hdrs = [
        "FFTSolver.h",
        "FFTSolver-Impl.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
        "//src/math:__pkg__",
        "//src/operation/vandermonde:__pkg__",
    ],
    deps = [
        ":solver",
        "//src/math/fft:algorithm",
        "//src/math/field:field_traits",
        "//src/math/util:modular-x86",
        "//src/util:thread_pool",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "quad_solver",
    strip_include_prefix = "/src",
    hdrs = [
        "QuadSolver.h",
        "QuadSolver-Impl.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
        "//src/math:__pkg__",
        "//src/operation/vandermonde:__pkg__",
    ],
    deps = [
        ":solver",
        "//src/math/fft:algorithm",
        "//src/math/field:field_traits",
        "//src/math/util:modular-x86",
        "//src/util:thread_pool",
        "@boost//:smart_ptr",
    ],
)
