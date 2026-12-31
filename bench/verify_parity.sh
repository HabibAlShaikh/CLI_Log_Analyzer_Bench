#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DATA_DIR="${DATA_DIR:-/tmp/log_bench}"
LOG_STRUCT="$DATA_DIR/logs_small.log"
LOG_UNSTRUCT="$DATA_DIR/logs_unstructured_small.log"
REF="$REPO_ROOT/original-cpp/orig-O0"

if [[ ! -f "$LOG_STRUCT" || ! -f "$LOG_UNSTRUCT" ]]; then
  echo "Generating parity datasets..."
  python3 "$REPO_ROOT/bench/gen_logs.py" "$DATA_DIR" small unstructured_small
fi

if [[ ! -x "$REF" ]]; then
  echo "Reference binary missing: $REF" >&2
  exit 1
fi

TMP_DIR="$(mktemp -d "$DATA_DIR/parity.XXXXXX")"
trap 'rm -rf "$TMP_DIR"' EXIT

CANDIDATES=()
if [[ $# -gt 0 ]]; then
  CANDIDATES=("$@")
else
  [[ -x "$REPO_ROOT/original-cpp/orig-O3" ]] && CANDIDATES+=("orig-O3:$REPO_ROOT/original-cpp/orig-O3")
  [[ -x "$REPO_ROOT/cpp-extreme/build/loganalyze-cpp" ]] && CANDIDATES+=(
    "cpp-1T:$REPO_ROOT/cpp-extreme/build/loganalyze-cpp --threads 1"
    "cpp-12T:$REPO_ROOT/cpp-extreme/build/loganalyze-cpp --threads 12"
  )
  [[ -x "$REPO_ROOT/rust-extreme/target/release/loganalyze-rust" ]] && CANDIDATES+=(
    "rust-1T:$REPO_ROOT/rust-extreme/target/release/loganalyze-rust --threads 1"
    "rust-12T:$REPO_ROOT/rust-extreme/target/release/loganalyze-rust --threads 12"
  )
  [[ -x "$REPO_ROOT/blood-extreme/blood-extreme-bin" ]] && CANDIDATES+=(
    "blood-1T:$REPO_ROOT/blood-extreme/blood-extreme-bin --threads 1"
    "blood-12T:env BLOOD_THREADS=12 $REPO_ROOT/blood-extreme/blood-extreme-bin --threads 12"
  )
fi

CASES=(
  "all||0"
  "error|--level ERROR|0"
  "window|--from 2026-02-07_06:00:00 --to 2026-02-07_12:00:00|0"
  "error_window|--level ERROR --from 2026-02-07_06:00:00 --to 2026-02-07_12:00:00|0"
  "error_window_out|--level ERROR --from 2026-02-07_06:00:00 --to 2026-02-07_12:00:00|1"
)

printf "[2026-02-07 08:00:00] - ERROR - last line no newline" > "$TMP_DIR/no_nl.log"
: > "$TMP_DIR/empty.log"

run_case() {
  local bin_cmd="$1"
  local file="$2"
  local case_args="$3"
  local out_file="$4"
  local stdout_file="$5"

  local -a cmd
  read -r -a cmd <<< "$bin_cmd"
  cmd+=("--path" "$file")
  if [[ -n "$case_args" ]]; then
    local -a extra=()
    read -r -a extra <<< "$case_args"
    for tok in "${extra[@]}"; do
      cmd+=("${tok//_/ }")
    done
  fi
  if [[ -n "$out_file" ]]; then
    cmd+=("--out" "$out_file")
  fi
  "${cmd[@]}" > "$stdout_file"
}

fail=0
for entry in "${CANDIDATES[@]}"; do
  label="${entry%%:*}"
  cmd_str="${entry#*:}"
  echo "=== Verifying $label ==="
  for ds_tag in "struct:$LOG_STRUCT" "unstruct:$LOG_UNSTRUCT"; do
    dname="${ds_tag%%:*}"
    dpath="${ds_tag#*:}"
    for c in "${CASES[@]}"; do
      IFS='|' read -r cname cargs has_out <<< "$c"
      ref_out=""; cand_out=""
      if [[ "$has_out" == "1" ]]; then
        ref_out="$TMP_DIR/ref_${dname}_${cname}.out"
        cand_out="$TMP_DIR/cand_${label}_${dname}_${cname}.out"
      fi
      run_case "$REF" "$dpath" "$cargs" "$ref_out" "$TMP_DIR/ref_${dname}_${cname}.stdout"
      run_case "$cmd_str" "$dpath" "$cargs" "$cand_out" "$TMP_DIR/cand_${label}_${dname}_${cname}.stdout"

      ref_sha="$(sha256sum "$TMP_DIR/ref_${dname}_${cname}.stdout" | awk '{print $1}')"
      cand_sha="$(sha256sum "$TMP_DIR/cand_${label}_${dname}_${cname}.stdout" | awk '{print $1}')"
      if [[ "$ref_sha" != "$cand_sha" ]]; then
        echo "  [FAIL] $label / $dname:$cname (stdout mismatch)"
        diff -u "$TMP_DIR/ref_${dname}_${cname}.stdout" "$TMP_DIR/cand_${label}_${dname}_${cname}.stdout" | head -n 20 || true
        fail=1
      else
        echo "  [PASS] $label / $dname:$cname (${ref_sha:0:12})"
      fi

      if [[ "$has_out" == "1" ]]; then
        ref_osha="$(sha256sum "$ref_out" | awk '{print $1}')"
        cand_osha="$(sha256sum "$cand_out" | awk '{print $1}')"
        if [[ "$ref_osha" != "$cand_osha" ]]; then
          echo "  [FAIL] $label / $dname:$cname (--out mismatch)"
          diff -u "$ref_out" "$cand_out" | head -n 20 || true
          fail=1
        else
          echo "  [PASS] $label / $dname:$cname (--out ${ref_osha:0:12})"
        fi
      fi
    done
  done

  for ef in no_nl.log empty.log; do
    run_case "$REF" "$TMP_DIR/$ef" "" "" "$TMP_DIR/ref_${ef}.stdout"
    run_case "$cmd_str" "$TMP_DIR/$ef" "" "" "$TMP_DIR/cand_${label}_${ef}.stdout"
    if ! cmp -s "$TMP_DIR/ref_${ef}.stdout" "$TMP_DIR/cand_${label}_${ef}.stdout"; then
      echo "  [FAIL] $label / $ef mismatch"
      fail=1
    else
      echo "  [PASS] $label / $ef"
    fi
  done
done

if [[ "$fail" -ne 0 ]]; then
  echo "PARITY CHECK FAILED" >&2
  exit 1
fi
echo "ALL PARITY CHECKS PASSED"
