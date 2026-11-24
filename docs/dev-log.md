# Development Log

Engineering analyses, architectural notes, and performance investigations recorded at specific commits over time.

---

## 2026-11-24 — Field Arithmetic Performance Analysis (`f9a0d91`)

- **Date:** 2026-11-24
- **Commit:** [`f9a0d9191c72cb5522bba4cf3e37ce874864c8f2`](https://github.com/cherba29/slp-poly/commit/f9a0d9191c72cb5522bba4cf3e37ce874864c8f2) (`Update interpolation startup benchmarking and equation formatting.`)
- **Context Files:**
  - [`src/math/field/Field.h`](../src/math/field/Field.h)
  - [`src/math/field/Field-Impl.h`](../src/math/field/Field-Impl.h)
  - [`src/math/util/prime.h`](../src/math/util/prime.h)
  - [`src/math/field/Field_uint-Impl.h`](../src/math/field/Field_uint-Impl.h)
  - [`src/math/Base.h`](../src/math/Base.h)
- **Test Environment:** AMD Ryzen 9 3900X (Zen 2, x86-64, AVX2, BMI2/`mulx`, ADX/`adcx`/`adox`), GCC 11.4.0 (`-O2`).

### 1. Critical Bottlenecks in the Current Implementation

Inspecting GCC 11.4 `-O2` x86-64 assembly generated for `Field<uint32_t>` and `Field<uint64_t>` exposes four primary bottlenecks:

1. **64-bit multiplication calls `libgcc` software division (`__umodti3@PLT`)**
   In `src/math/field/Field-Impl.h` (`operator*`, `operator*=`, `multiply`, `sqr`), `q % Field<uint64_t>::modulus` operates on `uint128_t`. Because GCC cannot prove `high64(q) < modulus`, it does not emit hardware `divq`; instead it emits a PLT function call to `__umodti3`—even in `src/math/field/Field_uint-Impl.h` where `MOD` is a compile-time constant:
   ```asm
   mulq  %rsi
   movq  %rdx, %rsi
   movq  mod64(%rip), %rdx
   movq  %rax, %rdi
   call  __umodti3@PLT    ; software 128-bit division, clobbers caller-saved regs, breaks loop regalloc
   ```
2. **32-bit dynamic multiplication emits a 64-bit hardware `divq`**
   In `Field<uint32_t>::operator*`, `q % Field<uint32_t>::modulus` emits `imulq` + `divq` (~14–40 cycles latency, non-pipelined, fixed `RAX:RDX` register bottleneck). By contrast, `Field_uint<uint32_t, MOD>` lets GCC replace `% MOD` with magic multiplication (no `div`), explaining why `Field_uint32` mul (`7.5 ns`) already beats `Field<uint32_t>` mul (`10.7 ns`).
3. **Subtraction emits an unpredictable conditional branch (`jnb`)**
   In `Field<T>::operator-`, `operator-=`, and `subtract`:
   ```cpp
   if (left.val_ >= right.val_)
     A.val_ = left.val_ - right.val_;
   else
     A.val_ = Field<T>::modulus - (right.val_ - left.val_);
   ```
   GCC `-O2` compiles this to `sub` + `cmp` + `jnb` around loading `modulus`. On uniformly distributed field values (FFT butterflies, Vandermonde solves, polynomial evaluation), `left >= right` is taken 50% of the time—the worst case for speculative execution (~15–20 cycle misprediction penalty per miss).
4. **Addition does extra work due to `p > 2^{W-1}`**
   All 6 primes in `src/math/util/prime.h` have their MSB set (`p > 2^31` or `p > 2^63`), so `a + b` can overflow `W` bits. To avoid overflow, `Field-Impl.h` computes `modulus - left`, compares against `right`, and negates back. GCC lowers this to branchless `cmova`, but with 8 instructions (`leaq`, two `subq`s, `addq`, `cmpq`, `cmova`), a 4-cycle critical path, and extra register pressure.

**Additional correctness issues noted during review:**
- `src/math/field/Field-Impl.h` line 20: `static_cast<unsigned>(v)` truncates 64-bit `v` to 32 bits in `Field<uint64_t>::Field(sbase_type)`.
- `src/math/field/Field-Impl.h` lines 347–394: `invert()` uses signed `int32_t`/`int64_t` for Bezout coefficients `c2, d2, r2`, which can signed-overflow when `modulus > 2^{W-1}`.

---

### 2. Optimization Options by Operation

#### A. Subtraction (`a - b mod p`) — Eliminate Branch Mispredictions
Compute `d = a - b` unconditionally and conditionally add `m` (already loaded in a register):

- **Portable C++ (GCC `-O2` emits `cmovb`, 0 branches):**
  ```cpp
  const T m = modulus;
  const T d = left.val_ - right.val_;
  return (left.val_ < right.val_) ? (d + m) : d;
  ```
- **x86-64 inline assembly (4 instructions, 3-cycle latency, reuses `CF` from `sub` to avoid redundant `cmp`):**
  ```cpp
  uint64_t r = left.val_, mask;
  asm("subq %[b], %[r]\n\t"
      "sbbq %[mask], %[mask]\n\t"   // mask = (CF ? -1 : 0)
      "andq %[m], %[mask]\n\t"      // mask = (a < b) ? m : 0
      "addq %[mask], %[r]"
      : [r] "+&r"(r), [mask] "=&r"(mask)
      : [b] "rm"(right.val_), [m] "rm"(modulus)
      : "cc");
  ```
  Alternatively, `sub` + `lea (r, m)` + `cmovc` achieves 3–4 instructions and 2-cycle latency when `m` is in a register.

#### B. Addition (`a + b mod p`) — Carry-Flag Reduction or 31/63-bit Primes
- **Option B1 — Full 64-bit primes (`p < 2^64`) via x86 carry-flag inline assembly:**
  For any $0 \le a, b < m < 2^{64}$, `t = a - m` wraps unsigned to $2^{64} + a - m$; then `addq b, t` sets `CF = 1` iff $a + b \ge m$ (leaving `t = a + b - m`), and `CF = 0` iff $a + b < m$ (so `t + m = a + b` mod $2^{64}$):
  ```cpp
  uint64_t r = left.val_, tmp;
  asm("subq %[m], %[r]\n\t"          // r = a - m (mod 2^64)
      "addq %[b], %[r]\n\t"          // r = a + b - m; CF=1 iff a+b >= m
      "lea (%[r], %[m]), %[tmp]\n\t" // tmp = a + b (mod 2^64)
      "cmovnc %[tmp], %[r]"          // if a+b < m, pick a+b
      : [r] "+&r"(r), [tmp] "=&r"(tmp)
      : [b] "r"(right.val_), [m] "r"(modulus)
      : "cc");
  ```
  Reduces `add64` from 8 instructions to 4 instructions, 3-cycle latency, 0 branches, for any 64-bit prime.
- **Option B2 — 32-bit `add` on x86-64:**
  Widen to 64-bit (`uint64_t s = uint64_t(a) + b; uint64_t d = s - m; return (s >= m) ? d : s;`)—no overflow possible, 3–4 instructions, portable branchless `cmov`.
- **Option B3 — 31-bit / 63-bit (or 30-bit / 62-bit) primes (`p < 2^{W-1}` or `p < 2^{W-2}`):**
  Sacrificing 1–2 bits eliminates addition overflow in portable C++, removes the carry-out check in Montgomery reduction, enables lazy reduction (`[0, 2p)` / `[0, 4p)`) inside FFT butterflies, and simplifies AVX2 comparisons (`vpcmpgtd`).

#### C. Multiplication (`a * b mod p`) — Highest-Impact Optimization (3×–6× Speedup)

| Technique | Prime Restriction | Works for Dynamic `Field<T>`? | Approx. 64-bit Cost (Zen 2) | Representation Change? | Best Use Case |
|---|---|---|---|---|---|
| **Current (`uint128_t % m`)** | None | Yes | ~40–80 cyc (`__umodti3` call) | No | Baseline (avoid) |
| **Inline asm `mulq` + `divq`** | None | Yes | ~20–35 cyc, non-pipelined | No | Minimal drop-in fix for `__umodti3` |
| **Montgomery (`REDC`)** | Odd `p` (all primes > 2) | Yes (precompute `inv_p`, `R²` in `setPrime`) | **~10–12 cyc lat, ~2–3 cyc/op throughput** | Yes (`x·R mod p`) | **Best overall** for FFT, Vandermonde, SLP eval |
| **Möller–Granlund Barrett** | None | Yes (precompute 64-bit `v` in `setPrime`) | **~10–13 cyc lat, ~2–3 cyc/op throughput** | **No** (stays `[0, p)`) | Best drop-in if standard representation must stay |
| **Shoup's Multiply** | Fixed multiplier `w` | Yes (`w_pre = floor(w·2^W/p)`) | **~6–7 cyc lat, ~1.5 cyc/op** | No | **Best for FFT twiddles (`primRoots`) & scalar×vector** |
| **Special Prime (Goldilocks $2^{64}-2^{32}+1$)** | Fixed `p` (order 32 FFT) | No (specialized class) | **~5–7 cyc lat, ~1–2 cyc/op** (0 extra muls) | No | Fastest possible 64-bit NTT/FFT field |
| **Double/FMA Barrett** | $p < 2^{50}$ | Yes | **~6–8 cyc lat, 4-wide AVX2** | No | High-throughput AVX2 if 50-bit primes suffice |

Key tradeoffs among the top multiplication approaches:
1. **Montgomery multiplication (`REDC`)**: Stores `val_ = (x * R) mod p` ($R = 2^{32}$ or $2^{64}$). `+`, `-`, `==`, `!=`, and `0` are unchanged; only boundary conversions (`setTo`, constructors, `toString`, `isPositive`, `is<1>`) convert. Precomputes `inv_p = -p^{-1} mod 2^W` and `r2 = R^2 mod p` once in `setPrime()`. Uses 3 hardware multiplies, 0 divisions, 0 branches, and pipelines cleanly with `mulx` (`-mbmi2 -madx`). With `p < 2^{63}` (or `p < 2^{62}`), intermediate sums never overflow 128 bits.
2. **Möller–Granlund Barrett reduction**: Keeps standard `[0, p)` representation with zero API changes. For 32-bit, precompute `mu = floor(2^64 / p)` once in `setPrime()` (2 multiplies, 0 divisions, 0 branches). For 64-bit, precompute normalized `d = p << clz(p)` and 64-bit reciprocal `v = floor((2^128 - 1) / d) - 2^64` once in `setPrime()` (2 `mulq`s + adds + branchless adjustment).
3. **Shoup's multiplication**: Ideal for precomputed FFT twiddles (`primRoots` / `primRootInvs`) and scalar-vector multiplies; storing `(w, floor(w * 2^W / p))` reduces each multiply to 2 multiplies + 1 conditional subtract.
4. **Goldilocks prime ($p = 2^{64} - 2^{32} + 1 = \text{0xFFFFFFFF00000001}$)**: Full 64-bit prime with Fourier order 32 ($2^{64} \equiv 2^{32} - 1 \pmod p$, $2^{96} \equiv -1 \pmod p$). Reduces a 128-bit product using only shifts, adds, and subtracts.

#### D. Inversion & Division (`invert()`, `operator/`)
- **Batch inversion (Montgomery's trick)**: In `FFTSolver` (dividing $n$ outputs by $\alpha_i$) and `QuadSolver`, inverting $n$ elements takes 1 `invert()` + $3(n-1)$ multiplications instead of $n$ inversions (10×–30× faster).
- **Binary Extended GCD / Pornin's `divsteps` / Lehmer GCD**: Replaces `c / d` and `c % d` hardware divisions in `invert()` with `tzcnt`, shifts, and branchless `cmov` (2×–4× faster) while avoiding signed-overflow hazards.

---

### 3. Caching, Speculation, Compiler Codegen & SIMD

1. **Strict-aliasing reloads of `Field<T>::modulus`**:
   `Field<T>::modulus` is a non-const static `ubase_type`, the same type as `Field<T>::val_`. Any write through `Field<T>* dest` can legally alias `Field<T>::modulus`, forcing GCC to reload `modulus` from L1 on every loop iteration.
   - **Fixes**: Add `__restrict__` bulk array kernels (`add`, `sub`, `mul`, `fma`) that hoist `modulus` and precomputed Barrett/Montgomery constants into local `const` registers, and group read-only modulus parameters into a single `alignas(64)` cache-line-aligned struct.
2. **`__forceinline` in `src/math/Base.h`**:
   Currently `#define __forceinline __inline__` (hint only). Changing to `__attribute__((always_inline)) inline` ensures hot operators stay inlined.
3. **Compiler / Bazel build flags**:
   Default Bazel builds run in `fastbuild` unless `-c opt` is passed, and baseline x86-64 codegen omits `mulx`, `adcx`, `adox`, and `AVX2`. An opt configuration with `-O3 -march=native` (or `-mavx2 -mbmi2 -madx`) unlocks 3-operand `mulx` and AVX2.
4. **AVX2 SIMD vectorization**:
   With branchless `+`/`-` and division-free Montgomery/Barrett `*`:
   - **32-bit fields** process **8 additions/subtractions** per 3 AVX2 instructions (`vpaddd`, `vpsubd`, `vpminud`) and **4 multiplications** in parallel via `vpmuludq` (`32×32 → 64`).
   - **64-bit fields** can vectorize `+`/`-` 4-wide, but AVX2 lacks `64×64 → 128` multiply (requiring AVX-512 IFMA `vpmadd52` with 52-bit primes, or scalar `mulx`).

---

### 4. Tradeoffs: 32-bit vs. 64-bit vs. 2×32-bit (`Field_uint2x`)

Measured baseline on AMD Ryzen 9 3900X at commit `f9a0d91`:

| Metric | `Field<uint32_t>` (Dynamic32) | `Field_uint32` (A32) | `Field_uint2x32` (AB32, 2×32b) | `Field<uint64_t>` (Dynamic64) | `Field_uint64` (A64) |
|---|---:|---:|---:|---:|---:|
| Element size | **4 B** | **4 B** | 8 B | 8 B | 8 B |
| Fourier order | 30 | 30 | 28 | **59** | **59** |
| `add` | 8.0 ns | 8.1 ns | 13.0 ns | 6.7 ns | 6.5 ns |
| `sub` | 5.5 ns | 5.7 ns | 11.4 ns | 5.6 ns | 5.6 ns |
| `mul` | 10.7 ns | 7.5 ns | 10.6 ns | 14.5 ns (`__umodti3`) | 14.2 ns (`__umodti3`) |
| `inv` | 134 ns | 134 ns | 417 ns | 272 ns | 276 ns |
| `VandQuadSetup` | 7.25 ns·n² | 6.42 ns·n² | 10.8 ns·n² | 9.97 ns·n² | 9.48 ns·n² |

#### Conclusions
- **Single 64-bit prime vs. Two 32-bit primes (`Field_uint2x<uint32_t>`):**
  - Identical 8-byte memory footprint and cache density.
  - Even before optimizing 64-bit multiplication, `A64` already beats `AB32` on `add` (2×), `sub` (2×), `inv`/`div` (1.5×), and `VandQuadSetup`, trailing only slightly on `mul` due to `__umodti3`.
  - After replacing `__umodti3` with Montgomery/Barrett (or Goldilocks $2^{64}-2^{32}+1$), a single 64-bit prime will beat `2×32-bit` scalar by ~1.5×–3× across every operation, while providing higher Fourier order (57–59 vs. 27–28), zero CRT/Garner reconstruction cost, and no non-zero zero-divisors.
- **Single 32-bit prime vs. Single 64-bit prime (when 31–32 bits suffice):**
  - **Scalar ALU:** Only modestly faster (~1× on `+`/`-`, ~1.2×–1.4× on `*`, ~2× on `invert()`).
  - **Cache & memory bandwidth:** **2× advantage** (`4 B` vs `8 B`), halving cache misses and memory bandwidth on large FFT/Vandermonde tables.
  - **AVX2 SIMD:** **3×–6× advantage** on AVX2 CPUs via 8-wide `+`/`-` and 4-wide `vpmuludq` multiplication.
- **Summary guideline:** Prefer **1×64-bit** whenever >32-bit accuracy is needed (strongly favored over `2×32-bit`); prefer **1×32-bit** (ideally 30–31-bit NTT primes) when 30–31 bits suffice, especially for memory-bound or AVX2-vectorized workloads.

---

### 5. Recommended Prioritized Implementation Roadmap

1. **Immediate / Highest ROI (drop-in, no API change):**
   - Replace `uint128_t % modulus` in `Field<uint64_t>` and `Field_uint<uint64_t, MOD>` with **Möller–Granlund Barrett** (or **Montgomery `REDC`**) and 32-bit `Field<uint32_t>` with 64-bit Barrett/Montgomery.
   - Make `sub` / `operator-` / `operator-=` **branchless** and replace `add`'s 8-instruction sequence with the **4-instruction carry-flag inline asm** (or 64-bit widen for 32-bit).
   - Fix `__forceinline` in `src/math/Base.h` and the `static_cast<unsigned>(v)` / signed `invert()` issues in `src/math/field/Field-Impl.h`.
2. **Medium Effort / Large Application Speedup:**
   - Adopt **Montgomery representation** (or **Shoup precomputed twiddles** for `primRoots`/`primRootInvs`) in `FFTSolver` and `QuadSolver`, plus **batch inversion**.
   - Add `alignas(64)` modulus parameter structs and `__restrict__` bulk array kernels (`add`, `sub`, `mul`) so the compiler hoists modulus constants out of loops.
3. **High Effort / Peak Hardware Throughput:**
   - Add a specialized **64-bit Goldilocks field** ($p = 2^{64} - 2^{32} + 1$) for multiplication-free 64-bit reduction.
   - Add **AVX2 vectorized** bulk/butterfly kernels for **31-bit/30-bit 32-bit primes** (`vpaddd`/`vpsubd`/`vpminud` + `vpmuludq` Montgomery).
