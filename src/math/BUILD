load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("@rules_cc//cc:cc_test.bzl", "cc_test")

cc_library(
    name = "base",
    strip_include_prefix = "/src",
    hdrs = [
        "Base.h",
    ],
    visibility = [
        "//src/complexity:__pkg__",
        "//src/math/fft:__pkg__",
        "//src/math/field:__pkg__",
        "//src/math/field/util:__pkg__",
        "//src/math/util:__pkg__",
        "//src/operation/field:__pkg__",
        "//src/operation/vandermonde:__pkg__",
        "//src/run:__pkg__",
        "//src/runprofile:__pkg__",
    ],
    deps = [
        "@boost//:static_assert",
    ],
)

cc_test(
    name = "base_test",
    size = "small",
    srcs = [
        "Base.t.cpp",
    ],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":base",
        "//src/operation/field:setup",
        "@boost//:test.so",
    ],
)

cc_test(
    name = "field_test",
    size = "small",
    srcs = [
        "Field.t.cpp",
    ],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        "//src/math/field:field_traits",
        "//src/operation/field:setup",
        "@boost//:test.so",
        "@boost//:timer",
    ],
)

cc_test(
    name = "modular-x86_test",
    size = "small",
    srcs = [
        "modular-x86.t.cpp",
    ],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        "//src/math/util:modular-x86",
        "//src/math/util:prime",
        "@boost//:test.so",
    ],
)

cc_test(
    name = "prime_test",
    size = "small",
    srcs = [
        "Prime.t.cpp",
    ],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        "//src/math/util:prime",
        "@boost//:test.so",
    ],
)

cc_test(
    name = "vandermonde_test",
    size = "small",
    srcs = [
        "Vandermonde.t.cpp",
    ],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        "//src/math/vandermonde:fft_solver",
        "//src/math/vandermonde:quad_solver",
        "//src/operation/field:setup",
        "//src/util:thread_pool",
        "@boost//:test.so",
    ],
)
