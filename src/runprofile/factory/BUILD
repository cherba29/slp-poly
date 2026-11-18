load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "command_line",
    srcs = [
        "CommandLine.cpp",
    ],
    hdrs = [
        "CommandLine.h",
    ],
    visibility = [
        "//:__pkg__",
        "//runprofile:__pkg__",
    ],
    deps = [
        "//runprofile",
        "@boost//:algorithm",
        "@boost//:program_options",
        "@boost//:static_assert",
        "@boost//:type_traits",
    ],
)
