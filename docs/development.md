# Developer Guide

This document covers building, testing, code coverage, formatting, and repository conventions for `slp-poly` contributors.

## Repository Layout

| Directory / File | Purpose |
| --- | --- |
| `MODULE.bazel`, `BUILD`, `.bazelrc`, `.bazelversion` | Root Bazel workspace configuration, Bzlmod dependencies (Boost 1.92.0, `yaml-cpp`, `cppenum`), and build configs |
| `src/main.cpp` | CLI entry point |
| `src/context/maple/` | Flex/Bison lexer & parser for Maple-style SLP input files |
| `src/eval/` | SLP bytecode compiler, bytecode evaluator, and univariate evaluator |
| `src/math/field/` | Finite-field implementations (`Field_uint`, `GoldilocksField`, `Field_uint2x`, `Field`, `CRT`, `CRT2`) |
| `src/math/util/` | Modular arithmetic (`modular-x86.h`), 31/30-bit AVX2 kernels (`avx2-mod32.h`), primes, and thread-safe RNG |
| `src/math/fft/` | Radix-2 DIT NTT/FFT, polynomial multiplication, inversion, and `polyDivMod` |
| `src/math/vandermonde/` | Parallel quadratic $O(n^2)$ (`QuadSolver`) and FFT $O(n \log^2 n)$ (`FFTSolver`) Vandermonde solvers |
| `src/interp/` | Multivariate sparse interpolator (`Interpolator`), Newton univariate interpolation, and adaptive `VandSolverFactory` |
| `src/complexity/` | Startup runtime calibration (`Estimator`, `Perf`, complexity equations) |
| `src/run/`, `src/runprofile/` | CLI option parsing, field dispatch units, benchmark & interpolation runners |
| `src/util/` | `ThreadPool`, Boost.Log setup, assertions, timers, and YAML `MultiIndexMap` |
| `src/try_out/` | Example `.slp` inputs and end-to-end Python integration test (`slp_poly_test.py`) |
| `docs/dev-log.md` | Historical performance analyses and engineering design notes |

## Build Configurations

Bazel is the sole maintained build system (legacy `src/CMakeLists.txt` is unmaintained).

- **Default (fast build, unoptimized)**:
  ```bash
  bazel build //:slp-poly
  ```
- **Optimized release build (recommended for benchmarking and real workloads)**:
  ```bash
  bazel build -c opt //:slp-poly
  ```
- **Native CPU optimized build** (`-c opt -O3 -march=native`, defined in `.bazelrc`):
  ```bash
  bazel build --config=native //:slp-poly
  ```

### Compiled Field Backends

Enabled finite-field instantiations are controlled by `-DFIELD_*` flags in `.bazelrc` (e.g., `FIELD_P31`, `FIELD_P30`, `FIELD_A32`, `FIELD_A64`, `FIELD_GOLDILOCKS64`, `FIELD_AB64`, `FIELD_CRT64`, `FIELD_DYNAMIC32`, `FIELD_DYNAMIC64`). You can comment out unused fields in `.bazelrc` to shorten local compile times.

## Testing

Run the full test suite (all C++ unit tests and Python CLI integration tests):

```bash
bazel test //...
```

Run tests with release optimizations (significantly faster for large math/Vandermonde tests):

```bash
bazel test -c opt //...
```

Run only C++ unit tests:

```bash
bazel test $(bazel query 'kind("cc_test", //...)')
```

Run specific test targets:

```bash
bazel test -c opt //src/math:vandermonde_test
bazel test -c opt //src/util:thread_pool_test
bazel test -c opt //src/interp:vand_solver_factory_test
bazel test -c opt //src/try_out:slp_poly_test
```

> **Note:** `src/try_out/slp_poly_test.py` asserts the exact output of `--help` and `-b --help`. Keep interpolation-specific flags under `interpOptions` (`-t --help`) unless updating the test expectations intentionally.

## Code Coverage

Install `lcov` (e.g., `sudo apt install lcov`) to generate terminal and HTML coverage reports from Bazel's LCOV output:

```bash
# Run coverage across all C++ unit tests and generate a combined LCOV report
bazel coverage --combined_report=lcov --instrumentation_filter="^//src/" $(bazel query 'kind("cc_test", //...)')

# View coverage summary in the terminal
lcov --summary $(bazel info output_path)/_coverage/_coverage_report.dat

# View per-file breakdown
lcov --list $(bazel info output_path)/_coverage/_coverage_report.dat

# Generate an HTML report in ./coverage_html
genhtml -o coverage_html $(bazel info output_path)/_coverage/_coverage_report.dat
```

## Code Formatting

Formatting rules are defined in `.clang-format`. Install `clang-format` (e.g., `sudo apt install clang-format`) and run:

```bash
bazel run //:clang_format
```

## IDE Setup (CLion)

The repository root contains a `.clwb/` project view configuration for the CLion Bazel plugin. Open the repository root directory directly in CLion using the Bazel plugin.

## Performance Notes

See [docs/dev-log.md](dev-log.md) for detailed architecture and performance analysis of finite-field arithmetic, Montgomery/Goldilocks/AVX2 kernels, and solver benchmarks.
