#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"

RUN_NAME="${RUN_NAME:-run_$(date +%Y%m%d_%H%M%S)}"

echo "======================================"
echo "CXL Memory Evaluation"
echo "RUN_NAME = $RUN_NAME"
echo "======================================"

cd "$ROOT_DIR"

echo "[1/6] build"
make build

echo "[2/6] ensure devdax"
make ensure

echo "[3/6] sanity check"
"$ROOT_DIR/scripts/sanity_check.sh"

echo "[4/6] baseline"
make baseline RUN_NAME="$RUN_NAME"
make parse-baseline RUN_NAME="$RUN_NAME"

echo "[5/6] contention"
make contention RUN_NAME="$RUN_NAME"
make parse-contention RUN_NAME="$RUN_NAME"

echo "[6/6] collect results"
"$ROOT_DIR/scripts/collect_results.sh"

echo
echo "[done] evaluation finished"