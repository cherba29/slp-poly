load("@rules_cc//cc:cc_library.bzl", "cc_library")

cc_library(
    name = "code_annotation",
    strip_include_prefix = "/src",
    hdrs = [
        "CodeAnnotation.h",
    ],
    visibility = [
        "//src/eval:__pkg__",
    ],
    deps = [
        "//src/util:log",
    ],
)

cc_library(
    name = "data_allocator",
    strip_include_prefix = "/src",
    hdrs = [
        "DataAllocator.h",
    ],
    visibility = [
        "//src/eval:__pkg__",
    ],
    deps = [
    ],
)

cc_library(
    name = "instruction_counter",
    strip_include_prefix = "/src",
    hdrs = [
        "InstructionCounter.h",
    ],
    visibility = [
        "//src/run:__pkg__",
    ],
    deps = [
        "//src/eval:InstructionEnum",
        "//src/eval:instruction",
    ],
)

cc_library(
    name = "instruction_max_degree",
    strip_include_prefix = "/src",
    hdrs = [
        "InstructionMaxDegree.h",
    ],
    visibility = [
        "//src/eval:__pkg__",
        "//src/interp:__pkg__",
    ],
    deps = [
        "//src/eval:instruction",
        "//src/util:smart_assert",
    ],
)

cc_library(
    name = "instruction_printer",
    strip_include_prefix = "/src",
    hdrs = [
        "InstructionPrinter.h",
    ],
    visibility = [
        "//src/eval:__pkg__",
    ],
    deps = [
        "//src/math/field/util",
    ],
)
