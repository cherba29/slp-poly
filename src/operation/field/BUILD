load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "benchmark",
    strip_include_prefix = "/src",
    hdrs = [
        "FieldOperations.h",
        "Operation.h",
        "benchmark.h",
    ],
    visibility = [
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/complexity:equation",
        "//src/complexity:tracker",
        "//src/math:base",
        "//src/util:log",
    ],
)

cc_library(
    name = "setup",
    strip_include_prefix = "/src",
    hdrs = [
        "setup.h",
    ],
    visibility = [
        "//src/algebra:__pkg__",
        "//src/eval:__pkg__",
        "//src/interp:__pkg__",
        "//src/math:__pkg__",
    ],
    deps = [
        "//src/math/field",
        "//src/math/field:crt",
        "//src/math/field:crt2",
        "//src/math/field:field_uint",
        "//src/math/field:field_uint2x",
        "//src/math/field:goldilocks_field",
        "//src/math/field/util",
        "@boost//:mpl",
    ],
)
