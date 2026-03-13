SHELL := /bin/bash

ROOT_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
SRC_BASELINE_DIR := $(ROOT_DIR)/src/baseline
SRC_CONTENTION_DIR := $(ROOT_DIR)/src/contention
BIN_DIR := $(ROOT_DIR)/bin
SCRIPT_DIR := $(ROOT_DIR)/scripts
PARSER_DIR := $(ROOT_DIR)/parsers

RUN_NAME ?= manual_run
BASELINE_DIR := $(ROOT_DIR)/results/baseline/$(RUN_NAME)
CONT_DIR := $(ROOT_DIR)/results/contention/$(RUN_NAME)

CC ?= gcc
CFLAGS_COMMON := -O2 -fno-tree-vectorize
CFLAGS_PTHREAD := -O2 -pthread -fno-tree-vectorize

.PHONY: help build ensure sanity baseline contention parse-baseline parse-contention collect package-release clean

help:
	@echo "Targets:"
	@echo "  make build"
	@echo "  make ensure"
	@echo "  make sanity"
	@echo "  make baseline RUN_NAME=<name>"
	@echo "  make contention RUN_NAME=<name>"
	@echo "  make parse-baseline RUN_NAME=<name>"
	@echo "  make parse-contention RUN_NAME=<name>"
	@echo "  make collect"
	@echo "  make package-release"
	@echo "  make clean"

build: $(BIN_DIR)/devdax_touch_bench $(BIN_DIR)/devdax_latency_bench $(BIN_DIR)/devdax_bw_bench $(BIN_DIR)/devdax_contention_bench

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(BIN_DIR)/devdax_touch_bench: $(SRC_BASELINE_DIR)/devdax_touch_bench.c | $(BIN_DIR)
	$(CC) $(CFLAGS_COMMON) -o $@ $<

$(BIN_DIR)/devdax_latency_bench: $(SRC_BASELINE_DIR)/devdax_latency_bench.c | $(BIN_DIR)
	$(CC) $(CFLAGS_COMMON) -o $@ $<

$(BIN_DIR)/devdax_bw_bench: $(SRC_BASELINE_DIR)/devdax_bw_bench.c | $(BIN_DIR)
	$(CC) $(CFLAGS_COMMON) -o $@ $<

$(BIN_DIR)/devdax_contention_bench: $(SRC_CONTENTION_DIR)/devdax_contention_bench.c | $(BIN_DIR)
	$(CC) $(CFLAGS_PTHREAD) -o $@ $<

ensure:
	$(SCRIPT_DIR)/ensure_devdax.sh

sanity: build
	$(SCRIPT_DIR)/sanity_check.sh

baseline: build
	mkdir -p $(BASELINE_DIR)
	$(SCRIPT_DIR)/run_all.sh $(BASELINE_DIR)

contention: build
	mkdir -p $(CONT_DIR)
	$(SCRIPT_DIR)/run_contention.sh $(CONT_DIR)

parse-baseline:
	python3 $(PARSER_DIR)/parse_results.py $(BASELINE_DIR)

parse-contention:
	python3 $(PARSER_DIR)/parse_contention_results.py $(CONT_DIR)

collect:
	$(SCRIPT_DIR)/collect_results.sh

package-release:
	$(ROOT_DIR)/package_release.sh

clean:
	rm -rf $(BIN_DIR) $(ROOT_DIR)/results/baseline/* $(ROOT_DIR)/results/contention/*
