#!/usr/bin/env bash
set -euo pipefail

echo "[sanity] checking dax device"

if [ ! -e /dev/dax0.0 ]; then
    echo "ERROR: /dev/dax0.0 not found"
    exit 1
fi

BIN="./bin/devdax_latency_bench"

if [ ! -x "$BIN" ]; then
    echo "ERROR: latency bench not built"
    exit 1
fi

echo "[sanity] dram test"

$BIN \
  --mode dram \
  --size-mb 4 \
  --cpu 0

echo "[sanity] dax test"

$BIN \
  --mode dax \
  --size-mb 4 \
  --path /dev/dax0.0 \
  --cpu 0

echo "[sanity] OK"