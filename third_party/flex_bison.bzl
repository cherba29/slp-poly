load("@rules_cc//cc:cc_library.bzl", "cc_library")

def cc_flex_bison_library(
        name,
        flex_file,
        bison_file,
        hdrs = [],
        srcs = [],
        deps = [],
        visibility = None):
    flex_out_file = flex_file + ".cpp"
    flex_cmd = "\n".join([
        "FLEX=$$(command -v flex)",
        "REAL_FLEX=\"$$FLEX\"",
        "if [ \"$$FLEX\" = \"/usr/bin/flex\" ] && command -v xcrun >/dev/null 2>&1; then",
        "  XCRUN_FLEX=$$(xcrun --find flex 2>/dev/null || true)",
        "  if [ -n \"$$XCRUN_FLEX\" ]; then REAL_FLEX=\"$$XCRUN_FLEX\"; fi",
        "fi",
        "\"$$REAL_FLEX\" -o $(@D)/%s $(location %s)" % (flex_out_file, flex_file),
        "FLEX_HDR=\"$$(dirname \"$$(dirname \"$$REAL_FLEX\")\")/include/FlexLexer.h\"",
        "if [ ! -f \"$$FLEX_HDR\" ]; then FLEX_HDR=/usr/include/FlexLexer.h; fi",
        "if [ ! -f \"$$FLEX_HDR\" ]; then",
        "  echo \"ERROR: Could not locate FlexLexer.h matching $$REAL_FLEX\" >&2",
        "  exit 1",
        "fi",
        "cp \"$$FLEX_HDR\" $(@D)/FlexLexer.h",
    ])
    native.genrule(
        name = name + "_flex",
        outs = [flex_out_file, "FlexLexer.h"],
        srcs = [flex_file],
        cmd = flex_cmd,
    )

    bison_name = bison_file[:bison_file.rindex(".")]
    h_out_file = bison_name + ".hpp"
    cpp_out_file = bison_name + ".cpp"

    bison_cmd = "\n".join([
        "BISON=$$(command -v bison || true)",
        "if [ -z \"$$BISON\" ] || \"$$BISON\" --version | grep -qE '^bison .* 2\\.[0-3](\\.|$$)'; then",
        "  for candidate in /opt/homebrew/opt/bison/bin/bison /usr/local/opt/bison/bin/bison; do",
        "    if [ -x \"$$candidate\" ]; then",
        "      BISON=\"$$candidate\"",
        "      break",
        "    fi",
        "  done",
        "fi",
        "if [ -z \"$$BISON\" ] || \"$$BISON\" --version | grep -qE '^bison .* 2\\.[0-3](\\.|$$)'; then",
        "  echo 'ERROR: GNU Bison >= 2.4 (3.x recommended) is required; on macOS run: brew install bison' >&2",
        "  exit 1",
        "fi",
        "ARG_ADJUST=$$(\"$$BISON\" --version | grep -qE '^bison .* 3\\..*' && echo -Wno-deprecated || true)",
        "\"$$BISON\" $$ARG_ADJUST -o $(@D)/%s $(location %s)" % (cpp_out_file, bison_file),
    ])

    native.genrule(
        name = name + "_bison",
        outs = [h_out_file, cpp_out_file, "stack.hh", "position.hh", "location.hh"],
        srcs = [bison_file],
        cmd = bison_cmd,
    )
    pkg = native.package_name()
    strip_prefix = "/src" if (pkg == "src" or pkg.startswith("src/")) else None
    cc_library(
        name = name,
        hdrs = hdrs + [h_out_file, "stack.hh", "position.hh", "location.hh", "FlexLexer.h"],
        srcs = srcs + [cpp_out_file, flex_out_file],
        includes = ["."],
        strip_include_prefix = strip_prefix,
        deps = deps,
        visibility = visibility,
    )
