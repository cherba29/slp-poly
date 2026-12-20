load("@rules_cc//cc:cc_library.bzl", "cc_library")
load("@rules_cc//cc:cc_test.bzl", "cc_test")

genrule(
    name = "version_hdr",
    srcs = ["//:VERSION"],
    outs = ["Version.h"],
    cmd = """
VER=$$(tr -d '[:space:]' < $(location //:VERSION))
MAJOR=$$(echo "$$VER" | cut -d. -f1)
MINOR=$$(echo "$$VER" | cut -d. -f2)
PATCH=$$(echo "$$VER" | cut -d. -f3)
cat > $@ <<EOF
#ifndef SLP_POLY_PLATFORM_VERSION_H
#define SLP_POLY_PLATFORM_VERSION_H
#define SLP_POLY_VERSION_MAJOR $$MAJOR
#define SLP_POLY_VERSION_MINOR $$MINOR
#define SLP_POLY_VERSION_PATCH $$PATCH
#define SLP_POLY_VERSION_STR "$$VER"
#endif  // SLP_POLY_PLATFORM_VERSION_H
EOF
""",
)

cc_library(
    name = "platform",
    strip_include_prefix = "/src",
    srcs = [
        "Platform.cpp",
    ],
    hdrs = [
        "Platform.h",
        ":version_hdr",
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
    size = "small",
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
