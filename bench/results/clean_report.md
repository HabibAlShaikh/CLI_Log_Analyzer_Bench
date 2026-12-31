# Clean Benchmark Report — CLI_Log_Analyzer_Bench

## Environment & Meta-Metrics
```text
Timestamp: 2026-12-31T13:19:57+03:00
Kernel: Linux 7.3.8-arch1-1 x86_64 GNU/Linux
CPU: AMD Ryzen 5 5600X 6-Core Processor (12 threads)
Governor: powersave | Load: 1.04 0.88 0.85 2/1402 716833 | Procs: 313
g++: g++ (GCC) 16.2.1 20260810
clang++: clang version 23.1.7
rustc: rustc 1.97.1 (8bab26f4f 2026-07-14)
blood: blood 0.0.28 (#de7e0ab5, store vintage #b6a0044a)
hyperfine: hyperfine 2.0.0

Binary Sizes:
  orig-O0         unstripped:    47088 B (  46.0 KiB)  stripped:    35464 B (  34.6 KiB)
  orig-O3         unstripped:    32968 B (  32.2 KiB)  stripped:    27408 B (  26.8 KiB)
  cpp-extreme     unstripped:    57872 B (  56.5 KiB)  stripped:    51760 B (  50.5 KiB)
  rust-extreme    unstripped:   458032 B ( 447.3 KiB)  stripped:   370824 B ( 362.1 KiB)
  blood-extreme   unstripped:   504920 B ( 493.1 KiB)  stripped:   504920 B ( 493.1 KiB)

1-Line Edit Incremental Checks (5 timed runs after 1 warmup):
  cpp-extreme (clang++ -fsyntax-only)   1403.3 ms (min 1380.1, max 1428.5)
  rust-extreme (cargo check)             99.2 ms (min   93.7, max  110.0)
  blood-extreme (blood check)            14.4 ms (min   14.0, max   15.4)
  blood-extreme (blood test MemFs)      114.6 ms (min  109.4, max  117.5)
```

## S1 — 1M Standard Scan (92.5 MB, ~1.25% match -> /dev/null)
*Input size: 92.51 MB (88.22 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `orig-cpp (-O0)` | 261.19 ± 5.80 | 256.84–275.42 | 260.4 | 13.8 | 5.6 | 0.35 | 1.00× |
| `orig-cpp (-O3)` | 61.08 ± 3.53 | 57.89–69.05 | 60.8 | 13.9 | 5.6 | 1.51 | 4.28× |
| `cpp-extreme (1T)` | 20.64 ± 1.39 | 18.40–22.44 | 20.4 | 8.6 | 92.3 | 4.48 | 12.66× |
| `rust-extreme (1T)` | 17.83 ± 0.72 | 16.37–19.46 | 17.8 | 6.2 | 90.7 | 5.19 | 14.65× |
| `blood-extreme (1T)` | 20.71 ± 1.08 | 19.05–22.90 | 20.6 | 6.8 | 90.8 | 4.47 | 12.61× |
| `cpp-extreme (12T)` | 6.12 ± 1.56 | 4.53–10.37 | 26.4 | 6.1 | 93.5 | 15.11 | 42.67× |
| `rust-extreme (12T)` | 4.24 ± 0.23 | 3.88–4.65 | 25.9 | 7.7 | 91.9 | 21.81 | 61.59× |
| `blood-extreme (12T)` | 7.95 ± 0.47 | 7.33–9.17 | 32.7 | 11.0 | 91.3 | 11.63 | 32.85× |

## S2 — 10M Sustained Throughput (924.9 MB, ~1.25% match -> /dev/null)
*Input size: 924.87 MB (882.03 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `cpp-extreme (1T)` | 153.74 ± 4.91 | 148.60–165.68 | 153.0 | 52.2 | 886.1 | 6.02 | 1.00× |
| `rust-extreme (1T)` | 158.28 ± 4.57 | 153.66–167.18 | 157.4 | 52.4 | 884.5 | 5.84 | 0.97× |
| `blood-extreme (1T)` | 189.35 ± 5.63 | 184.24–201.61 | 188.4 | 51.8 | 884.6 | 4.88 | 0.81× |
| `cpp-extreme (12T)` | 58.11 ± 1.79 | 54.47–61.34 | 296.9 | 77.1 | 896.7 | 15.92 | 2.65× |
| `rust-extreme (12T)` | 48.64 ± 10.31 | 30.91–57.57 | 292.2 | 73.1 | 895.1 | 19.01 | 3.16× |
| `blood-extreme (12T)` | 62.19 ± 4.51 | 58.75–77.40 | 302.5 | 73.9 | 901.0 | 14.87 | 2.47× |

## S3 — 10M Payload-Scan Stress (924.9 MB, --level ERROR, NO time window)
*Input size: 924.87 MB (882.03 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `cpp-extreme (1T)` | 238.87 ± 3.09 | 235.22–245.51 | 237.8 | 53.3 | 886.2 | 3.87 | 1.00× |
| `rust-extreme (1T)` | 194.37 ± 2.95 | 190.72–201.78 | 193.5 | 52.5 | 884.5 | 4.76 | 1.23× |
| `blood-extreme (1T)` | 291.05 ± 3.08 | 287.98–299.15 | 290.0 | 51.1 | 884.7 | 3.18 | 0.82× |
| `cpp-extreme (12T)` | 68.91 ± 2.13 | 66.38–73.80 | 422.2 | 86.5 | 931.2 | 13.42 | 3.47× |
| `rust-extreme (12T)` | 59.31 ± 1.79 | 56.88–62.42 | 343.4 | 102.1 | 929.5 | 15.59 | 4.03× |
| `blood-extreme (12T)` | 74.11 ± 2.90 | 71.40–81.52 | 479.1 | 90.3 | 951.9 | 12.48 | 3.22× |

## S4 — 1M Heavy Output Stress (92.5 MB, --level DEBUG ~55% match + --out)
*Input size: 92.51 MB (88.22 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `orig-cpp (-O0)` | 883.11 ± 7.32 | 873.71–893.81 | 880.4 | 336.8 | 5.6 | 0.10 | 1.00× |
| `orig-cpp (-O3)` | 673.21 ± 14.61 | 658.99–709.53 | 670.9 | 345.5 | 5.6 | 0.14 | 1.31× |
| `cpp-extreme (1T)` | 49.81 ± 3.40 | 45.73–55.20 | 49.6 | 30.6 | 92.9 | 1.86 | 17.73× |
| `rust-extreme (1T)` | 49.82 ± 3.06 | 46.08–55.75 | 49.6 | 32.0 | 91.3 | 1.86 | 17.73× |
| `blood-extreme (1T)` | 50.94 ± 1.49 | 47.83–53.09 | 50.7 | 28.8 | 90.9 | 1.82 | 17.34× |
| `cpp-extreme (12T)` | 35.87 ± 1.99 | 32.90–37.75 | 100.8 | 63.7 | 161.9 | 2.58 | 24.62× |
| `rust-extreme (12T)` | 34.89 ± 1.94 | 31.96–37.37 | 99.7 | 69.3 | 155.8 | 2.65 | 25.31× |
| `blood-extreme (12T)` | 39.38 ± 2.71 | 34.82–42.68 | 111.1 | 68.8 | 186.0 | 2.35 | 22.42× |

## S5 — 1M Unstructured Worst-Case Branching (breaks fixed-offset fast paths)
*Input size: 103.19 MB (98.41 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `orig-cpp (-O0)` | 268.75 ± 3.18 | 263.26–274.03 | 267.8 | 12.6 | 5.6 | 0.38 | 1.00× |
| `orig-cpp (-O3)` | 69.62 ± 2.75 | 67.97–78.58 | 69.3 | 14.2 | 5.6 | 1.48 | 3.86× |
| `cpp-extreme (1T)` | 35.57 ± 1.29 | 33.40–38.05 | 35.4 | 7.7 | 102.5 | 2.90 | 7.56× |
| `rust-extreme (1T)` | 35.87 ± 1.86 | 32.93–40.69 | 35.7 | 7.5 | 100.9 | 2.88 | 7.49× |
| `blood-extreme (1T)` | 35.01 ± 0.88 | 33.40–36.12 | 34.9 | 6.8 | 101.0 | 2.95 | 7.68× |
| `cpp-extreme (12T)` | 7.08 ± 0.46 | 6.50–8.03 | 44.4 | 4.9 | 103.6 | 14.57 | 37.95× |
| `rust-extreme (12T)` | 6.57 ± 0.41 | 6.08–7.56 | 46.0 | 5.7 | 101.9 | 15.71 | 40.92× |
| `blood-extreme (12T)` | 9.97 ± 0.57 | 8.98–11.20 | 54.4 | 9.3 | 101.4 | 10.35 | 26.95× |

## S6 — 50k Tiny-File Startup Latency (4.4 MiB)
*Input size: 4.62 MB (4.41 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `orig-cpp (-O3)` | 5.78 ± 0.38 | 5.15–6.64 | 5.8 | 1.8 | 5.6 | 0.80 | 1.00× |
| `cpp-extreme (1T)` | 2.90 ± 0.22 | 2.55–3.49 | 3.0 | 1.2 | 8.4 | 1.59 | 1.99× |
| `rust-extreme (1T)` | 2.19 ± 0.16 | 1.78–2.55 | 2.3 | 1.1 | 6.7 | 2.11 | 2.64× |
| `blood-extreme (1T)` | 2.68 ± 0.19 | 2.09–3.11 | 2.7 | 1.1 | 6.8 | 1.72 | 2.15× |
| `cpp-extreme (12T)` | 2.11 ± 0.14 | 1.89–2.51 | 3.4 | 1.5 | 8.5 | 2.19 | 2.74× |
| `rust-extreme (12T)` | 1.61 ± 0.13 | 1.38–1.82 | 2.7 | 1.7 | 6.9 | 2.87 | 3.59× |
| `blood-extreme (12T)` | 1.76 ± 0.17 | 1.45–2.11 | 3.7 | 2.3 | 6.7 | 2.63 | 3.29× |

