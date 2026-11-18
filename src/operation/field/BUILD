load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "benchmark",
    hdrs = [
        "FieldOperations.h",
        "Operation.h",
        "benchmark.h",
    ],
    visibility = [
        "//run:__pkg__",
    ],
    deps = [
        "//complexity:equation",
        "//complexity:tracker",
        "//math:base",
        "//util:log",
        "@boost//:timer",
    ],
)

cc_library(
    name = "setup",
    hdrs = [
        "setup.h",
    ],
    visibility = [
        "//algebra:__pkg__",
        "//interp:__pkg__",
        "//math:__pkg__",
    ],
    deps = [
        "//math/field",
        "//math/field:crt",
        "//math/field:crt2",
        "//math/field:field_uint",
        "//math/field:field_uint2x",
        "//math/field/util",
        "@boost//:mpl",
    ],
)
