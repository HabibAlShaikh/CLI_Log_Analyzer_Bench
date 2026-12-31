# CLI_Log_Analyzer_Bench: Original C++ vs. Extreme C++23, Rust, and Blood

A reproducible, byte-for-byte verified 4-way benchmark comparing my original [CLI_Log_Analyzer](https://github.com/HabibAlShaikh/CLI_Log_Analyzer) against maximally optimized rewrites in **C++23 (Clang/LLVM)**, **Rust (LLVM)**, and **Blood (`anomalyco/blood`, LLVM)**.

Inspired by Igor Kudryk's video: [*Why Everyone Is Wrong About Blood Language*](https://youtu.be/G6-JmMAQoec?si=wX0aj6Skkx6pefdx).

---

## TL;DR — What Actually Happened?

1. **Algorithms & mechanical sympathy dominate language hype.**  
   Going from naive `-O0` C++ (`std::getline` + `substr` + `std::endl`) to tuned `mmap` + SIMD + zero-copy slicing + buffered writes + 12 threads produced a **30×–33.6× speedup** on 1M lines (and **25×–27.8×** on output-heavy `--out` runs).
2. **All three LLVM-backed extreme versions converge tightly.**  
   - On **1M lines (92.51 MB)**: C++23 (`8.67 ms`) and Blood (`8.71 ms`) are **0.04 ms apart**, with Rust at `7.80 ms` (**all within ~0.9 ms**).
   - On **10M lines (924.87 MB)**: Rust `57.62 ms` (**16.05 GB/s**), C++23 `60.38 ms` (**15.32 GB/s**), and zero-unsafe Blood `66.39 ms` (**13.93 GB/s**).
   - Notice CPU times on 10M (12T): C++23 (`308.1 ms`) vs. Rust (`304.9 ms`) — **~1.0% apart**.
3. **Blood's real differentiator isn't magically beating LLVM — it's feedback speed and typed effects.**  
   - A 1-line incremental `blood check` ran in **12.3 ms** (**3.2× faster than `cargo check` at 39.2 ms**, **110.9× faster than `clang++ -fsyntax-only` at 1,364.3 ms**).
   - Blood ran **100% zero-unsafe** (`std.sys.Fs.mmap_ro_fd`, `std.bytes.find_byte`, `std.tasks.for_n_bounded`) with explicit typed effects (`needs { std.sys.Fs, std.sys.Stdio, std.tasks.Tasks }`) and a **zero-disk unit test** using `provide { std.sys.MemFs }`.

---

## Hardware & Toolchain

| Item | Version / Spec |
|---|---|
| CPU | AMD Ryzen 5 5600X (6 Cores / 12 Threads, AVX2) |
| OS | Linux 7.3.8-arch1-1 x86_64 (Arch Linux) |
| Original baseline compiler | `g++ (GCC) 16.2.1 20260810` |
| C++23 extreme compiler | `clang version 23.1.7` (`-std=c++23 -O3 -march=native -flto=thin`) |
| Rust extreme compiler | `rustc 1.97.1 (8bab26f4f 2026-07-14)` (`opt-level=3`, `lto="fat"`, `codegen-units=1`, `target-cpu=native`) |
| Blood extreme compiler | `blood 0.0.28 (#de7e0ab5, store vintage #b6a0044a)` (`BLOOD_CPU=native`, `--opt 3 --lto thin`) |
| Benchmark harness | `hyperfine 2.0.0` (page cache warmed, 3 warmups + 15 runs for scan; 2 warmups + 10 runs for `--out`) |

---

## Benchmark Results

All implementations passed **100% byte-for-byte `sha256sum` parity** against `original-cpp/orig-O0` on stdout **and** `--out` across 5 filter combinations plus empty-file and no-trailing-newline edge cases.

### 1. 1M Lines Scan (92.51 MB / 88.22 MiB, ~1.25% match → `/dev/null`)
Command: `--path logs_1m.log --level ERROR --from "2026-02-07 06:00:00" --to "2026-02-07 12:00:00" > /dev/null`

| Implementation | Wall Time (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | Throughput | Speedup vs. `-O0` |
|---|---:|---:|---:|---:|---:|---:|
| `orig-cpp (-O0)` | 261.70 ± 3.55 | 260.9 | 12.3 | 5.5 | 0.35 GB/s | 1.0× |
| `orig-cpp (-O3)` | 60.38 ± 2.94 | 60.1 | 12.7 | 5.5 | 1.53 GB/s | 4.3× |
| `cpp-extreme (1T)` | 21.73 ± 1.57 | 21.6 | 7.9 | 92.2 | 4.26 GB/s | 12.0× |
| `rust-extreme (1T)` | 22.52 ± 1.33 | 22.3 | 6.7 | 90.6 | 4.11 GB/s | 11.6× |
| `blood-extreme (1T)` | 25.37 ± 1.29 | 25.3 | 7.2 | 90.8 | 3.65 GB/s | 10.3× |
| `cpp-extreme (12T)` | **8.67 ± 0.48** | 32.9 | 10.7 | 93.4 | 10.67 GB/s | **30.2×** |
| `rust-extreme (12T)` | **7.80 ± 0.57** | 33.2 | 9.7 | 91.8 | 11.86 GB/s | **33.6×** |
| `blood-extreme (12T)` | **8.71 ± 0.55** | 39.8 | 9.5 | 91.2 | 10.61 GB/s | **30.0×** |

### 2. 10M Lines Scan (924.87 MB / 882.03 MiB, ~1.25% match → `/dev/null`)
Scaled up 10× to remove process startup noise and expose real sustained throughput.

| Implementation | Wall Time (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | Throughput |
|---|---:|---:|---:|---:|---:|
| `cpp-extreme (1T)` | 177.72 ± 2.97 | 177.0 | 52.0 | 886.0 | 5.20 GB/s |
| `rust-extreme (1T)` | 191.71 ± 4.33 | 190.8 | 52.9 | 884.5 | 4.82 GB/s |
| `blood-extreme (1T)` | 228.45 ± 4.06 | 227.6 | 52.3 | 884.7 | 4.05 GB/s |
| `cpp-extreme (12T)` | **60.38 ± 1.90** | 308.1 | 76.1 | 896.8 | **15.32 GB/s** |
| `rust-extreme (12T)` | **57.62 ± 2.07** | 304.9 | 76.5 | 895.1 | **16.05 GB/s** |
| `blood-extreme (12T)` | **66.39 ± 3.04** | 340.1 | 69.7 | 900.8 | **13.93 GB/s** |

### 3. 1M Lines Output-Heavy (92.51 MB, ~10% match + `--out`)
Highlights `std::endl` per-line flushing in the original vs. 512 KiB buffered writes.

| Implementation | Wall Time (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | Speedup vs. `-O0` |
|---|---:|---:|---:|---:|---:|
| `orig-cpp (-O0)` | 349.64 ± 4.07 | 348.4 | 66.5 | 5.5 | 1.0× |
| `orig-cpp (-O3)` | 163.73 ± 3.51 | 163.1 | 67.7 | 5.5 | 2.1× |
| `cpp-extreme (1T)` | 32.80 ± 1.43 | 32.6 | 12.0 | 92.7 | 10.7× |
| `rust-extreme (1T)` | 28.36 ± 1.49 | 28.2 | 10.4 | 91.3 | 12.3× |
| `blood-extreme (1T)` | 33.81 ± 1.15 | 33.7 | 9.5 | 90.9 | 10.3× |
| `cpp-extreme (12T)` | **13.36 ± 0.52** | 58.4 | 17.8 | 101.2 | **26.2×** |
| `rust-extreme (12T)` | **12.56 ± 0.73** | 50.7 | 18.4 | 99.5 | **27.8×** |
| `blood-extreme (12T)` | **13.88 ± 0.99** | 63.0 | 18.4 | 99.5 | **25.2×** |

### 4. Meta-Metrics (Developer / Agent Feedback Loop & Binary Size)

| Metric | C++23 (`clang++`) | Rust (`rustc`) | Blood (`0.0.28`) |
|---|---:|---:|---:|
| Binary size (unstripped) | 40.1 KiB | 445.2 KiB | 486.3 KiB |
| Binary size (stripped) | **34.6 KiB** | 359.9 KiB | 486.3 KiB |
| Clean release build (3 runs) | 1.758 ± 0.013 s | 2.958 ± 0.018 s | 1.927 s cold / 0.253 s store-cached* |
| Warm check (no edit, 10 runs) | 1,369 ms | 15 ms | **5 ms** |
| **1-line edit incremental check** (5 runs) | 1,364.3 ms | 39.2 ms | **12.3 ms** |
| `blood test` (`MemFs`, 1-line edit) | — | — | **111.9 ms** |

*\*With `BLOOD_OBJ_CACHE=0`, Blood's first run took `1.927 s` and subsequent runs hit its internal store cache at `0.253 s` (mean `0.814 ± 0.965 s` across 3 runs).*

---

## Key Engineering Insights

### Why Original `CLI_Log_Analyzer` Was Slow
- Compiled at `-O0` (README command: `g++ src/loganalyze.cpp -o loganalyze`).
- `std::getline` + per-line `std::string::substr` heap/string work.
- `std::endl` forced a flush syscall on **every matched line** (`66.5 ms` sys time on 1M `--out` vs. `9.5–12.0 ms` buffered 1T).

### What Tuning Actually Revealed (No Sandbagging!)
- **First C++23 draft lagged Rust (`226.6 ms` vs `189.6 ms` 1T on 10M lines):** profiling our own code caught two classic bugs:
  1. `std::vector<char>::resize()` zero-filled newly appended space before `memcpy` overwrote it (replaced with a tiny uninitialized `RawBuf`).
  2. Calling `glibc memmem` on every non-matching line lost to Rust's AVX2 packedpair `memchr::memmem::Finder`. Switching to **timestamp-first rejection**, packed `bswap64`/`bswap32` 19-byte ISO-8601 comparison, and a custom **AVX2 packedpair prefilter** dropped C++23 1T from `226.6 ms` → **`177.72 ms`** (beating Rust at 1T and tying within ~2.8 ms at 12T).
- **Blood optimization pass:** Adding `@overflow(wrap)` and `@inline(always)` on the hot scan helpers dropped Blood's 10M scan from `252.9 ms` → **`228.45 ms`** (1T) and `70.5 ms` → **`66.39 ms`** (12T) — **pure safe Blood, zero `unsafe`**.

### Honest Blood `v0.0.28` Pre-Alpha Notes
- Blood already ships **real `mmap` (`std.sys.Fs.mmap_ro_fd`)**, `std.bytes.find_byte`, `std.tasks.for_n_bounded`, and `std.sys.MemFs` testing out of the box.
- Syntax/ownership errors were remarkably readable (caught a linear `Option<Fd>` leak and a borrowed view escaping `parse_args` on the first compile).
- Pre-alpha caveat: APIs are still moving before 1.0, and release builds keep integer overflow checks on unless opted out via `@overflow(wrap)`.

---

## Parity Contract (Preserved Quirks)
Every candidate binary matches the **exact** behavior of `original-cpp/src/loganalyze.cpp` (verified by `sha256sum`):
- Timestamp range checks are **strictly exclusive** (`from < ts < to`), even though the original README describes them as inclusive.
- When `--out` is passed, `File opened successfully!` is printed **twice** to stdout (once for input, once for `--out`).
- Both empty files and files missing a trailing `\n` are handled identically.

---

## Reproduce It

```bash
# 1. Build all 4 versions
make -C original-cpp
make -C cpp-extreme
RUSTFLAGS="-C target-cpu=native" cargo build --release --manifest-path rust-extreme/Cargo.toml
cd blood-extreme && BLOOD_CPU=native blood build --opt 3 --lto thin -o blood-extreme-bin && blood test && cd ..

# 2. Verify 100% byte-for-byte parity + run full benchmark suite
./bench/run_bench.sh
```

Raw outputs live in [`bench/results/`](bench/results/).

## Credits & Links
- Original C++ tool: [HabibAlShaikh/CLI_Log_Analyzer](https://github.com/HabibAlShaikh/CLI_Log_Analyzer)
- Blood language: [anomalyco/blood](https://github.com/anomalyco/blood)
- Video inspiration: [Igor Kudryk — *Why Everyone Is Wrong About Blood Language*](https://youtu.be/G6-JmMAQoec?si=wX0aj6Skkx6pefdx)
