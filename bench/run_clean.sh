#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DATA_DIR="${DATA_DIR:-/tmp/log_bench}"
RES_DIR="$REPO_ROOT/bench/results"
mkdir -p "$DATA_DIR" "$RES_DIR"

BLOOD_BIN="${BLOOD_BIN:-$HOME/.blood/bin/blood}"
if ! command -v hyperfine >/dev/null 2>&1; then
  export PATH="$HOME/.cargo/bin:$PATH"
fi

ORIG0="$REPO_ROOT/original-cpp/orig-O0"
ORIG3="$REPO_ROOT/original-cpp/orig-O3"
CPP="$REPO_ROOT/cpp-extreme/build/loganalyze-cpp"
RUST="$REPO_ROOT/rust-extreme/target/release/loganalyze-rust"
BLOOD="$REPO_ROOT/blood-extreme/blood-extreme-bin"

LOG_S="$DATA_DIR/logs_small.log"
LOG_US="$DATA_DIR/logs_unstructured_small.log"
LOG_1M="$DATA_DIR/logs_1m.log"
LOG_10M="$DATA_DIR/logs_10m.log"
LOG_U1M="$DATA_DIR/logs_unstructured_1m.log"

echo "=== Environment Audit ==="
GOV="$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null || echo unknown)"
LOAD_LINE="$(cat /proc/loadavg)"
LOAD1="$(awk '{print $1}' <<< "$LOAD_LINE")"
PROC_COUNT="$(ps -e --no-headers | wc -l | tr -d ' ')"
echo "  Timestamp : $(date -Iseconds)"
echo "  Kernel    : $(uname -srmo)"
echo "  CPU       : $(lscpu | awk -F: '/Model name/ {gsub(/^ +/,"",$2); print $2; exit}') ($(nproc) threads)"
echo "  Governor  : $GOV"
echo "  Load Avg  : $LOAD_LINE"
echo "  Processes : $PROC_COUNT"

awk -v l="$LOAD1" 'BEGIN{exit !(l > 0.5)}' && \
  echo "  [WARN] 1-min load average ($LOAD1) > 0.5 — close background apps or use a TTY for cleanest results." || true
[[ "$GOV" == "powersave" ]] && \
  echo "  [INFO] CPU governor is 'powersave'. For minimal jitter, optionally switch to 'performance' before running." || true

echo ""
echo "=== Ensure All Datasets Exist ==="
MISSING=()
[[ -f "$LOG_S" ]]   || MISSING+=("small")
[[ -f "$LOG_US" ]]  || MISSING+=("unstructured_small")
[[ -f "$LOG_1M" ]]  || MISSING+=("1m")
[[ -f "$LOG_10M" ]] || MISSING+=("10m")
[[ -f "$LOG_U1M" ]] || MISSING+=("unstructured_1m")
if [[ ${#MISSING[@]} -gt 0 ]]; then
  python3 "$REPO_ROOT/bench/gen_logs.py" "$DATA_DIR" "${MISSING[@]}"
fi

echo ""
echo "=== Verify 100% Byte-for-Byte Parity (Structured + Unstructured) ==="
"$REPO_ROOT/bench/verify_parity.sh"

echo ""
echo "=== Warm OS Page Cache ==="
cat "$LOG_S" "$LOG_1M" "$LOG_10M" "$LOG_U1M" > /dev/null

ARGS_WIN='--level ERROR --from "2026-02-07 06:00:00" --to "2026-02-07 12:00:00"'
OUT_TMP="$DATA_DIR/clean_out.tmp"

echo ""
echo "=== S1: 1M Standard Scan (92.5 MB, ~1.25% match -> /dev/null) ==="
hyperfine --warmup 3 --runs 15 --shell=bash \
  --export-json "$RES_DIR/s1_1m_scan.json" \
  -n "orig-cpp (-O0)"      "$ORIG0 --path $LOG_1M $ARGS_WIN > /dev/null" \
  -n "orig-cpp (-O3)"      "$ORIG3 --path $LOG_1M $ARGS_WIN > /dev/null" \
  -n "cpp-extreme (1T)"    "$CPP --path $LOG_1M $ARGS_WIN --threads 1 > /dev/null" \
  -n "rust-extreme (1T)"   "$RUST --path $LOG_1M $ARGS_WIN --threads 1 > /dev/null" \
  -n "blood-extreme (1T)"  "$BLOOD --path $LOG_1M $ARGS_WIN --threads 1 > /dev/null" \
  -n "cpp-extreme (12T)"   "$CPP --path $LOG_1M $ARGS_WIN --threads 12 > /dev/null" \
  -n "rust-extreme (12T)"  "$RUST --path $LOG_1M $ARGS_WIN --threads 12 > /dev/null" \
  -n "blood-extreme (12T)" "BLOOD_THREADS=12 $BLOOD --path $LOG_1M $ARGS_WIN --threads 12 > /dev/null"

echo ""
echo "=== S2: 10M Sustained Throughput (924.9 MB, ~1.25% match -> /dev/null) ==="
hyperfine --warmup 3 --runs 15 --shell=bash \
  --export-json "$RES_DIR/s2_10m_scan.json" \
  -n "cpp-extreme (1T)"    "$CPP --path $LOG_10M $ARGS_WIN --threads 1 > /dev/null" \
  -n "rust-extreme (1T)"   "$RUST --path $LOG_10M $ARGS_WIN --threads 1 > /dev/null" \
  -n "blood-extreme (1T)"  "$BLOOD --path $LOG_10M $ARGS_WIN --threads 1 > /dev/null" \
  -n "cpp-extreme (12T)"   "$CPP --path $LOG_10M $ARGS_WIN --threads 12 > /dev/null" \
  -n "rust-extreme (12T)"  "$RUST --path $LOG_10M $ARGS_WIN --threads 12 > /dev/null" \
  -n "blood-extreme (12T)" "BLOOD_THREADS=12 $BLOOD --path $LOG_10M $ARGS_WIN --threads 12 > /dev/null"

echo ""
echo "=== S3: 10M Payload-Scan Stress (924.9 MB, --level ERROR, NO time window) ==="
hyperfine --warmup 3 --runs 15 --shell=bash \
  --export-json "$RES_DIR/s3_10m_payload.json" \
  -n "cpp-extreme (1T)"    "$CPP --path $LOG_10M --level ERROR --threads 1 > /dev/null" \
  -n "rust-extreme (1T)"   "$RUST --path $LOG_10M --level ERROR --threads 1 > /dev/null" \
  -n "blood-extreme (1T)"  "$BLOOD --path $LOG_10M --level ERROR --threads 1 > /dev/null" \
  -n "cpp-extreme (12T)"   "$CPP --path $LOG_10M --level ERROR --threads 12 > /dev/null" \
  -n "rust-extreme (12T)"  "$RUST --path $LOG_10M --level ERROR --threads 12 > /dev/null" \
  -n "blood-extreme (12T)" "BLOOD_THREADS=12 $BLOOD --path $LOG_10M --level ERROR --threads 12 > /dev/null"

echo ""
echo "=== S4: 1M Heavy Output Stress (92.5 MB, --level DEBUG ~55% match + --out) ==="
hyperfine --warmup 2 --runs 10 --shell=bash \
  --export-json "$RES_DIR/s4_1m_heavy_out.json" \
  -n "orig-cpp (-O0)"      "$ORIG0 --path $LOG_1M --level DEBUG --out $OUT_TMP > /dev/null" \
  -n "orig-cpp (-O3)"      "$ORIG3 --path $LOG_1M --level DEBUG --out $OUT_TMP > /dev/null" \
  -n "cpp-extreme (1T)"    "$CPP --path $LOG_1M --level DEBUG --out $OUT_TMP --threads 1 > /dev/null" \
  -n "rust-extreme (1T)"   "$RUST --path $LOG_1M --level DEBUG --out $OUT_TMP --threads 1 > /dev/null" \
  -n "blood-extreme (1T)"  "$BLOOD --path $LOG_1M --level DEBUG --out $OUT_TMP --threads 1 > /dev/null" \
  -n "cpp-extreme (12T)"   "$CPP --path $LOG_1M --level DEBUG --out $OUT_TMP --threads 12 > /dev/null" \
  -n "rust-extreme (12T)"  "$RUST --path $LOG_1M --level DEBUG --out $OUT_TMP --threads 12 > /dev/null" \
  -n "blood-extreme (12T)" "BLOOD_THREADS=12 $BLOOD --path $LOG_1M --level DEBUG --out $OUT_TMP --threads 12 > /dev/null"
rm -f "$OUT_TMP"

echo ""
echo "=== S5: 1M Unstructured Worst-Case Branching (~98.4 MiB, breaks fast path) ==="
hyperfine --warmup 3 --runs 15 --shell=bash \
  --export-json "$RES_DIR/s5_1m_unstruct.json" \
  -n "orig-cpp (-O0)"      "$ORIG0 --path $LOG_U1M $ARGS_WIN > /dev/null" \
  -n "orig-cpp (-O3)"      "$ORIG3 --path $LOG_U1M $ARGS_WIN > /dev/null" \
  -n "cpp-extreme (1T)"    "$CPP --path $LOG_U1M $ARGS_WIN --threads 1 > /dev/null" \
  -n "rust-extreme (1T)"   "$RUST --path $LOG_U1M $ARGS_WIN --threads 1 > /dev/null" \
  -n "blood-extreme (1T)"  "$BLOOD --path $LOG_U1M $ARGS_WIN --threads 1 > /dev/null" \
  -n "cpp-extreme (12T)"   "$CPP --path $LOG_U1M $ARGS_WIN --threads 12 > /dev/null" \
  -n "rust-extreme (12T)"  "$RUST --path $LOG_U1M $ARGS_WIN --threads 12 > /dev/null" \
  -n "blood-extreme (12T)" "BLOOD_THREADS=12 $BLOOD --path $LOG_U1M $ARGS_WIN --threads 12 > /dev/null"

echo ""
echo "=== S6: 50k Tiny-File Startup Latency (4.4 MiB, --level ERROR -> /dev/null) ==="
hyperfine --warmup 5 --runs 25 --shell=bash \
  --export-json "$RES_DIR/s6_50k_startup.json" \
  -n "orig-cpp (-O3)"      "$ORIG3 --path $LOG_S --level ERROR > /dev/null" \
  -n "cpp-extreme (1T)"    "$CPP --path $LOG_S --level ERROR --threads 1 > /dev/null" \
  -n "rust-extreme (1T)"   "$RUST --path $LOG_S --level ERROR --threads 1 > /dev/null" \
  -n "blood-extreme (1T)"  "$BLOOD --path $LOG_S --level ERROR --threads 1 > /dev/null" \
  -n "cpp-extreme (12T)"   "$CPP --path $LOG_S --level ERROR --threads 12 > /dev/null" \
  -n "rust-extreme (12T)"  "$RUST --path $LOG_S --level ERROR --threads 12 > /dev/null" \
  -n "blood-extreme (12T)" "BLOOD_THREADS=12 $BLOOD --path $LOG_S --level ERROR --threads 12 > /dev/null"

echo ""
echo "=== S7: Meta-Metrics (Sizes, Clean Builds, 1-Line Incremental Checks) ==="
META_OUT="$RES_DIR/s7_meta.txt"
{
  echo "Timestamp: $(date -Iseconds)"
  echo "Kernel: $(uname -srmo)"
  echo "CPU: $(lscpu | awk -F: '/Model name/ {gsub(/^ +/,"",$2); print $2; exit}') ($(nproc) threads)"
  echo "Governor: $GOV | Load: $LOAD_LINE | Procs: $PROC_COUNT"
  echo "g++: $(g++ --version | head -n 1)"
  echo "clang++: $(clang++ --version | head -n 1)"
  echo "rustc: $(rustc --version)"
  echo "blood: $($BLOOD_BIN --version)"
  echo "hyperfine: $(hyperfine --version)"
  echo ""
  echo "Binary Sizes:"
  TMP_STRIP="$(mktemp -d /tmp/log_strip.XXXXXX)"
  for spec in \
    "orig-O0:$ORIG0" \
    "orig-O3:$ORIG3" \
    "cpp-extreme:$CPP" \
    "rust-extreme:$RUST" \
    "blood-extreme:$BLOOD"; do
    lbl="${spec%%:*}"; bin="${spec#*:}"
    raw_b="$(stat -c%s "$bin")"
    cp "$bin" "$TMP_STRIP/$lbl"
    strip "$TMP_STRIP/$lbl" 2>/dev/null || true
    str_b="$(stat -c%s "$TMP_STRIP/$lbl")"
    printf "  %-14s  unstripped: %8d B (%6.1f KiB)  stripped: %8d B (%6.1f KiB)\n" \
      "$lbl" "$raw_b" "$(awk -v b=$raw_b 'BEGIN{print b/1024}')" \
      "$str_b" "$(awk -v b=$str_b 'BEGIN{print b/1024}')"
  done
  rm -rf "$TMP_STRIP"

  echo ""
  echo "1-Line Edit Incremental Checks (5 timed runs after 1 warmup):"
  BLOOD_BIN="$BLOOD_BIN" REPO_ROOT="$REPO_ROOT" python3 - <<'PY'
import os, subprocess, time
root = os.environ["REPO_ROOT"]
blood_bin = os.environ["BLOOD_BIN"]
def bench_edit(name, rel_path, cmd, rel_cwd):
    path = os.path.join(root, rel_path)
    cwd = os.path.join(root, rel_cwd)
    orig = open(path).read()
    times = []
    try:
        for i in range(6):
            open(path, "w").write(orig + f"\n// inc probe {i}\n")
            t0 = time.perf_counter()
            subprocess.run(cmd, shell=True, cwd=cwd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
            dt = (time.perf_counter() - t0) * 1000.0
            if i >= 1:
                times.append(dt)
    finally:
        open(path, "w").write(orig)
    print(f"  {name:34s}  {sum(times)/len(times):7.1f} ms (min {min(times):6.1f}, max {max(times):6.1f})")

bench_edit("cpp-extreme (clang++ -fsyntax-only)", "cpp-extreme/src/main.cpp", "clang++ -std=c++23 -O3 -march=native -fsyntax-only -Wall -Wextra src/main.cpp", "cpp-extreme")
bench_edit("rust-extreme (cargo check)", "rust-extreme/src/main.rs", "cargo check", "rust-extreme")
bench_edit("blood-extreme (blood check)", "blood-extreme/main.blood", f"{blood_bin} check", "blood-extreme")
bench_edit("blood-extreme (blood test MemFs)", "blood-extreme/main.blood", f"{blood_bin} test", "blood-extreme")
PY
} > "$META_OUT"
cat "$META_OUT"

echo ""
echo "=== Generating Consolidated Markdown Report ==="
python3 - "$RES_DIR" "$LOG_S" "$LOG_1M" "$LOG_10M" "$LOG_U1M" <<'PY' | tee "$RES_DIR/clean_report.md"
import json, os, sys

res_dir, log_s, log_1m, log_10m, log_u1m = sys.argv[1:6]
sizes = {
    "s1_1m_scan.json": os.path.getsize(log_1m),
    "s2_10m_scan.json": os.path.getsize(log_10m),
    "s3_10m_payload.json": os.path.getsize(log_10m),
    "s4_1m_heavy_out.json": os.path.getsize(log_1m),
    "s5_1m_unstruct.json": os.path.getsize(log_u1m),
    "s6_50k_startup.json": os.path.getsize(log_s),
}
titles = [
    ("s1_1m_scan.json", "S1 — 1M Standard Scan (92.5 MB, ~1.25% match -> /dev/null)"),
    ("s2_10m_scan.json", "S2 — 10M Sustained Throughput (924.9 MB, ~1.25% match -> /dev/null)"),
    ("s3_10m_payload.json", "S3 — 10M Payload-Scan Stress (924.9 MB, --level ERROR, NO time window)"),
    ("s4_1m_heavy_out.json", "S4 — 1M Heavy Output Stress (92.5 MB, --level DEBUG ~55% match + --out)"),
    ("s5_1m_unstruct.json", "S5 — 1M Unstructured Worst-Case Branching (breaks fixed-offset fast paths)"),
    ("s6_50k_startup.json", "S6 — 50k Tiny-File Startup Latency (4.4 MiB)"),
]

print("# Clean Benchmark Report — CLI_Log_Analyzer_Bench\n")
meta_path = os.path.join(res_dir, "s7_meta.txt")
if os.path.exists(meta_path):
    print("## Environment & Meta-Metrics\n```text")
    print(open(meta_path).read().strip())
    print("```\n")

for fname, title in titles:
    fpath = os.path.join(res_dir, fname)
    if not os.path.exists(fpath):
        continue
    sz = sizes[fname]
    data = json.load(open(fpath))
    print(f"## {title}")
    print(f"*Input size: {sz / 1e6:.2f} MB ({sz / (1024**2):.2f} MiB)*\n")
    print("| Implementation | Wall (ms) | Min–Max (ms) | CPU (ms) | Sys (ms) | Peak RSS (MiB) | GB/s | vs. First |")
    print("|:---|---:|---:|---:|---:|---:|---:|---:|")
    base_mean = data["results"][0]["summary"]["time_wall_clock"]["mean"]
    for r in data["results"]:
        s = r["summary"]
        w = s["time_wall_clock"]["mean"] * 1000.0
        sd = s["time_wall_clock"]["stddev"] * 1000.0
        mn = s["time_wall_clock"]["min"] * 1000.0
        mx = s["time_wall_clock"]["max"] * 1000.0
        cpu = s["time_cpu"]["mean"] * 1000.0
        sy = s["time_system"]["mean"] * 1000.0
        rss = s["memory_peak_resident"]["mean"] / (1024.0 * 1024.0)
        gbs = (sz / s["time_wall_clock"]["mean"]) / 1e9
        fac = base_mean / s["time_wall_clock"]["mean"]
        print(f"| `{r['name']}` | {w:.2f} ± {sd:.2f} | {mn:.2f}–{mx:.2f} | {cpu:.1f} | {sy:.1f} | {rss:.1f} | {gbs:.2f} | {fac:.2f}× |")
    print("")
PY

echo "Saved report to: $RES_DIR/clean_report.md"
