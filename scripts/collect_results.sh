#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"

RESULT_DIR="$ROOT_DIR/results"

HOST="$(hostname)"
DATE="$(date +%Y%m%d_%H%M%S)"

OUT="cxl_eval_${HOST}_${DATE}.tar.gz"

SYSINFO="$RESULT_DIR/system_info.txt"

echo "[collect] gathering system info"

mkdir -p "$RESULT_DIR"

"$ROOT_DIR/scripts/system_info.sh" > "$SYSINFO" 2>&1 || true

echo "[collect] packaging results"

tar czf "$OUT" -C "$ROOT_DIR" results

echo "[collect] artifact created"

echo "$OUT"