# slp-poly — Straight-Line Program Sparse Polynomial Interpolator

`slp-poly` converts a **straight-line program (SLP)** into its explicit sparse multivariate polynomial representation over a finite field.

## What Is an SLP and Why Interpolate It?

A **straight-line program** is a sequence of arithmetic assignments (`+`, `-`, `*`, powers, and matrix determinants `det(...)`) built from constants, input variables, and previously computed intermediate variables—for example:

```maple
a := x^2;
b := a + x;
result := a*x^2 + b*x + 1;
```

SLPs can compactly represent polynomials that have huge intermediate sub-expressions (such as symbolic determinants of polynomial matrices). Naively expanding an SLP symbolically often causes an exponential intermediate expression blow-up, even when the final simplified polynomial is comparatively sparse.

`slp-poly` avoids intermediate blow-up by:
1. Compiling the input SLP into compact bytecode that evaluates the black-box function rapidly at numeric points.
2. Recovering the sparse multivariate polynomial via randomized black-box interpolation (univariate Newton interpolation + recursive multivariate Vandermonde system solving).
3. Verifying intermediate and final polynomials against the black-box SLP at random points.

Its runtime scales with the **number of non-zero terms in the final polynomial** rather than the size of intermediate symbolic expansions.

### Key Features

- **Fast finite-field backends**: 31/30-bit AVX2-accelerated NTT primes (`P31`, `P30`), specialized 64-bit Goldilocks prime (`GOLDILOCKS64`, $2^{64} - 2^{32} + 1$), standard 32/64-bit primes (`A32`, `A64`), multi-prime/CRT modes (`AB32`, `AB64`, `CRT32`, `CRT64`), and arbitrary user-supplied primes.
- **Adaptive Vandermonde solving**: benchmarks your machine at startup and automatically chooses the faster of the quadratic $O(n^2)$ and FFT $O(n \log^2 n)$ Vandermonde solvers (`--vand adapt`, or force `quad`/`fft`).
- **Multi-threading**: utilizes all available CPU threads by default (`-j` / `--threads`) across independent Vandermonde systems and within large individual solves.
- **Structured YAML output**: writes the recovered polynomial, timing equations, and run metadata in YAML format.

---

## Prerequisites

`slp-poly` is built with **Bazel** on Linux (x86_64 recommended for AVX2 and 64-bit optimizations) and macOS. Bazel automatically downloads and builds Boost 1.92.0, `yaml-cpp`, and other C++ dependencies on the first build—you do **not** need to install Boost manually.

Install the following host tools:

- **Bazel 9.3.2** (pinned in `.bazelversion`) — installing [Bazelisk](https://github.com/bazelbuild/bazelisk) is recommended so the exact Bazel version is fetched automatically.
- **C++17 compiler** — GCC (`g++` 11+) on Linux, or Apple Clang (via Xcode Command Line Tools) on macOS.
- **Flex** and **Bison 2.4+** (3.x recommended, for generating the SLP lexer and parser).
- **Python 3** with **PyYAML** (`yaml`) and **Mako** (`mako`) (used during `cppenum` code generation and integration tests).
- **Git** (and network access on the first build to fetch external dependencies).

### Ubuntu / Debian

```bash
sudo apt update
sudo apt install build-essential flex bison python3 python3-yaml python3-mako git
```

### macOS

1. **Install Xcode Command Line Tools** (provides Apple Clang, `flex`, `FlexLexer.h`, and `git`):

   ```bash
   xcode-select --install
   ```

2. **Install Bazelisk, GNU Bison 3.x, and Python 3 via [Homebrew](https://brew.sh/)**:

   macOS ships GNU Bison 2.3 at `/usr/bin/bison`, which is too old for the `%code` directives in `src/context/maple/Parser.yy`. Install Bison 3.x from Homebrew (the Bazel build automatically detects Homebrew's keg-only Bison at `/opt/homebrew/opt/bison/bin` and `/usr/local/opt/bison/bin`):

   ```bash
   brew install bazelisk bison python
   ```

3. **Install Python build/test dependencies (`PyYAML` and `Mako`)**:

   Create and activate a virtual environment (avoids Homebrew's PEP 668 externally-managed Python restriction):

   ```bash
   python3 -m venv ~/.venv/slp-poly
   source ~/.venv/slp-poly/bin/activate
   pip install pyyaml mako
   ```

4. **Forward `PATH` to Bazel actions and tests**:

   Bazel runs actions and tests with a sanitized `PATH` (`/bin:/usr/bin:/usr/local/bin`), which otherwise misses your activated Python virtual environment (or Homebrew `python3`). Pass `--action_env=PATH` (and `--test_env=PATH` for `bazel test`):

   ```bash
   bazel build --action_env=PATH -c opt //:slp-poly
   bazel test --action_env=PATH --test_env=PATH //...
   ```

   Or persist both for your user in `~/.bazelrc`:

   ```bash
   cat >> ~/.bazelrc <<'EOF'
   build --action_env=PATH
   test --test_env=PATH
   EOF
   ```

---

## Build

Clone the repository and build an optimized release binary:

```bash
git clone https://github.com/cherba29/slp-poly.git
cd slp-poly

# Optimized release build (recommended)
bazel build -c opt //:slp-poly
```

For maximum performance on your local CPU (`-O3 -march=native`):

```bash
bazel build --config=native //:slp-poly
```

The compiled executable is placed at `bazel-bin/slp-poly`.

---

## Quick Start

### 1. Interpolate an Example SLP

Run on the small included example (`src/try_out/csci6335-simple.slp`):

```bash
./bazel-bin/slp-poly \
  --interpolate src/try_out/csci6335-simple.slp \
  --field P31 \
  --output-file simple.yaml \
  -w
```

Run on the larger 3-variable determinant example (`src/try_out/csci6335-example.slp`) with detailed progress logs and bytecode assembly output:

```bash
./bazel-bin/slp-poly \
  --level APPLICATION=inf1 \
  --interpolate src/try_out/csci6335-example.slp \
  --field GOLDILOCKS64 \
  --output-file example.yaml \
  --asmfile example.asm \
  -w
```

### 2. Useful CLI Options

View general options or interpolation-specific options:

```bash
./bazel-bin/slp-poly --help
./bazel-bin/slp-poly -t --help
```

Common interpolation flags:

| Flag | Description |
| --- | --- |
| `-t, --interpolate <file>` | Input `.slp` file to interpolate |
| `-o, --output-file <file>` | Output YAML file (prints to stdout if omitted) |
| `-w, --overwrite` | Overwrite output file if it already exists |
| `-f, --field <name>` | Finite field: `P31`, `P30` (fastest 32-bit AVX2), `GOLDILOCKS64` (fastest 64-bit), `A32`, `A64`, `AB64`, `CRT64`, or a custom prime |
| `-j, --threads <N>` | Number of worker threads (`0` = auto-detect, default) |
| `--vand <alg>` | Vandermonde solver: `adapt` (default), `quad`, or `fft` |
| `-a, --asmfile <file>` | Save compiled bytecode instructions to a file |
| `--random-seed <N>` | Fixed RNG seed for reproducible runs |
| `-l, --level APPLICATION=inf1` | Control per-module log verbosity (`trace`, `debug`, `info`, `inf1`, `inf2`, `warning`, `error`) |

### 3. Run Standalone Benchmarks

Measure field arithmetic performance on your machine and save results to YAML:

```bash
./bazel-bin/slp-poly --benchmark -o benchmark.yaml -w
```

---

## Development

For testing, code coverage, formatting, build configurations, IDE setup, and architecture notes, see the [Developer Guide](docs/development.md).

## License

Licensed under the [Apache License, Version 2.0](LICENSE).
