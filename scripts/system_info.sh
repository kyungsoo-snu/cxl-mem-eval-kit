#!/usr/bin/env bash
set -u

echo "========== SYSTEM INFO =========="

echo
echo "[timestamp]"
date

echo
echo "[hostname]"
hostname

echo
echo "[kernel]"
uname -a

echo
echo "[cpu]"
lscpu 2>/dev/null || true

echo
echo "[numa]"
numactl -H 2>/dev/null || true

echo
echo "[memory]"
free -h 2>/dev/null || true

echo
echo "[cxl devices]"
cxl list -u 2>/dev/null || true

echo
echo "[cxl regions]"
cxl list -R -u 2>/dev/null || true

echo
echo "[dax devices]"
daxctl list -Du 2>/dev/null || true

echo
echo "[dax nodes]"
ls -l /dev/dax* 2>/dev/null || true

echo
echo "[virtualization]"
systemd-detect-virt 2>/dev/null || true

echo
echo "================================="