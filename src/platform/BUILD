load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("@rules_cc//cc:cc_test.bzl", "cc_test")

cc_library(
    name = "platform",
    strip_include_prefix = "/src",
    srcs = [
        "Platform.cpp",
    ],
    hdrs = [
        "Platform.h",
    ],
    defines = ["BOOST_BIND_GLOBAL_PLACEHOLDERS"],
    visibility = ["//:__pkg__"],
    deps = [
        ":build_info",
        "@boost//:date_time",
    ],
)

cc_library(
    name = "build_info",
    strip_include_prefix = "/src",
    hdrs = [
        "BuildInfo.h",
    ],
    linkstamp = "BuildInfo.cpp",
)

cc_test(
    name = "platform_test",
    srcs = ["Platform.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":platform",
        "@boost//:test.so",
    ],
)
