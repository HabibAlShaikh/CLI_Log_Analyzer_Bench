# CLI_Log_Analyzer_Bench: Original C++ vs. Extreme C++23, Rust, and Blood

A reproducible, byte-for-byte verified 4-way systems benchmark comparing my original [CLI_Log_Analyzer](https://github.com/HabibAlShaikh/CLI_Log_Analyzer) against maximally optimized rewrites in **C++23 (Clang/LLVM)**, **Rust (LLVM)**, and **Blood (`anomalyco/blood`, LLVM)**.

Inspired by Igor Kudryk's video: [*Why Everyone Is Wrong About Blood Language*](https://youtu.be/G6-JmMAQoec?si=wX0aj6Skkx6pefdx).

---

## Key Highlights (Clean `performance` Governor Run)

> Measured on **AMD Ryzen 5 5600X (6C/12T, AVX2)** · Linux `7.3.8-arch1-1` · **`performance` governor** · `267` processes · `hyperfine 2.0.0` (`2026-12-31T13:40:38+03:00`). Full raw report in [`bench/results/clean_report.md`](bench/results/clean_report.md).

1. **Algorithms & mechanical sympathy dominate language hype:**
   - **S1 — 1M lines (92.51 MB, ~1.25% match → `/dev/null`):** `256.06 ms` (`-O0`) → **`4.16–6.72 ms`** (**38.1×–61.5× faster**, peaking at **22.22 GB/s**).
   - **S4 — 1M heavy output (`--level DEBUG`, ~51 MB written to `--out`):** `874.23 ms` (`-O0`, `333.6 ms` sys time from `std::endl`) → **`33.64–36.59 ms`** (**23.9×–26.0× faster**).
2. **Where the 3 LLVM languages genuinely converge:**
   - **S1 — 1M standard (1T):** C++23 **`16.39 ms`** vs. Rust **`16.53 ms`** (**0.14 ms apart**), Blood `19.48 ms`.
   - **S2 — 10M sustained (1T):** C++23 **`148.34 ms`** (6.23 GB/s), Rust `153.67 ms` (6.02 GB/s), Blood `184.15 ms` (5.02 GB/s).
   - **S5 — 1M unstructured (1T, breaks fast paths):** C++23 **`33.19 ms`**, Blood **`33.21 ms`**, Rust **`33.28 ms`** — a literal **0.09 ms three-way tie**.
   - **S2 — 10M sustained (12T):** Rust **`40.19 ms`** *(min `29.10 ms`, **23.01 GB/s**, CPU `277.4 ms`)*, C++23 `50.14 ms` *(min `32.84 ms`, 18.45 GB/s, CPU `300.3 ms`)*, Blood `57.32 ± 0.85 ms` *(16.13 GB/s, CPU `303.7 ms`)*.
3. **Where they genuinely differ:**
   - **S3 — 10M payload-scan stress (NO time window, 95% miss rate):** Rust's `memchr::memmem::Finder` wins cleanly (**`190.81 ms`** 1T / **`50.02 ms`** 12T, 18.49 GB/s) over C++23 (`234.82 ms` / `59.59 ms`, 15.52 GB/s) and Blood (`288.30 ms` / `71.56 ms`, 12.92 GB/s).
   - **S6 — 50k startup latency (4.62 MB, 12T):** Rust **`1.24 ms`**, Blood `1.35 ms`, C++23 `1.71 ms`.
   - **S7 — Stripped binary size:** C++23 **`50.5 KiB`** vs. Rust `362.1 KiB` vs. Blood `493.1 KiB`.
   - **S7 — 1-line edit incremental check:** `blood check` **`12.3 ms`** (**3.2× faster than `cargo check` at `39.3 ms`**, **108.8× faster than `clang++ -fsyntax-only` at `1,338.6 ms`**) · `blood test` (`MemFs`): **`111.4 ms`**.

---

## Optimizations Applied (Equal Playbook Across All 3)

| Technique | C++23 (`cpp-extreme`) | Rust (`rust-extreme`) | Blood (`blood-extreme`, zero `unsafe`) |
|---|---|---|---|
| Zero-copy I/O | `mmap` + `MADV_SEQUENTIAL` (skip `munmap` on exit) | `memmap2` + `Advice::Sequential` (`mem::forget`) | `std.sys.Fs.mmap_ro_fd` + `advise(.Sequential)` |
| Newline scan | Persistent **64-byte (2× AVX2 YMM)** bitmask loop | `memchr_iter` (AVX2) | `std.bytes.find_byte` |
| Timestamp compare | Packed `bswap64`/`bswap32` (`PackedTs19`) | Packed `from_be_bytes` (`PackedTs19`) | `std.bytes.load_u64_be` / `load_u32_be` (`PackedTs19`) |
| Level check | 4-byte `] - ` sep + fast token + inline AVX2 packedpair | 4-byte `] - ` sep + fast token + shared `memmem::Finder` | `load_u32_le` sep + fast token + `std.bytes.find` |
| Loop specialization | Template `<HasTime, HasLevel>` | Const-generic `<HAS_TIME, HAS_LEVEL>` | Dedicated specialized loops + `@overflow(wrap)` |
| Output buffering | Uninitialized `RawBuf` + 512 KiB POSIX `write()` | 512 KiB `BufOut` | 512 KiB `std.bytes.Bytes` |
| Parallelism | `std::thread` deterministic ordered chunks | `std::thread::scope` deterministic ordered chunks | `std.tasks.for_n_bounded` (`BLOOD_THREADS=12`) |

### Why `mmap` Won Our I/O A/B Test (`ab_io.cpp`, 924.9 MB)
- `mmap` (1T): **`87.1 ms`** (10.6 GB/s) vs. `pread` 512 KiB (1T): `266.8 ms` (**3.1× slower** due to kernel→user memcpy).
- `mmap` (12T): `min 27.4 ms` (33.7 GB/s) / `mean 48.2 ms`; `MADV_HUGEPAGE` showed no gain (`89.7 ms` 1T / `48.3 ms` 12T).
- Skipping explicit `munmap()` avoided VMA teardown wait on exit in C++23 and Rust (Blood keeps `map.close()` because `ReadMap` is a `linear` resource).

---

## 7-Scenario Clean Results Summary

| Scenario | Orig `-O0` | C++23 (12T) | Rust (12T) | Blood (12T) |
|---|---:|---:|---:|---:|
| **S1 · 1M Standard (92.51 MB)** | 256.06 ms | 4.54 ms (56.4×) | **4.16 ms (61.5×)** | 6.72 ms (38.1×) |
| **S2 · 10M Sustained (924.87 MB)** | — | 50.14 ms (18.45 GB/s) | **40.19 ms (23.01 GB/s)** | 57.32 ms (16.13 GB/s) |
| **S3 · 10M Payload Stress (no window)** | — | 59.59 ms (15.52 GB/s) | **50.02 ms (18.49 GB/s)** | 71.56 ms (12.92 GB/s) |
| **S4 · 1M Heavy `--out` (51 MB out)** | 874.23 ms | 34.97 ms (25.0×) | **33.64 ms (26.0×)** | 36.59 ms (23.9×) |
| **S5 · 1M Unstructured (103.19 MB)** | 262.93 ms | 6.63 ms (39.7×) | **6.03 ms (43.6×)** | 8.85 ms (29.7×) |
| **S6 · 50k Startup (4.62 MB)** | — | 1.71 ms | **1.24 ms** | 1.35 ms |
| **S7 · Stripped binary** | 34.6 KiB | **50.5 KiB** | 362.1 KiB | 493.1 KiB |
| **S7 · 1-line edit check** | — | 1,338.6 ms | 39.3 ms | **12.3 ms** |

*Full per-scenario tables including 1T, Min–Max, CPU, Sys, and Peak RSS:* [`bench/results/clean_report.md`](bench/results/clean_report.md).

---

## Parity Contract (98/98 SHA-256 Checks Passing)
Every candidate binary matches `original-cpp/src/loganalyze.cpp` **byte-for-byte** (`sha256sum`) across **both structured and unstructured** 50k-line logs, stdout and `--out`, empty files, and missing-trailing-newline edge cases — preserving:
- Strictly exclusive time window check (`from < ts < to`).
- Double `File opened successfully!` line on stdout when `--out` is passed.

---

## How to Run in a Clean Environment (Arch Linux + Sway)

```bash
# 1. Close heavy apps, OR press Ctrl + Alt + F3 to jump to a bare TTY and log in.

# 2. (Optional) Pin CPU governor to performance during the run:
echo performance | sudo tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor

# 3. Run parity + all 7 scenarios (~80 seconds):
cd /home/habib/Files/projects/CLI_Log_Analyzer_Bench
./bench/run_clean.sh

# 4. Restore powersave governor afterward:
echo powersave | sudo tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor

# 5. View the full Markdown report:
less bench/results/clean_report.md
```

---

## Build Commands

```bash
make -C original-cpp
make -C cpp-extreme
RUSTFLAGS="-C target-cpu=native" cargo build --release --manifest-path rust-extreme/Cargo.toml
cd blood-extreme && BLOOD_CPU=native blood build --opt 3 --lto thin -o blood-extreme-bin && blood test && cd ..
```

## Credits & Links
- Original C++ tool: [HabibAlShaikh/CLI_Log_Analyzer](https://github.com/HabibAlShaikh/CLI_Log_Analyzer)
- Blood language: [anomalyco/blood](https://github.com/anomalyco/blood)
- Video inspiration: [Igor Kudryk — *Why Everyone Is Wrong About Blood Language*](https://youtu.be/G6-JmMAQoec?si=wX0aj6Skkx6pefdx)
