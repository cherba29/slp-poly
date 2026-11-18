load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "crt",
    hdrs = [
        "CRT.h",
        "CRT-Impl.h",
    ],
    visibility = [
        "//operation/field:__pkg__",
        "//run:__pkg__",
    ],
    deps = [
        "//math:base",
        "//math/util:random",
    ],
)

cc_library(
    name = "crt2",
    hdrs = [
        "CRT2.h",
        "CRT2-Impl.h",
    ],
    visibility = [
        "//operation/field:__pkg__",
        "//run:__pkg__",
    ],
    deps = [
        "//math:base",
        "//math/util:random",
    ],
)

cc_library(
    name = "field",
    hdrs = [
        "Field.h",
        "Field-Impl.h",
    ],
    visibility = [
        "//operation/field:__pkg__",
        "//run:__pkg__",
    ],
    deps = [
        "//math:base",
        "//math/util:modular-x86",
        "//math/util:prime",
        "//math/util:random",
        "//math/util:static",
    ],
)

cc_library(
    name = "field_uint",
    hdrs = [
        "Field_uint.h",
        "Field_uint-Impl.h",
    ],
    visibility = [
        "//operation/field:__pkg__",
        "//run:__pkg__",
    ],
    deps = [
        "//math:base",
        "//math/util:modular-x86",
        "//math/util:random",
        "//math/util:static",
    ],
)

cc_library(
    name = "field_uint2x",
    hdrs = [
        "Field_uint2x.h",
        "Field_uint2x-Impl.h",
    ],
    visibility = [
        "//operation/field:__pkg__",
        "//run:__pkg__",
    ],
    deps = [
        "//math:base",
        "//math/util:modular-x86",
        "//math/util:random",
        "//math/util:static",
    ],
)

cc_library(
    name = "field_uint2x32",
    hdrs = [
        "Field_uint2x32.h",
        "Field_uint2x32-Impl.h",
    ],
    visibility = [
    ],
    deps = [
        "//math:base",
        "//math/util:modular-x86",
        "//math/util:random",
        "//math/util:static",
    ],
)
