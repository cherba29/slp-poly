load("@rules_cc//cc:cc_binary.bzl", "cc_binary")
load("@rules_python//python:defs.bzl", "py_binary")

exports_files(["VERSION"])

cc_binary(
    name = "slp-poly",
    srcs = [
        "//src:main.cpp",
    ],
    # -1 -- Embedding of build information is controlled by the --[no]stamp flag.
    stamp = -1,
    visibility = [
        "//src/try_out:__pkg__",
    ],
    deps = [
        "//src:ReturnValue",
        "//src/context/maple:parser",
        "//src/platform",
        "//src/run:field_benchmarks",
        "//src/run:interpolation",
        "//src/runprofile:util",
        "//src/runprofile/factory:command_line",
        "//src/util:log",
        "//src/util:multi_index_map",
        "//src/util:timer",
        "@boost//:timer",
        "@yaml-cpp//:yaml-cpp",
    ],
)

py_binary(
    name = "clang_format",
    srcs = ["//third_party/clang_format:clang_format_runner.py"],
    main = "clang_format_runner.py",
)
