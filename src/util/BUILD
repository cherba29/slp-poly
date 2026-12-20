load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("@rules_cc//cc:cc_test.bzl", "cc_test")
load("//third_party:cppenum.bzl", "gen_cppenum")

gen_cppenum(
    enum_file = "LevelEnum.yaml",
)

gen_cppenum(
    enum_file = "LogLevelEnum.yaml",
    visibility = ["//src/runprofile:__pkg__"],
)

gen_cppenum(
    enum_file = "LogModuleEnum.yaml",
    visibility = ["//src/runprofile:__pkg__"],
)

gen_cppenum(
    enum_file = "LogTagEnum.yaml",
    visibility = ["//src/runprofile:__pkg__"],
)

cc_library(
    name = "log",
    strip_include_prefix = "/src",
    srcs = ["log.cpp"],
    hdrs = ["log.h"],
    visibility = [
        "//:__pkg__",
        "//src/complexity:__pkg__",
        "//src/context:__pkg__",
        "//src/context/maple:__pkg__",
        "//src/eval/util:__pkg__",
        "//src/interp:__pkg__",
        "//src/math/fft:__pkg__",
        "//src/operation/field:__pkg__",
        "//src/run:__pkg__",
        "//src/runprofile:__pkg__",
    ],
    deps = [
        ":LogLevelEnum",
        ":LogModuleEnum",
        ":LogTagEnum",
        "@boost//:core",
        "@boost//:date_time",
        "@boost//:filesystem",
        "@boost//:log",
    ],
)

cc_library(
    name = "multi_index_map",
    strip_include_prefix = "/src",
    srcs = ["MultiIndexMap.cpp"],
    hdrs = ["MultiIndexMap.h"],
    visibility = [
        "//:__pkg__",
        "//src/run:__pkg__",
        "//src/runprofile:__pkg__",
    ],
    deps = [
        "@boost//:variant",
        "@yaml-cpp//:yaml-cpp",
    ],
)

cc_test(
    name = "multi_index_map_test",
    size = "small",
    srcs = ["MultiIndexMap.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":multi_index_map",
        "@boost//:test.so",
    ],
)

cc_library(
    name = "smart_assert",
    strip_include_prefix = "/src",
    srcs = [
        "SmartAssert.cpp",
    ],
    hdrs = [
        "SmartAssert.h",
    ],
    visibility = [
        "//src/algebra:__pkg__",
        "//src/context:__pkg__",
        "//src/eval/util:__pkg__",
        "//src/math/fft:__pkg__",
        "//src/math/util:__pkg__",
        "//src/math/vandermonde:__pkg__",
        "//src/run:__pkg__",
        "//src/runprofile:__pkg__",
    ],
    deps = [
        ":LevelEnum",
        "@boost//:lexical_cast",
    ],
)

cc_test(
    name = "smart_assert_test",
    size = "small",
    srcs = ["SmartAssert.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":smart_assert",
        "@boost//:test.so",
    ],
)

cc_library(
    name = "timer",
    strip_include_prefix = "/src",
    srcs = [
        "Timer.cpp",
    ],
    hdrs = [
        "Timer.h",
    ],
    visibility = [
        "//:__pkg__",
        "//src/interp:__pkg__",
    ],
)

cc_test(
    name = "timer_test",
    size = "small",
    srcs = ["Timer.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":timer",
        "@boost//:test.so",
    ],
)

cc_library(
    name = "thread_pool",
    strip_include_prefix = "/src",
    hdrs = [
        "ThreadPool.h",
    ],
    linkopts = ["-lpthread"],
    visibility = [
        "//src/eval:__pkg__",
        "//src/interp:__pkg__",
        "//src/math:__pkg__",
        "//src/math/fft:__pkg__",
        "//src/math/vandermonde:__pkg__",
        "//src/operation/vandermonde:__pkg__",
        "//src/run:__pkg__",
    ],
)

cc_test(
    name = "thread_pool_test",
    size = "small",
    srcs = ["ThreadPool.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":thread_pool",
        "@boost//:test.so",
    ],
)
