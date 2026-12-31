# Clean Benchmark Report — CLI_Log_Analyzer_Bench

## Environment & Meta-Metrics
```text
Timestamp: 2026-12-31T13:40:38+03:00
Kernel: Linux 7.3.8-arch1-1 x86_64 GNU/Linux
CPU: AMD Ryzen 5 5600X 6-Core Processor (12 threads)
Governor: performance | Load: 0.78 0.76 0.87 1/443 744288 | Procs: 267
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
  cpp-extreme (clang++ -fsyntax-only)   1338.6 ms (min 1334.2, max 1344.3)
  rust-extreme (cargo check)             39.3 ms (min   39.1, max   39.6)
  blood-extreme (blood check)            12.3 ms (min   11.9, max   12.5)
  blood-extreme (blood test MemFs)      111.4 ms (min  104.4, max  114.3)
```

## S1 — 1M Standard Scan (92.5 MB, ~1.25% match -> /dev/null)
*Input size: 92.51 MB (88.22 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `orig-cpp (-O0)` | 256.06 ± 2.14 | 254.50–263.35 | 255.3 | 11.6 | 5.5 | 0.36 | 1.00× |
| `orig-cpp (-O3)` | 56.59 ± 0.86 | 55.84–59.49 | 56.3 | 11.1 | 5.4 | 1.63 | 4.53× |
| `cpp-extreme (1T)` | 16.39 ± 0.33 | 16.06–17.21 | 16.3 | 5.7 | 92.4 | 5.64 | 15.62× |
| `rust-extreme (1T)` | 16.53 ± 0.30 | 16.10–17.31 | 16.5 | 6.1 | 90.7 | 5.60 | 15.49× |
| `blood-extreme (1T)` | 19.48 ± 0.23 | 19.13–19.75 | 19.4 | 6.5 | 90.8 | 4.75 | 13.15× |
| `cpp-extreme (12T)` | 4.54 ± 0.26 | 4.24–5.18 | 24.8 | 6.5 | 93.4 | 20.36 | 56.36× |
| `rust-extreme (12T)` | 4.16 ± 0.46 | 3.69–5.03 | 25.3 | 5.4 | 91.9 | 22.22 | 61.51× |
| `blood-extreme (12T)` | 6.72 ± 0.27 | 6.34–7.27 | 29.0 | 9.3 | 91.1 | 13.76 | 38.08× |

## S2 — 10M Sustained Throughput (924.9 MB, ~1.25% match -> /dev/null)
*Input size: 924.87 MB (882.03 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `cpp-extreme (1T)` | 148.34 ± 0.46 | 147.63–149.34 | 147.8 | 50.8 | 886.2 | 6.23 | 1.00× |
| `rust-extreme (1T)` | 153.67 ± 0.61 | 152.61–154.64 | 153.1 | 51.2 | 884.6 | 6.02 | 0.97× |
| `blood-extreme (1T)` | 184.15 ± 0.61 | 182.62–184.87 | 183.5 | 49.1 | 884.5 | 5.02 | 0.81× |
| `cpp-extreme (12T)` | 50.14 ± 11.07 | 32.84–64.81 | 300.3 | 70.9 | 896.7 | 18.45 | 2.96× |
| `rust-extreme (12T)` | 40.19 ± 12.61 | 29.10–57.48 | 277.4 | 60.1 | 895.1 | 23.01 | 3.69× |
| `blood-extreme (12T)` | 57.32 ± 0.85 | 56.14–59.00 | 303.7 | 70.8 | 900.8 | 16.13 | 2.59× |

## S3 — 10M Payload-Scan Stress (924.9 MB, --level ERROR, NO time window)
*Input size: 924.87 MB (882.03 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `cpp-extreme (1T)` | 234.82 ± 0.66 | 233.79–235.61 | 234.1 | 52.1 | 886.2 | 3.94 | 1.00× |
| `rust-extreme (1T)` | 190.81 ± 0.43 | 190.04–191.58 | 190.2 | 49.9 | 884.5 | 4.85 | 1.23× |
| `blood-extreme (1T)` | 288.30 ± 1.04 | 286.48–289.96 | 287.4 | 48.2 | 884.6 | 3.21 | 0.81× |
| `cpp-extreme (12T)` | 59.59 ± 8.80 | 38.85–68.83 | 417.8 | 82.0 | 930.9 | 15.52 | 3.94× |
| `rust-extreme (12T)` | 50.02 ± 12.88 | 32.96–66.17 | 342.8 | 91.5 | 929.2 | 18.49 | 4.69× |
| `blood-extreme (12T)` | 71.56 ± 4.75 | 64.75–77.97 | 451.3 | 88.0 | 951.6 | 12.92 | 3.28× |

## S4 — 1M Heavy Output Stress (92.5 MB, --level DEBUG ~55% match + --out)
*Input size: 92.51 MB (88.22 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `orig-cpp (-O0)` | 874.23 ± 15.08 | 857.31–898.03 | 872.0 | 333.6 | 5.5 | 0.11 | 1.00× |
| `orig-cpp (-O3)` | 654.21 ± 8.96 | 645.84–672.98 | 652.4 | 327.3 | 5.5 | 0.14 | 1.34× |
| `cpp-extreme (1T)` | 44.76 ± 1.13 | 43.24–47.27 | 44.6 | 28.6 | 92.9 | 2.07 | 19.53× |
| `rust-extreme (1T)` | 42.63 ± 0.61 | 41.44–43.37 | 42.4 | 28.3 | 91.3 | 2.17 | 20.51× |
| `blood-extreme (1T)` | 46.95 ± 1.18 | 45.37–48.78 | 46.7 | 25.7 | 90.8 | 1.97 | 18.62× |
| `cpp-extreme (12T)` | 34.97 ± 1.79 | 32.88–37.71 | 107.9 | 66.6 | 163.0 | 2.65 | 25.00× |
| `rust-extreme (12T)` | 33.64 ± 1.67 | 31.91–36.22 | 105.0 | 70.1 | 156.9 | 2.75 | 25.99× |
| `blood-extreme (12T)` | 36.59 ± 2.22 | 33.95–40.37 | 117.1 | 73.0 | 187.9 | 2.53 | 23.89× |

## S5 — 1M Unstructured Worst-Case Branching (breaks fixed-offset fast paths)
*Input size: 103.19 MB (98.41 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `orig-cpp (-O0)` | 262.93 ± 1.81 | 260.76–266.60 | 261.6 | 13.4 | 5.5 | 0.39 | 1.00× |
| `orig-cpp (-O3)` | 66.97 ± 1.01 | 66.07–69.79 | 66.4 | 11.0 | 5.5 | 1.54 | 3.93× |
| `cpp-extreme (1T)` | 33.19 ± 0.74 | 32.12–34.91 | 33.0 | 6.9 | 102.6 | 3.11 | 7.92× |
| `rust-extreme (1T)` | 33.28 ± 0.60 | 32.61–34.83 | 33.1 | 7.2 | 100.9 | 3.10 | 7.90× |
| `blood-extreme (1T)` | 33.21 ± 0.46 | 32.47–33.95 | 33.1 | 6.5 | 101.0 | 3.11 | 7.92× |
| `cpp-extreme (12T)` | 6.63 ± 0.45 | 5.75–7.28 | 41.0 | 5.6 | 103.5 | 15.58 | 39.69× |
| `rust-extreme (12T)` | 6.03 ± 0.56 | 5.45–6.95 | 42.9 | 5.1 | 101.9 | 17.11 | 43.60× |
| `blood-extreme (12T)` | 8.85 ± 0.32 | 8.51–9.80 | 48.8 | 9.8 | 101.4 | 11.67 | 29.72× |

## S6 — 50k Tiny-File Startup Latency (4.4 MiB)
*Input size: 4.62 MB (4.41 MiB)*

| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |
|:---|---:|---:|---:|---:|---:|---:|---:|
| `orig-cpp (-O3)` | 4.92 ± 0.18 | 4.60–5.35 | 5.0 | 1.2 | 5.6 | 0.94 | 1.00× |
| `cpp-extreme (1T)` | 2.37 ± 0.14 | 2.15–2.60 | 2.5 | 1.0 | 8.5 | 1.95 | 2.07× |
| `rust-extreme (1T)` | 1.87 ± 0.12 | 1.63–2.13 | 1.9 | 0.9 | 6.6 | 2.47 | 2.63× |
| `blood-extreme (1T)` | 2.27 ± 0.12 | 2.03–2.50 | 2.4 | 1.1 | 6.8 | 2.03 | 2.16× |
| `cpp-extreme (12T)` | 1.71 ± 0.11 | 1.50–1.90 | 2.9 | 0.9 | 8.6 | 2.70 | 2.87× |
| `rust-extreme (12T)` | 1.24 ± 0.08 | 1.08–1.44 | 2.2 | 1.2 | 6.9 | 3.74 | 3.97× |
| `blood-extreme (12T)` | 1.35 ± 0.11 | 1.23–1.70 | 3.0 | 1.3 | 6.7 | 3.43 | 3.65× |

