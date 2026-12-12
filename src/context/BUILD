load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("//third_party:cppenum.bzl", "gen_cppenum")

cc_library(
    name = "context",
    strip_include_prefix = "/src",
    hdrs = [
        "context.h",
    ],
    visibility = [
        "//src/context/maple:__pkg__",
    ],
    deps = [
        ":FunctionEnum",
        ":assignment",
        ":determinant",
        ":function",
        ":id",
        ":integer",
        ":matrix",
        ":named_value",
        ":negation",
        ":power",
        ":processor",
        ":product",
        ":real_number",
        ":statement",
        ":string",
        ":sum",
        ":table",
        ":value",
        ":value_list",
    ],
)

cc_library(
    name = "assignment",
    strip_include_prefix = "/src",
    hdrs = [
        "Assignment.h",
    ],
    deps = [
        ":statement",
        ":value",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "determinant",
    strip_include_prefix = "/src",
    hdrs = [
        "Determinant.h",
    ],
    deps = [
        ":value",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "function",
    strip_include_prefix = "/src",
    hdrs = [
        "Function.h",
    ],
    deps = [
        ":FunctionEnum",
        ":value_list",
        "@boost//:smart_ptr",
    ],
)

gen_cppenum(
    enum_file = "FunctionEnum.yaml",
)

cc_library(
    name = "id",
    strip_include_prefix = "/src",
    hdrs = [
        "Id.h",
    ],
    deps = [
        ":value",
    ],
)

cc_library(
    name = "integer",
    strip_include_prefix = "/src",
    hdrs = [
        "Integer.h",
    ],
    deps = [
        ":value",
    ],
)

cc_library(
    name = "interp_context",
    strip_include_prefix = "/src",
    hdrs = [
        "InterpContext.h",
    ],
    visibility = [
        "//src/context/maple:__pkg__",
        "//src/eval:__pkg__",
    ],
    deps = [
        ":context",
        "//src/util:log",
    ],
)

cc_library(
    name = "matrix",
    strip_include_prefix = "/src",
    hdrs = [
        "Matrix.h",
    ],
    deps = [
        ":integer",
        ":value",
    ],
)

cc_library(
    name = "named_value",
    strip_include_prefix = "/src",
    hdrs = [
        "NamedValue.h",
    ],
    deps = [
        ":value",
    ],
)

cc_library(
    name = "negation",
    strip_include_prefix = "/src",
    hdrs = [
        "Negation.h",
    ],
    deps = [
        ":value",
        "//src/util:smart_assert",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "power",
    strip_include_prefix = "/src",
    hdrs = [
        "Power.h",
    ],
    deps = [
        ":value",
        "//src/util:smart_assert",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "printer",
    strip_include_prefix = "/src",
    srcs = [
        "Printer.cpp",
    ],
    hdrs = [
        "Printer.h",
    ],
    visibility = [
        "//src/eval:__pkg__",
    ],
    deps = [
        ":context",
    ],
)

cc_library(
    name = "processor",
    strip_include_prefix = "/src",
    hdrs = [
        "Processor.h",
    ],
)

cc_library(
    name = "product",
    strip_include_prefix = "/src",
    hdrs = [
        "Product.h",
    ],
    deps = [
        ":value",
        "//src/util:smart_assert",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "real_number",
    strip_include_prefix = "/src",
    hdrs = [
        "RealNumber.h",
    ],
    deps = [
        ":value",
    ],
)

cc_library(
    name = "statement",
    strip_include_prefix = "/src",
    hdrs = [
        "Statement.h",
    ],
)

cc_library(
    name = "string",
    strip_include_prefix = "/src",
    hdrs = [
        "String.h",
    ],
    deps = [
        ":processor",
        ":value",
    ],
)

cc_library(
    name = "sum",
    strip_include_prefix = "/src",
    hdrs = [
        "Sum.h",
    ],
    deps = [
        ":value",
        "//src/util:smart_assert",
        "@boost//:smart_ptr",
    ],
)

cc_library(
    name = "table",
    strip_include_prefix = "/src",
    hdrs = [
        "Table.h",
    ],
)

cc_library(
    name = "value",
    strip_include_prefix = "/src",
    srcs = [
        "Value.cpp",
    ],
    hdrs = [
        "Value.h",
    ],
)

cc_library(
    name = "value_list",
    strip_include_prefix = "/src",
    srcs = [
        "ValueList.cpp",
    ],
    hdrs = [
        "ValueList.h",
    ],
    deps = [
        ":value",
    ],
)
