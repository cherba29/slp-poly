load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("@rules_cc//cc:cc_test.bzl", "cc_test")
load("//third_party:cppenum.bzl", "gen_cppenum")

gen_cppenum(
    enum_file = "InstructionEnum.yaml",
    visibility = [
        "//src/eval/util:__pkg__",
    ],
)

cc_library(
    name = "code_generator",
    strip_include_prefix = "/src",
    hdrs = [
        "CodeGenerator.h",
        "CodeGenerator-Impl.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/context:interp_context",
        "//src/context:printer",
        "//src/eval/util:data_allocator",
        "//src/eval/util:instruction_printer",
    ],
)

cc_library(
    name = "evaluator",
    strip_include_prefix = "/src",
    hdrs = [
        "Evaluator.h",
    ],
    visibility = [
        "//src/operation/eval:__pkg__",
    ],
    deps = [
        ":instruction",
        "//src/eval/util:code_annotation",
        "//src/math/field:field_traits",
        "//src/math/field/util",
    ],
)

cc_library(
    name = "instruction",
    strip_include_prefix = "/src",
    hdrs = [
        "Instruction.h",
    ],
    visibility = [
        "//src/eval/util:__pkg__",
    ],
    deps = [
        ":InstructionEnum",
    ],
)

cc_library(
    name = "univ_evaluator",
    strip_include_prefix = "/src",
    hdrs = [
        "UnivEvaluator.h",
    ],
    visibility = [
        "//src/interp:__pkg__",
    ],
    deps = [
        ":evaluator",
    ],
)

cc_test(
    name = "evaluator_test",
    size = "small",
    srcs = ["Evaluator.t.cpp"],
    defines = [
        "BOOST_TEST_MAIN",
        "BOOST_TEST_DYN_LINK",
    ],
    deps = [
        ":code_generator",
        ":evaluator",
        ":univ_evaluator",
        "//src/context/maple:parser",
        "//src/eval/util:data_allocator",
        "//src/eval/util:instruction_max_degree",
        "//src/operation/field:setup",
        "//src/util:thread_pool",
        "@boost//:test.so",
    ],
)
