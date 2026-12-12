load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "util",
    strip_include_prefix = "/src",
    hdrs = [
        "Field-Util.h",
    ],
    visibility = [
        "//src/eval:__pkg__",
        "//src/eval/util:__pkg__",
        "//src/operation/field:__pkg__",
    ],
    deps = [
        "//src/math:base",
        "@boost//:smart_ptr",
    ],
)
