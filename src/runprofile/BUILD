load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("@rules_cc//cc:cc_test.bzl", "cc_test")
load("//third_party:cppenum.bzl", "gen_cppenum")

gen_cppenum(enum_file = "ActionEnum.yaml")

gen_cppenum(enum_file = "FieldOptionEnum.yaml")

cc_library(
    name = "interp_profile",
    strip_include_prefix = "/src",
    srcs = [
        "InterpProfile.cpp",
    ],
    hdrs = [
        "InterpProfile.h",
    ],
    visibility = [
        "//src/run:__pkg__",
    ],
    deps = [
        ":FieldOptionEnum",
        "//src/interp:PrunningEnum",
        "//src/interp:UnivInterpEnum",
        "//src/interp:VandSolveTypeEnum",
        "//src/interp:VarOrderEnum",
        "//src/math:base",
        "//src/util:smart_assert",
        "@boost//:algorithm",
        "@boost//:optional",
    ],
)

cc_test(
    name = "interp_profile_test",
    size = "small",
    srcs = [
        "InterpProfile.t.cpp",
    ],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":interp_profile",
        "@boost//:test.so",
    ],
)

cc_library(
    name = "runprofile",
    strip_include_prefix = "/src",
    srcs = [
        "RunProfile.cpp",
    ],
    hdrs = [
        "RunProfile.h",
    ],
    visibility = [
        "//:__pkg__",
        "//src/runprofile/factory:__pkg__",
    ],
    deps = [
        ":ActionEnum",
        ":interp_profile",
        "//src/util:log",
        "@boost//:optional",
    ],
)

cc_test(
    name = "run_profile_test",
    size = "small",
    srcs = [
        "RunProfile.t.cpp",
    ],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":runprofile",
        "//src/runprofile/factory:command_line",
        "@boost//:test.so",
    ],
)

cc_library(
    name = "util",
    strip_include_prefix = "/src",
    hdrs = [
        "util.h",
    ],
    visibility = [
        "//:__pkg__",
    ],
    deps = [
        ":runprofile",
        "//src/util:log",
        "//src/util:multi_index_map",
    ],
)
