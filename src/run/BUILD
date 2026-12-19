load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "field_benchmarks",
    strip_include_prefix = "/src",
    srcs = [
        "FieldBenchmarks.cpp",
    ],
    hdrs = [
        "FieldBenchmarks.h",
    ],
    visibility = [
        "//:__pkg__",
    ],
    deps = [
        "//src/complexity:AlgEnum",
        "//src/complexity:equation",
        "//src/complexity:estimator",
        "//src/complexity:perf_registry",
        "//src/math:base",
        "//src/operation/field:benchmark",
        "//src/operation/vandermonde:benchmark",
        "//src/util:multi_index_map",
    ],
)

cc_library(
    name = "interpolation_def",
    strip_include_prefix = "/src",
    hdrs = [
        "Interpolation.h",
    ],
    deps = [
        "//src/complexity:AlgEnum",
        "//src/complexity:perf_registry",
        "//src/eval:code_generator",
        "//src/eval/util:instruction_counter",
        "//src/interp:VandSolveTypeEnum",
        "//src/interp:interpolator",
        "//src/math/util:prime",
        "//src/math/util:random",
        "//src/operation/eval:benchmark",
        "//src/operation/vandermonde:benchmark",
        "//src/runprofile:interp_profile",
        "//src/util:multi_index_map",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "interpolation",
    srcs = [
        "Interpolation.cpp",
    ],
    visibility = [
        "//:__pkg__",
    ],
    deps = [
        ":A32",
        ":A64",
        ":AB32",
        ":AB64",
        ":AC32",
        ":AC64",
        ":B32",
        ":B64",
        ":BC32",
        ":BC64",
        ":C32",
        ":C64",
        ":CRT32",
        ":CRT64",
        ":Dynamic32",
        ":Dynamic64",
        ":Goldilocks64",
        ":P30",
        ":P31",
        ":interpolation_def",
    ],
)

cc_library(
    name = "A32",
    srcs = ["A32.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "B32",
    srcs = ["B32.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "C32",
    srcs = ["C32.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "AB32",
    srcs = ["AB32.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint2x",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "AC32",
    srcs = ["AC32.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint2x",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "BC32",
    srcs = ["BC32.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint2x",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "CRT32",
    srcs = ["CRT32.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:crt",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "Dynamic32",
    srcs = ["Dynamic32.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "A64",
    srcs = ["A64.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "B64",
    srcs = ["B64.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "C64",
    srcs = ["C64.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "AB64",
    srcs = ["AB64.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint2x",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "AC64",
    srcs = ["AC64.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint2x",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "BC64",
    srcs = ["BC64.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint2x",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "CRT64",
    srcs = ["CRT64.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:crt",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "Dynamic64",
    srcs = ["Dynamic64.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "Goldilocks64",
    srcs = ["Goldilocks64.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:goldilocks_field",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "P31",
    srcs = ["P31.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "P30",
    srcs = ["P30.cpp"],
    deps = [
        ":field_benchmarks",
        ":interpolation_def",
        "//src/math/field:field_uint",
        "//src/math/util:prime",
        "//src/util:log",
        "//src/util:smart_assert",
    ],
)
