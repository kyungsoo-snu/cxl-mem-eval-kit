#!/usr/bin/env bash
set -euo pipefail

MEMDEV="${MEMDEV:-mem0}"
DECODER="${DECODER:-decoder0.0}"
REGION="${REGION:-region0}"
DAXDEV="${DAXDEV:-dax0.0}"
DAX_PATH="${DAX_PATH:-/dev/dax0.0}"
REGION_SIZE="${REGION_SIZE:-4G}"
INTERLEAVE_WAYS="${INTERLEAVE_WAYS:-1}"
INTERLEAVE_GRANULARITY="${INTERLEAVE_GRANULARITY:-4096}"

log() {
  echo "[ensure_devdax] $*"
}

have_cmd() {
  command -v "$1" >/dev/null 2>&1
}

require_cmds() {
  for c in cxl daxctl jq; do
    if ! have_cmd "$c"; then
      echo "ERROR: required command not found: $c"
      exit 1
    fi
  done
}

ensure_sudo() {
  log "checking sudo access"
  sudo -v
}

check_prereqs() {
  log "checking prerequisite CXL objects"

  if [[ ! -e "/sys/bus/cxl/devices/${MEMDEV}" ]]; then
    echo "ERROR: ${MEMDEV} not found under /sys/bus/cxl/devices"
    exit 1
  fi

  if [[ ! -e "/sys/bus/cxl/devices/${DECODER}" ]]; then
    echo "ERROR: ${DECODER} not found under /sys/bus/cxl/devices"
    exit 1
  fi
}

enable_memdev() {
  log "enabling memdev ${MEMDEV}"
  sudo cxl enable-memdev "${MEMDEV}" || true
}

region_exists() {
  sudo cxl list -R -u 2>/dev/null | jq -e --arg region "${REGION}" '
    if type=="array" then any(.[]; .region? == $region)
    else .region? == $region end
  ' >/dev/null 2>&1
}

daxdev_exists() {
  sudo daxctl list -Du 2>/dev/null | jq -e --arg dev "${DAXDEV}" '
    if type=="array" then any(.[]; .chardev? == $dev)
    else .chardev? == $dev end
  ' >/dev/null 2>&1
}

daxdev_mode() {
  sudo daxctl list -Du 2>/dev/null | jq -r --arg dev "${DAXDEV}" '
    if type=="array" then (.[] | select(.chardev? == $dev) | .mode) // empty
    else (select(.chardev? == $dev) | .mode) // empty end
  ' | head -n1
}

show_state() {
  log "current CXL region state"
  sudo cxl list -R -u || true

  log "current dax region state"
  sudo daxctl list -Ru || true

  log "current dax chardev state"
  sudo daxctl list -Du || true

  log "device node"
  ls -l "${DAX_PATH}" || true
}

destroy_region_if_present() {
  if region_exists; then
    log "destroying existing region ${REGION}"
    sudo cxl destroy-region "${REGION}" || true
    sleep 1
  fi
}

create_region() {
  log "creating region on ${DECODER} with ${MEMDEV}"
  sudo cxl create-region \
    -d "${DECODER}" \
    -t ram \
    -w "${INTERLEAVE_WAYS}" \
    -g "${INTERLEAVE_GRANULARITY}" \
    -s "${REGION_SIZE}" \
    -m "${MEMDEV}"
}

reconfigure_devdax() {
  log "reconfiguring ${DAXDEV} to devdax mode"
  sudo daxctl reconfigure-device -m devdax "${DAXDEV}" --force
}

fix_permissions() {
  if [[ -e "${DAX_PATH}" ]]; then
    log "fixing permissions for ${DAX_PATH}"
    sudo chmod 666 "${DAX_PATH}" || true
  fi
}

validate_final() {
  if ! daxdev_exists; then
    echo "ERROR: ${DAXDEV} not found after recovery"
    exit 1
  fi

  local mode
  mode="$(daxdev_mode)"

  if [[ "${mode}" != "devdax" ]]; then
    echo "ERROR: ${DAXDEV} exists but mode is '${mode}', expected 'devdax'"
    exit 1
  fi

  if [[ ! -e "${DAX_PATH}" ]]; then
    echo "ERROR: ${DAX_PATH} does not exist"
    exit 1
  fi

  fix_permissions

  log "final state OK: ${DAXDEV} in devdax mode"
}

main() {
  require_cmds
  ensure_sudo
  check_prereqs

  enable_memdev

  log "initial state"
  show_state

  if daxdev_exists; then
    mode="$(daxdev_mode)"

    if [[ "${mode}" == "devdax" && -e "${DAX_PATH}" ]]; then
      log "${DAXDEV} already ready in devdax mode"
      validate_final
      show_state
      exit 0
    fi

    log "${DAXDEV} exists but mode is '${mode}', trying devdax reconfigure"
    reconfigure_devdax || true
    sleep 1

    if daxdev_exists && [[ "$(daxdev_mode)" == "devdax" ]] && [[ -e "${DAX_PATH}" ]]; then
      validate_final
      show_state
      exit 0
    fi
  fi

  log "attempting full recovery path"

  destroy_region_if_present
  enable_memdev
  create_region
  sleep 1
  reconfigure_devdax
  sleep 1

  validate_final
  show_state
}

main "$@"