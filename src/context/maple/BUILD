load("@rules_cc//cc:cc_test.bzl", "cc_test")
load("//third_party:flex_bison.bzl", "cc_flex_bison_library")

cc_flex_bison_library(
    name = "parser",
    srcs = [
        "Driver.cpp",
    ],
    hdrs = [
        "Driver.h",
        "Scanner.h",
    ],
    bison_file = "Parser.yy",
    flex_file = "Scanner.ll",
    visibility = [
        "//:__pkg__",
        "//src/eval:__pkg__",
        "//src/interp:__pkg__",
    ],
    deps = [
        "//src/context",
        "//src/context:interp_context",
        "//src/util:log",
        "@boost//:smart_ptr",
    ],
)

cc_test(
    name = "driver_test",
    size = "small",
    srcs = ["Driver.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":parser",
        "//src/context:interp_context",
        "@boost//:test.so",
    ],
)
