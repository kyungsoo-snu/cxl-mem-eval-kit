#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BIN_DIR="${ROOT_DIR}/bin"

OUTDIR="${1:-${ROOT_DIR}/results/contention/manual_run}"
RUN_LABEL="${RUN_LABEL:-contention}"
CPU_BASE="${CPU_BASE:-0}"
DAX_PATH="${DAX_PATH:-/dev/dax0.0}"

SIZE_MB="${SIZE_MB:-16}"
WORKERS_LIST="${WORKERS_LIST:-1 2 4 8}"
PATTERNS="${PATTERNS:-seqread seqwrite randread}"
STRIDE_BYTES="${STRIDE_BYTES:-64}"

DRAM_ITERS="${DRAM_ITERS:-4}"
DAX_ITERS="${DAX_ITERS:-1}"

mkdir -p "${OUTDIR}"

echo "[prep] ensuring devdax ready"
"${SCRIPT_DIR}/ensure_devdax.sh"

[[ -x "${BIN_DIR}/devdax_contention_bench" ]] || {
  echo "ERROR: missing binary ${BIN_DIR}/devdax_contention_bench. Run: make build"
  exit 1
}

: > "${OUTDIR}/contention.jsonl"

cat > "${OUTDIR}/env.txt" <<EOF
run_label=${RUN_LABEL}
date=$(date -Iseconds)
hostname=$(hostname)
kernel=$(uname -r)
cpu_base=${CPU_BASE}
size_mb=${SIZE_MB}
workers_list=${WORKERS_LIST}
patterns=${PATTERNS}
stride_bytes=${STRIDE_BYTES}
dram_iters=${DRAM_ITERS}
dax_iters=${DAX_ITERS}
dax_path=${DAX_PATH}
root_dir=${ROOT_DIR}
bin_dir=${BIN_DIR}
EOF

echo "[run] contention"
for pattern in ${PATTERNS}; do
  for workers in ${WORKERS_LIST}; do
    echo "  dram pattern=${pattern} workers=${workers}"
    "${BIN_DIR}/devdax_contention_bench" \
      --mode dram \
      --pattern "${pattern}" \
      --size-mb "${SIZE_MB}" \
      --workers "${workers}" \
      --cpu-base "${CPU_BASE}" \
      --stride "${STRIDE_BYTES}" \
      --iters "${DRAM_ITERS}" \
      >> "${OUTDIR}/contention.jsonl"

    echo "  dax  pattern=${pattern} workers=${workers}"
    sudo "${BIN_DIR}/devdax_contention_bench" \
      --mode dax \
      --path "${DAX_PATH}" \
      --pattern "${pattern}" \
      --size-mb "${SIZE_MB}" \
      --workers "${workers}" \
      --cpu-base "${CPU_BASE}" \
      --stride "${STRIDE_BYTES}" \
      --iters "${DAX_ITERS}" \
      >> "${OUTDIR}/contention.jsonl"
  done
done

echo "[done] contention results in ${OUTDIR}"
