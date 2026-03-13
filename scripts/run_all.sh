#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BIN_DIR="${ROOT_DIR}/bin"

OUTDIR="${1:-${ROOT_DIR}/results/baseline/manual_run}"
RUN_LABEL="${RUN_LABEL:-baseline}"
CPU="${CPU:-0}"
DAX_PATH="${DAX_PATH:-/dev/dax0.0}"
SIZES="${SIZES:-4 16 64}"
DRAM_REPEAT="${DRAM_REPEAT:-4}"
DAX_REPEAT="${DAX_REPEAT:-2}"

mkdir -p "${OUTDIR}"

echo "[prep] ensuring devdax ready"
"${SCRIPT_DIR}/ensure_devdax.sh"

for bin in \
  "${BIN_DIR}/devdax_touch_bench" \
  "${BIN_DIR}/devdax_latency_bench" \
  "${BIN_DIR}/devdax_bw_bench"
do
  [[ -x "${bin}" ]] || { echo "ERROR: missing binary ${bin}. Run: make build"; exit 1; }
done

: > "${OUTDIR}/touch.jsonl"
: > "${OUTDIR}/latency.jsonl"
: > "${OUTDIR}/bandwidth.jsonl"

cat > "${OUTDIR}/env.txt" <<EOF
run_label=${RUN_LABEL}
date=$(date -Iseconds)
hostname=$(hostname)
kernel=$(uname -r)
cpu=${CPU}
sizes=${SIZES}
dram_repeat=${DRAM_REPEAT}
dax_repeat=${DAX_REPEAT}
dax_path=${DAX_PATH}
root_dir=${ROOT_DIR}
bin_dir=${BIN_DIR}
EOF

echo "[run] touch"
for size in ${SIZES}; do
  echo "  dram size=${size}MB"
  "${BIN_DIR}/devdax_touch_bench" \
    --mode dram \
    --size-mb "${size}" \
    --cpu "${CPU}" \
    --stride 4096 \
    >> "${OUTDIR}/touch.jsonl"

  echo "  dax  size=${size}MB"
  sudo "${BIN_DIR}/devdax_touch_bench" \
    --mode dax \
    --path "${DAX_PATH}" \
    --size-mb "${size}" \
    --cpu "${CPU}" \
    --stride 4096 \
    >> "${OUTDIR}/touch.jsonl"
done

echo "[run] latency"
for size in ${SIZES}; do
  echo "  dram size=${size}MB"
  "${BIN_DIR}/devdax_latency_bench" \
    --mode dram \
    --size-mb "${size}" \
    --cpu "${CPU}" \
    >> "${OUTDIR}/latency.jsonl"

  echo "  dax  size=${size}MB"
  sudo "${BIN_DIR}/devdax_latency_bench" \
    --mode dax \
    --path "${DAX_PATH}" \
    --size-mb "${size}" \
    --cpu "${CPU}" \
    >> "${OUTDIR}/latency.jsonl"
done

echo "[run] bandwidth"
for size in ${SIZES}; do
  echo "  dram size=${size}MB"
  "${BIN_DIR}/devdax_bw_bench" \
    --mode dram \
    --size-mb "${size}" \
    --cpu "${CPU}" \
    --repeat "${DRAM_REPEAT}" \
    >> "${OUTDIR}/bandwidth.jsonl"

  echo "  dax  size=${size}MB"
  sudo "${BIN_DIR}/devdax_bw_bench" \
    --mode dax \
    --path "${DAX_PATH}" \
    --size-mb "${size}" \
    --cpu "${CPU}" \
    --repeat "${DAX_REPEAT}" \
    >> "${OUTDIR}/bandwidth.jsonl"
done

echo "[done] baseline results in ${OUTDIR}"
