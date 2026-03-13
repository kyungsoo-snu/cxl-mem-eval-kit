#!/usr/bin/env python3
import json
import os
import sys
import csv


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


def row_key(r):
    return (r["mode"], r["pattern"], r["workers"])


def build_baseline_maps(rows):
    bw_base = {}
    lat_base = {}
    for r in rows:
        if r["workers"] == 1:
            key = (r["mode"], r["pattern"])
            bw_base[key] = r["agg_bw_MBps"]
            lat_base[key] = r["avg_worker_access_ns"]
    return bw_base, lat_base


def enrich_rows(rows):
    bw_base, lat_base = build_baseline_maps(rows)
    out = []
    for r in rows:
        rr = dict(r)
        key = (r["mode"], r["pattern"])
        base_bw = bw_base.get(key)
        base_lat = lat_base.get(key)

        rr["bw_speedup_vs_w1"] = (
            r["agg_bw_MBps"] / base_bw if base_bw and base_bw != 0 else None
        )
        rr["bw_efficiency_vs_w1"] = (
            (r["agg_bw_MBps"] / base_bw) / r["workers"]
            if base_bw and base_bw != 0 else None
        )
        rr["lat_slowdown_vs_w1"] = (
            r["avg_worker_access_ns"] / base_lat if base_lat and base_lat != 0 else None
        )
        out.append(rr)
    return out


def print_table(rows):
    if not rows:
        print("No contention results found.")
        return

    print("\n=== CONTENTION RESULTS ===")
    print(
        f"{'mode':<8} {'pattern':<10} {'wrk':>4} "
        f"{'bw(MB/s)':>12} {'acc(ns)':>12} "
        f"{'bw_x_w1':>10} {'eff':>10} {'lat_x_w1':>10}"
    )

    for r in sorted(rows, key=row_key):
        bwx = f"{r['bw_speedup_vs_w1']:.2f}" if r["bw_speedup_vs_w1"] is not None else "-"
        eff = f"{r['bw_efficiency_vs_w1']:.2f}" if r["bw_efficiency_vs_w1"] is not None else "-"
        ltx = f"{r['lat_slowdown_vs_w1']:.2f}" if r["lat_slowdown_vs_w1"] is not None else "-"

        print(
            f"{r['mode']:<8} {r['pattern']:<10} {r['workers']:>4} "
            f"{r['agg_bw_MBps']:>12.2f} {r['avg_worker_access_ns']:>12.2f} "
            f"{bwx:>10} {eff:>10} {ltx:>10}"
        )


def write_csv(path, rows):
    if not rows:
        return

    keys = set()
    for r in rows:
        keys.update(r.keys())
    keys = sorted(keys)

    with open(path, "w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=keys)
        writer.writeheader()
        for r in rows:
            writer.writerow(r)


def main():
    outdir = sys.argv[1] if len(sys.argv) > 1 else "results_contention"

    rows = load_jsonl(os.path.join(outdir, "contention.jsonl"))
    rows = enrich_rows(rows)
    
    print_table(rows)

if __name__ == "__main__":
    main()
