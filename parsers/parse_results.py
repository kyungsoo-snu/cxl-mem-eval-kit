#!/usr/bin/env python3
import json
import os
import sys

def load_jsonl(path):
    rows = []
    if not os.path.exists(path):
        return rows
    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line:
                rows.append(json.loads(line))
    return rows

def mode_key(r):
    return (r["mode"], r["size_mb"])

def print_touch(rows):
    if not rows:
        return
    print("\n=== TOUCH / FIRST ACCESS ===")
    print(f"{'mode':<8} {'size_mb':>8} {'stride':>10} {'touch_ms':>12} {'us/touch':>12} {'open_ns':>12} {'mmap_ns':>12}")
    for r in sorted(rows, key=mode_key):
        print(
            f"{r['mode']:<8} {r['size_mb']:>8} {r['stride_bytes']:>10} "
            f"{r['touch_ms']:>12.3f} {r['us_per_touch']:>12.3f} "
            f"{r['open_ns']:>12} {r['mmap_ns']:>12}"
        )

def print_latency(rows):
    if not rows:
        return
    print("\n=== LATENCY ===")
    print(f"{'mode':<8} {'size_mb':>8} {'pc64(ns)':>12} {'pc256(ns)':>12} {'s64(ns)':>12} {'s4k(ns)':>12} {'s2m(ns)':>12}")
    for r in sorted(rows, key=mode_key):
        print(
            f"{r['mode']:<8} {r['size_mb']:>8} "
            f"{r['pointer_chase_64B_ns']:>12.2f} "
            f"{r['pointer_chase_256B_ns']:>12.2f} "
            f"{r['stride_read_64B_ns']:>12.2f} "
            f"{r['stride_read_4KB_ns']:>12.2f} "
            f"{r['stride_read_2MB_ns']:>12.2f}"
        )

def print_bw(rows):
    if not rows:
        return
    print("\n=== BANDWIDTH ===")
    print(f"{'mode':<8} {'size_mb':>8} {'read(MB/s)':>14} {'write(MB/s)':>14} {'copy(MB/s)':>14}")
    for r in sorted(rows, key=mode_key):
        print(
            f"{r['mode']:<8} {r['size_mb']:>8} "
            f"{r['seq_read_bw_MBps']:>14.2f} "
            f"{r['seq_write_bw_MBps']:>14.2f} "
            f"{r['copy_loop_bw_MBps']:>14.2f}"
        )

def main():
    outdir = sys.argv[1] if len(sys.argv) > 1 else "results_dax"
    touch = load_jsonl(os.path.join(outdir, "touch.jsonl"))
    latency = load_jsonl(os.path.join(outdir, "latency.jsonl"))
    bw = load_jsonl(os.path.join(outdir, "bandwidth.jsonl"))

    print_touch(touch)
    print_latency(latency)
    print_bw(bw)

if __name__ == "__main__":
    main()
