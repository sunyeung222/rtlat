# rtlat - Real-Time Latency & Jitter Analyzer for QNX 8.0
#
# Targets:
#   make host        build with the host C compiler (Linux development)
#   make test        build and run the unit tests (host compiler)
#   make qnx         cross-compile for QNX 8.0 x86_64 (QEMU target).
#                    Requires the QNX SDP 8.0 environment: source
#                    $QNXSDP/qnxsdp-env.sh first (sets QNX_HOST/QNX_TARGET).
#   make qnx-aarch64 cross-compile for QNX 8.0 aarch64 (e.g. Raspberry Pi)
#   make clean
#
# SPDX-License-Identifier: MIT

CC      ?= gcc
CFLAGS  ?= -O2 -Wall -Wextra -std=c99
SRC      = src/rtlat.c src/stats.c
HDR      = src/stats.h

BUILD   := build

.PHONY: all host test qnx qnx-aarch64 clean
all: host

$(BUILD):
	mkdir -p $(BUILD)

host: $(BUILD)/rtlat

$(BUILD)/rtlat: $(SRC) $(HDR) | $(BUILD)
	$(CC) $(CFLAGS) -o $@ $(SRC) -lm -pthread

test: $(BUILD)/test_stats
	./$(BUILD)/test_stats

$(BUILD)/test_stats: test/test_stats.c src/stats.c $(HDR) | $(BUILD)
	$(CC) $(CFLAGS) -o $@ test/test_stats.c src/stats.c -lm

# --- QNX SDP 8.0 cross-builds -------------------------------------------------
# qcc is the QNX compiler driver from the SDP. The variant names below are
# the standard SDP 8.0 ones for the QEMU x86_64 target and for aarch64 boards.
qnx: | $(BUILD)
	@test -n "$$QNX_TARGET" || { echo "ERROR: QNX SDP environment not set. Run: source <sdp>/qnxsdp-env.sh"; exit 1; }
	qcc -Vgcc_ntox86_64 $(CFLAGS) -o $(BUILD)/rtlat-x86_64 $(SRC) -lm

qnx-aarch64: | $(BUILD)
	@test -n "$$QNX_TARGET" || { echo "ERROR: QNX SDP environment not set. Run: source <sdp>/qnxsdp-env.sh"; exit 1; }
	qcc -Vgcc_ntoaarch64 $(CFLAGS) -o $(BUILD)/rtlat-aarch64 $(SRC) -lm

clean:
	rm -rf $(BUILD)
