# CXL Memory Evaluation Kit

This kit evaluates CXL Type-3 memory transaction overhead in devdax mode.

The current kit focuses on memory transaction path evaluation only:
- single-thread baseline characterization
- multi-worker contention characterization

It does not include mailbox or firmware command benchmarking in this release.

## Directory Layout

cxl-mem-eval-kit/
- README.md
- Makefile
- VERSION
- env.example
- run_evaluation.sh
- package_release.sh
- src/
  - baseline/
    - devdax_touch_bench.c
    - devdax_latency_bench.c
    - devdax_bw_bench.c
  - contention/
    - devdax_contention_bench.c
- bin/
- scripts/
  - ensure_devdax.sh
  - run_all.sh
  - run_contention.sh
  - collect_results.sh
  - system_info.sh
  - sanity_check.sh
- parsers/
  - parse_results.py
  - parse_contention_results.py
- results/
  - baseline/
  - contention/

## What This Kit Measures

1. Baseline
Single-thread, no-contention measurements:
- first access / touch cost
- pointer-chase / stride latency
- sequential read / write / copy bandwidth

2. Contention
Multi-worker measurements:
- seqread
- seqwrite
- randread

The contention benchmark compares scaling from:
- 1 worker
- 2 workers
- 4 workers
- 8 workers

## Requirements

The target system should provide:
- Linux environment with CXL Type-3 memory exposed
- gcc, make, python3
- cxl, daxctl, jq
- sudo access
- /dev/dax0.0 recoverable through scripts/ensure_devdax.sh

Recommended:
- numactl
- lscpu
- tar

## Build

make build

This produces:
- bin/devdax_touch_bench
- bin/devdax_latency_bench
- bin/devdax_bw_bench
- bin/devdax_contention_bench

## Quick Start

Step 1. Build
make build

Step 2. Ensure devdax mode
make ensure

Step 3. Run baseline
make baseline RUN_NAME=siteA_baseline
make parse-baseline RUN_NAME=siteA_baseline

Step 4. Run contention
make contention RUN_NAME=siteA_contention
make parse-contention RUN_NAME=siteA_contention

Step 5. Collect results
./scripts/collect_results.sh

## One-Command Evaluation

The recommended evaluator entry point is:

./run_evaluation.sh

Optional run name:
RUN_NAME=serverA ./run_evaluation.sh

This performs:
1. make build
2. make ensure
3. scripts/sanity_check.sh
4. baseline run
5. contention run
6. scripts/collect_results.sh

## Output

Baseline
Results are written under:
results/baseline/<run_name>/

Expected raw files:
- env.txt
- touch.jsonl
- latency.jsonl
- bandwidth.jsonl

Contention
Results are written under:
results/contention/<run_name>/

Expected raw files:
- env.txt
- contention.jsonl

Collected Artifact
collect_results.sh creates:
cxl_eval_<hostname>_<timestamp>.tar.gz

The tarball contains the full results/ directory, including:
- baseline outputs
- contention outputs
- results/system_info.txt

## Notes on Parsers

- parse_results.py prints baseline summary to console.
- parse_contention_results.py prints contention summary to console.
- JSONL files are treated as the raw source of truth.
- Further CSV or plotting can be done offline on the analysis machine.

## Sanity Check

Before full evaluation, run:
./scripts/sanity_check.sh

This checks whether:
- DRAM latency is significantly lower than DAX latency
- /dev/dax0.0 is accessible
- the benchmark binary path is correct

Expected trend in QEMU-based environments:
- DRAM latency: tens of ns
- DAX latency: thousands of ns

Absolute numbers will vary by system.

## Troubleshooting

/dev/dax0.0 not found
Run:
make ensure

dax0.0 is in system-ram mode
ensure_devdax.sh should reconfigure it back to devdax.

After reboot
Run make ensure again before evaluation.

make build says “Nothing to be done”
This is normal. It means the binaries are already up to date.

## Recommended Evaluator Workflow

For an external evaluator:
make build
make ensure
./scripts/sanity_check.sh
make baseline RUN_NAME=test_baseline
make contention RUN_NAME=test_contention
./scripts/collect_results.sh

Return the generated tarball:
cxl_eval_<hostname>_<timestamp>.tar.gz

## Scope of This Release

Included:
- CXL memory transaction overhead evaluation
- DRAM vs devdax baseline comparison
- contention scaling study
- system information capture
- artifact packaging

Not included:
- mailbox benchmark
- firmware or raw mailbox command evaluation
- multi-host shared-memory validation
