load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "benchmark",
    strip_include_prefix = "/src",
    hdrs = [
        "benchmark.h",
    ],
    visibility = [
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/complexity:equation",
        "//src/complexity:tracker",
        "//src/eval:evaluator",
        "@boost//:smart_ptr",
    ],
)
