# rtlat — Real-Time Latency & Jitter Analyzer for QNX 8.0

**QNX Global Hackathon — Category: Developer Tooling & Host Tools**
*(tools that make building for QNX easier, on the host or on the target)*

## Demo video

▶ **[Watch the 2:31 demo video](https://raw.githack.com/sunyeung222/rtlat/main/demo/rtlat-demo.html)**
(captions burned in, no audio; the MP4 is embedded in
[`demo/rtlat-demo.html`](demo/rtlat-demo.html) in this repository, so the
video stays available independent of any external video host.
Pinned-commit copy: <https://raw.githack.com/sunyeung222/rtlat/4e2685fef1156b3077fb278bb62cfe3ea6d97294/demo/rtlat-demo.html>)

`rtlat` is a small, dependency-free command-line tool that runs **on the
QNX 8.0 target** and measures the one number real-time developers actually
live or die by: **how late a periodic real-time thread wakes up**.

A measurement thread sleeps until an absolute deadline
(`clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME)`) at a fixed period and a
`SCHED_FIFO` priority, and records the lateness of every wake-up. The run is
summarised with min / mean / max, standard deviation, exact percentiles
(p50 / p99 / p99.9) and a latency histogram, and can be dumped to CSV for
host-side analysis with the bundled `tools/analyze.py`.

## Why this matters

On a real-time OS the *average* latency is marketing; the **worst case**
decides whether a robot control loop stays stable, whether a medical
device reacts in time, whether a vehicle controller meets its deadline.
Before this tool, quantifying wake-up jitter on a fresh QNX 8.0 target
meant writing throwaway timing code by hand. `rtlat` turns that into one
command — and it runs on the **QNX 8.0 QEMU x86_64 target**, so you can
characterise your scheduling behaviour before any hardware exists.

## Features

- Absolute-deadline periodic measurement loop (no drift accumulation;
  automatic re-base if the system falls more than one period behind)
- `SCHED_FIFO` priority setting with graceful degradation + warning when
  the process lacks the privilege
- Exact percentiles from stored samples (nearest-rank), Welford online
  mean/variance — numerically stable for long runs
- On-target text histogram, plus CSV export and a host-side Python
  analyzer (`tools/analyze.py`, pure standard library) that reproduces
  the same statistics independently
- Pure POSIX (`clock_gettime`, `clock_nanosleep`, pthread scheduling):
  the identical source builds for **QNX 8.0 with `qcc`** and for a Linux
  host with `gcc`, so the measurement code itself is unit-tested in CI
  on the host (`make test`)

## Build & run

### QNX version, target and toolchain (submission facts)

| Item | Value |
|---|---|
| QNX version | **QNX SDP 8.0** (QNX Everywhere free non-commercial licence) |
| Primary target | **QEMU x86_64** (`qemu-system-x86_64`, image built with `mkqnximage`) |
| Also supported | QNX 8.0 aarch64 targets (e.g. Raspberry Pi 4/5 quick-start images) |
| Toolchain | QNX SDP 8.0 `qcc` (GCC-based), variants `gcc_ntox86_64` / `gcc_ntoaarch64` |
| Host development | gcc 13 / clang on Linux, POSIX only |

### Build for QNX 8.0 (QEMU x86_64 target)

```sh
# 1. Get the free QNX Everywhere licence and install QNX SDP 8.0
#    (myQNX account required): https://www.qnx.com/getqnx
#    Install via the QNX Software Center, then load the environment:
source ~/qnx800/qnxsdp-env.sh

# 2. Cross-compile
make qnx            # produces build/rtlat-x86_64
# (for an aarch64 board: make qnx-aarch64)

# 3. Build a QEMU target image containing rtlat. In an empty directory,
#    declare the binary for the image data partition, then build:
mkdir -p qemu-image/local/snippets
echo "[uid=0 gid=0 perms=755] rtlat=$PWD/build/rtlat-x86_64" \
    > qemu-image/local/snippets/data_files.custom
cd qemu-image
mkqnximage --type=qemu --arch=x86_64 --noprompt

# 4. Boot the image headless (serial console; add --enable-kvm if your
#    host supports it):
qemu-system-x86_64 -nographic -serial mon:stdio -m 1G -smp 2 --cpu max \
    -drive file=output/disk-qemu.vmdk,if=ide,id=drv0 \
    -kernel output/ifs.bin \
    -netdev user,id=net0 -device virtio-net-pci,netdev=net0 \
    -object rng-random,filename=/dev/urandom,id=rng0 \
    -device virtio-rng-pci,rng=rng0

# 5. On the QNX target (root shell on the serial console, so SCHED_FIFO
#    can be applied):
/data/rtlat -n 10000 -p 1000 -P 50 -o /tmp/qnx-run.csv
/data/rtlat -n 10000 -p 100 -P 50
```

### Build & test on a Linux host (development / CI)

```sh
make host           # build/rtlat
make test           # unit tests for the statistics module
./build/rtlat -n 2000 -p 1000 -o results/host-run.csv
python3 tools/analyze.py results/host-run.csv
```

> Host note: on a general-purpose Linux VM without real-time privileges
> `SCHED_FIFO` cannot be applied (rtlat warns and measures anyway) and
> lateness is dominated by the non-RT host scheduler. The host build
> exists to develop and verify the tool; the meaningful numbers come
> from the QNX 8.0 target run shown in the demo video.

## Usage

```
rtlat [options]
  -n N        number of measurement iterations (default 10000)
  -p US       wake-up period in microseconds (default 1000)
  -P PRIO     SCHED_FIFO priority (default 50; needs privilege)
  -o FILE     write per-sample CSV (index,latency_ns) to FILE
  -q          quiet: print only the one-line summary
  -h          help
```

Measured output on the QNX 8.0.0 QEMU x86_64 target (full transcript in
`results/qemu-run.txt`, per-sample CSV in `results/qemu-run.csv`):

```
# /data/rtlat -n 10000 -p 1000 -P 50 -o /tmp/qnx-run.csv
rtlat: CLOCK_MONOTONIC resolution: 1000000 ns
rtlat: 10000 iterations, period 1000 us, SCHED_FIFO applied
  min    :      3.564 us
  mean   :   3682.974 us
  max    : 196796.813 us
  stddev :  13246.755 us
  jitter : 196793.249 us  (max - min)
  p50    :    644.856 us
  p99    :  67228.652 us
  p99.9  :  83330.686 us

Latency histogram (wake-up lateness):
     <=      1 us :        0
     1-     2 us :        0
     2-     5 us :        1
     5-    10 us :       12
    10-    20 us :       35
    20-    50 us :        7
    50-   100 us :      283 **
   100-   200 us :      863 ********
   200-   500 us :     2576 **************************
   500-  1000 us :     3913 ****************************************
      >   1000 us :     2310 ***********************
```

A second run at a 100 µs period gave min 8.706 µs, mean 3445.729 µs,
max 119704.117 µs, p50 902.734 µs, p99 67155.139 µs (see transcript).

> **Read these numbers correctly:** this run used QEMU **TCG emulation
> (no KVM)** on a shared host, so wake-up lateness is dominated by
> emulation and host scheduling, not by QNX. The run validates the
> tool end-to-end on QNX 8.0 — cross-compile, image, `SCHED_FIFO`,
> exact percentiles, CSV export, and host-analyzer agreement — it is
> not a hardware latency characterisation. On KVM or real hardware the
> same command produces the numbers that matter for a given target.

## Repository layout

```
src/rtlat.c        measurement program (target)
src/stats.c/.h     statistics module (exact percentiles, Welford variance)
test/test_stats.c  unit tests with hand-computed expected values
tools/analyze.py   host-side CSV analyzer (independent statistics check)
Makefile           host / test / qnx / qnx-aarch64 targets
results/           recorded runs (host development run included)
LICENSE            MIT
```

## How it was verified

- `make test` — statistics module unit tests (known data set 1..100 ns
  with hand-computed mean/variance/percentiles, unsorted input, empty
  input, capacity cap): **all passed** (gcc 13.3, `-Wall -Wextra`, no
  warnings).
- Host end-to-end run — 2,000 samples at a 1 ms period written to CSV;
  `tools/analyze.py` reproduced the C tool's min/mean/max/stddev/p99
  **exactly**, cross-validating both implementations.
- QNX 8.0.0 QEMU x86_64 run — image built with `mkqnximage` from SDP
  8.0, booted headless under QEMU 8.2.2 (TCG, no KVM on the host);
  `rtlat` ran on target with `SCHED_FIFO` applied at 1 ms and 100 µs
  periods, 10,000 samples each. The exported CSV (10,000 samples) was
  re-analysed on the host and `tools/analyze.py` reproduced the
  target's statistics **exactly**. Transcript and CSV:
  `results/qemu-run.txt`, `results/qemu-run.csv`.

## Licence

MIT — see `LICENSE`.

## Author

Created for the QNX Global Hackathon (submission period Nov 2 –
Dec 15, 2026). New project, written from scratch during the submission
period.
