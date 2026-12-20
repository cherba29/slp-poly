load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("@rules_cc//cc:cc_test.bzl", "cc_test")
load("//third_party:cppenum.bzl", "gen_cppenum")

gen_cppenum(
    enum_file = "PrunningEnum.yaml",
    visibility = ["//src/runprofile:__pkg__"],
)

gen_cppenum(
    enum_file = "UnivInterpEnum.yaml",
    visibility = ["//src/runprofile:__pkg__"],
)

gen_cppenum(
    enum_file = "VandSolveTypeEnum.yaml",
    visibility = [
        "//src/run:__pkg__",
        "//src/runprofile:__pkg__",
    ],
)

gen_cppenum(
    enum_file = "VarOrderEnum.yaml",
    visibility = ["//src/runprofile:__pkg__"],
)

cc_library(
    name = "interpolator",
    strip_include_prefix = "/src",
    srcs = [
        "Interpolator.cpp",
    ],
    hdrs = [
        "Interpolator.h",
        "Interpolator-impl.h",
    ],
    visibility = [
        "//src/run:__pkg__",
    ],
    deps = [
        ":PrunningEnum",
        ":VarOrderEnum",
        ":newton",
        ":vand_solver_factory",
        "//src/algebra:partial_polynomial",
        "//src/algebra:polynomial",
        "//src/complexity:perf_registry",
        "//src/eval:code_generator",
        "//src/eval:univ_evaluator",
        "//src/eval/util:instruction_max_degree",
        "//src/math/field:field_traits",
        "//src/math/util:modular-x86",
        "//src/math/util:prime",
        "//src/math/util:random",
        "//src/math/vandermonde:quad_solver",
        "//src/util:thread_pool",
        "//src/util:timer",
        "@boost//:smart_ptr",
        "@boost//:timer",
    ],
)

cc_library(
    name = "newton",
    strip_include_prefix = "/src",
    hdrs = [
        "Newton.h",
    ],
    visibility = [
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/algebra:polynomial",
        "//src/math/util:random",
        "//src/util:log",
    ],
)

cc_test(
    name = "newton_test",
    size = "small",
    srcs = ["Newton.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":newton",
        "//src/operation/field:setup",
        "@boost//:test.so",
    ],
)

cc_library(
    name = "vand_solver_factory",
    strip_include_prefix = "/src",
    srcs = [
        "VandSolverFactory.cpp",
    ],
    hdrs = [
        "VandSolverFactory.h",
        "VandSolverFactory-impl.h",
    ],
    visibility = [
    ],
    deps = [
        ":VandSolveTypeEnum",
        "//src/complexity:AlgEnum",
        "//src/complexity:perf_alg",
        "//src/complexity:perf_registry",
        "//src/math/vandermonde:fft_solver",
        "//src/math/vandermonde:quad_solver",
        "//src/math/vandermonde:solver",
        "//src/util:thread_pool",
    ],
)

cc_test(
    name = "vand_solver_factory_test",
    size = "small",
    srcs = ["VandSolverFactory.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":vand_solver_factory",
        "//src/complexity:AlgEnum",
        "//src/complexity:perf_registry",
        "//src/math/util:prime",
        "//src/operation/field:setup",
        "@boost//:test.so",
    ],
)

cc_test(
    name = "interpolator_test",
    size = "small",
    srcs = ["Interpolator.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":interpolator",
        ":vand_solver_factory",
        "//src/complexity:AlgEnum",
        "//src/complexity:perf_registry",
        "//src/context/maple:parser",
        "//src/eval:code_generator",
        "//src/operation/field:setup",
        "@boost//:test.so",
    ],
)
