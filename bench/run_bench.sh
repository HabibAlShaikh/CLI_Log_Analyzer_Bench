#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DATA_DIR="${DATA_DIR:-/tmp/log_bench}"
RES_DIR="$REPO_ROOT/bench/results"
mkdir -p "$RES_DIR"

ORIG0="$REPO_ROOT/original-cpp/orig-O0"
ORIG3="$REPO_ROOT/original-cpp/orig-O3"
CPP="$REPO_ROOT/cpp-extreme/build/loganalyze-cpp"
RUST="$REPO_ROOT/rust-extreme/target/release/loganalyze-rust"
BLOOD="$REPO_ROOT/blood-extreme/blood-extreme-bin"

LOG1M="$DATA_DIR/logs_1m.log"
LOG10M="$DATA_DIR/logs_10m.log"

if [[ ! -f "$LOG1M" || ! -f "$LOG10M" ]]; then
  echo "Generating benchmark datasets..."
  python3 "$REPO_ROOT/bench/gen_logs.py" "$DATA_DIR" 1m 10m
fi

echo "=== Step 1: Verify Byte-for-Byte Parity ==="
"$REPO_ROOT/bench/verify_parity.sh"

echo "=== Step 2: Warm OS Page Cache ==="
cat "$LOG1M" > /dev/null
cat "$LOG10M" > /dev/null

echo "=== Step 3: Bench 1 — 1M lines (92.51 MB), ~1.25% match, stdout -> /dev/null ==="
ARGS_SCAN='--level ERROR --from "2026-02-07 06:00:00" --to "2026-02-07 12:00:00"'
hyperfine --warmup 3 --runs 15 --shell=bash \
  --export-json "$RES_DIR/bench_1m_scan.json" \
  --export-markdown "$RES_DIR/bench_1m_scan.md" \
  -n "orig-cpp (-O0)"      "$ORIG0 --path $LOG1M $ARGS_SCAN > /dev/null" \
  -n "orig-cpp (-O3)"      "$ORIG3 --path $LOG1M $ARGS_SCAN > /dev/null" \
  -n "cpp-extreme (1T)"    "$CPP --path $LOG1M $ARGS_SCAN --threads 1 > /dev/null" \
  -n "rust-extreme (1T)"   "$RUST --path $LOG1M $ARGS_SCAN --threads 1 > /dev/null" \
  -n "blood-extreme (1T)"  "$BLOOD --path $LOG1M $ARGS_SCAN --threads 1 > /dev/null" \
  -n "cpp-extreme (12T)"   "$CPP --path $LOG1M $ARGS_SCAN --threads 12 > /dev/null" \
  -n "rust-extreme (12T)"  "$RUST --path $LOG1M $ARGS_SCAN --threads 12 > /dev/null" \
  -n "blood-extreme (12T)" "BLOOD_THREADS=12 $BLOOD --path $LOG1M $ARGS_SCAN --threads 12 > /dev/null"

echo "=== Step 4: Bench 2 — 10M lines (924.87 MB), ~1.25% match, stdout -> /dev/null ==="
hyperfine --warmup 3 --runs 15 --shell=bash \
  --export-json "$RES_DIR/bench_10m_scan.json" \
  --export-markdown "$RES_DIR/bench_10m_scan.md" \
  -n "cpp-extreme (1T)"    "$CPP --path $LOG10M $ARGS_SCAN --threads 1 > /dev/null" \
  -n "rust-extreme (1T)"   "$RUST --path $LOG10M $ARGS_SCAN --threads 1 > /dev/null" \
  -n "blood-extreme (1T)"  "$BLOOD --path $LOG10M $ARGS_SCAN --threads 1 > /dev/null" \
  -n "cpp-extreme (12T)"   "$CPP --path $LOG10M $ARGS_SCAN --threads 12 > /dev/null" \
  -n "rust-extreme (12T)"  "$RUST --path $LOG10M $ARGS_SCAN --threads 12 > /dev/null" \
  -n "blood-extreme (12T)" "BLOOD_THREADS=12 $BLOOD --path $LOG10M $ARGS_SCAN --threads 12 > /dev/null"

echo "=== Step 5: Bench 3 — 1M lines, output-heavy (~10% match + --out) ==="
OUT_TMP="$DATA_DIR/bench_out.tmp"
hyperfine --warmup 2 --runs 10 --shell=bash \
  --export-json "$RES_DIR/bench_1m_out.json" \
  --export-markdown "$RES_DIR/bench_1m_out.md" \
  -n "orig-cpp (-O0)"      "$ORIG0 --path $LOG1M --level WARN --out $OUT_TMP > /dev/null" \
  -n "orig-cpp (-O3)"      "$ORIG3 --path $LOG1M --level WARN --out $OUT_TMP > /dev/null" \
  -n "cpp-extreme (1T)"    "$CPP --path $LOG1M --level WARN --out $OUT_TMP --threads 1 > /dev/null" \
  -n "rust-extreme (1T)"   "$RUST --path $LOG1M --level WARN --out $OUT_TMP --threads 1 > /dev/null" \
  -n "blood-extreme (1T)"  "$BLOOD --path $LOG1M --level WARN --out $OUT_TMP --threads 1 > /dev/null" \
  -n "cpp-extreme (12T)"   "$CPP --path $LOG1M --level WARN --out $OUT_TMP --threads 12 > /dev/null" \
  -n "rust-extreme (12T)"  "$RUST --path $LOG1M --level WARN --out $OUT_TMP --threads 12 > /dev/null" \
  -n "blood-extreme (12T)" "BLOOD_THREADS=12 $BLOOD --path $LOG1M --level WARN --out $OUT_TMP --threads 12 > /dev/null"
rm -f "$OUT_TMP"

echo "=== Step 6: Throughput Summary (hyperfine 2.0 JSON) ==="
python3 - "$LOG1M" "$LOG10M" "$RES_DIR" <<'PY' | tee "$RES_DIR/summary.txt"
import json, os, sys
s1, s10, res_dir = os.path.getsize(sys.argv[1]), os.path.getsize(sys.argv[2]), sys.argv[3]
specs = [
    ("1M lines scan (~1.25% match -> /dev/null)", s1, os.path.join(res_dir, "bench_1m_scan.json")),
    ("10M lines scan (~1.25% match -> /dev/null)", s10, os.path.join(res_dir, "bench_10m_scan.json")),
    ("1M lines output-heavy (~10% match + --out)", s1, os.path.join(res_dir, "bench_1m_out.json")),
]
for label, sz, path in specs:
    print(f"\n--- {label} ({sz / 1e6:.2f} MB / {sz / (1024**2):.2f} MiB) ---")
    print(f"  {'Name':22s} {'Wall (ms)':>14s} {'CPU (ms)':>9s} {'Sys (ms)':>9s} {'RSS (MiB)':>10s} {'GB/s':>7s}")
    data = json.load(open(path))
    for r in data["results"]:
        s = r["summary"]
        w = s["time_wall_clock"]["mean"] * 1000.0
        sd = s["time_wall_clock"]["stddev"] * 1000.0
        cpu = s["time_cpu"]["mean"] * 1000.0
        sy = s["time_system"]["mean"] * 1000.0
        rss = s["memory_peak_resident"]["mean"] / (1024.0 * 1024.0)
        gbs = (sz / s["time_wall_clock"]["mean"]) / 1e9
        print(f"  {r['name']:22s} {w:7.2f} ± {sd:4.2f} {cpu:9.1f} {sy:9.1f} {rss:10.1f} {gbs:7.2f}")
PY

echo "=== Step 7: Binary Sizes ==="
ls -lh "$ORIG0" "$ORIG3" "$CPP" "$RUST" "$BLOOD" | tee "$RES_DIR/binary_sizes.txt"
