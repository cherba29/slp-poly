load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "field_traits",
    strip_include_prefix = "/src",
    hdrs = [
        "FieldTraits.h",
    ],
    visibility = [
        "//src/algebra:__pkg__",
        "//src/eval:__pkg__",
        "//src/interp:__pkg__",
        "//src/math:__pkg__",
        "//src/math/vandermonde:__pkg__",
        "//src/run:__pkg__",
    ],
)

cc_library(
    name = "crt",
    strip_include_prefix = "/src",
    hdrs = [
        "CRT.h",
        "CRT-Impl.h",
    ],
    visibility = [
        "//src/operation/field:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/math:base",
        "//src/math/util:random",
    ],
)

cc_library(
    name = "crt2",
    strip_include_prefix = "/src",
    hdrs = [
        "CRT2.h",
        "CRT2-Impl.h",
    ],
    visibility = [
        "//src/operation/field:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/math:base",
        "//src/math/util:random",
    ],
)

cc_library(
    name = "field",
    strip_include_prefix = "/src",
    hdrs = [
        "Field.h",
        "Field-Impl.h",
    ],
    visibility = [
        "//src/operation/field:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/math:base",
        "//src/math/util:modular-x86",
        "//src/math/util:prime",
        "//src/math/util:random",
        "//src/math/util:static",
    ],
)

cc_library(
    name = "field_uint",
    strip_include_prefix = "/src",
    hdrs = [
        "Field_uint.h",
        "Field_uint-Impl.h",
    ],
    visibility = [
        "//src/operation/field:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/math:base",
        "//src/math/util:modular-x86",
        "//src/math/util:random",
        "//src/math/util:static",
    ],
)

cc_library(
    name = "goldilocks_field",
    strip_include_prefix = "/src",
    hdrs = [
        "GoldilocksField.h",
        "GoldilocksField-Impl.h",
    ],
    visibility = [
        "//src/operation/field:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/math:base",
        "//src/math/util:modular-x86",
        "//src/math/util:random",
        "//src/math/util:static",
    ],
)

cc_library(
    name = "field_uint2x",
    strip_include_prefix = "/src",
    hdrs = [
        "Field_uint2x.h",
        "Field_uint2x-Impl.h",
    ],
    visibility = [
        "//src/operation/field:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/math:base",
        "//src/math/util:modular-x86",
        "//src/math/util:random",
        "//src/math/util:static",
    ],
)

cc_library(
    name = "field_uint2x32",
    strip_include_prefix = "/src",
    hdrs = [
        "Field_uint2x32.h",
        "Field_uint2x32-Impl.h",
    ],
    visibility = [
    ],
    deps = [
        "//src/math:base",
        "//src/math/util:modular-x86",
        "//src/math/util:random",
        "//src/math/util:static",
    ],
)
