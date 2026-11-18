load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "util",
    hdrs = [
        "Field-Util.h",
    ],
    visibility = [
        "//eval:__pkg__",
        "//eval/util:__pkg__",
        "//operation/field:__pkg__",
    ],
    deps = [
        "//math:base",
        "@boost//:smart_ptr",
    ],
)
