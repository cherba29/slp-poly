load("@rules_python//python:defs.bzl", "py_binary")

py_binary(
    name = "gen_cppenum",
    srcs = [
        "cppenum/gen.py",
    ],
    data = [
        "templates/cpp.mako",
        "templates/h.mako",
        "templates/shared.mako",
        "templates/t.cpp.mako",
    ],
    main = "cppenum/gen.py",
    visibility = ["//visibility:public"],
)
