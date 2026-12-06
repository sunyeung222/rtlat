#!/usr/bin/env python3
"""Host-side analyzer for rtlat CSV output.

Reads a CSV produced by `rtlat -o FILE` (columns: index,latency_ns) and
prints summary statistics plus an ASCII histogram. Pure standard
library; works with any Python 3.8+.

Usage: python3 tools/analyze.py results/run.csv
SPDX-License-Identifier: MIT
"""

import csv
import math
import statistics
import sys

BUCKETS_US = [1, 2, 5, 10, 20, 50, 100, 200, 500, 1000]


def percentile(sorted_vals, p):
    """Nearest-rank percentile of an already-sorted list."""
    if not sorted_vals:
        return 0
    rank = math.ceil(p / 100.0 * len(sorted_vals))
    rank = min(max(rank, 1), len(sorted_vals))
    return sorted_vals[rank - 1]


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    lat = []
    with open(argv[1], newline="") as fh:
        reader = csv.DictReader(fh)
        for row in reader:
            lat.append(int(row["latency_ns"]))
    if not lat:
        print("analyze.py: no samples in file")
        return 1

    lat.sort()
    us = [v / 1000.0 for v in lat]
    print(f"samples : {len(lat)}")
    print(f"min     : {min(us):10.3f} us")
    print(f"mean    : {statistics.fmean(us):10.3f} us")
    print(f"max     : {max(us):10.3f} us")
    print(f"stddev  : {statistics.pstdev(us):10.3f} us")
    print(f"jitter  : {max(us) - min(us):10.3f} us  (max - min)")
    print(f"p50     : {percentile(lat, 50) / 1000.0:10.3f} us")
    print(f"p99     : {percentile(lat, 99) / 1000.0:10.3f} us")
    print(f"p99.9   : {percentile(lat, 99.9) / 1000.0:10.3f} us")

    counts = [0] * (len(BUCKETS_US) + 1)
    for v in us:
        for i, bound in enumerate(BUCKETS_US):
            if v <= bound:
                counts[i] += 1
                break
        else:
            counts[-1] += 1
    peak = max(counts) or 1
    print("\nLatency histogram:")
    labels = []
    prev = 0.0
    for bound in BUCKETS_US:
        labels.append(f"{prev:6.0f}-{bound:<6.0f} us")
        prev = float(bound)
    labels.append(f"     > {BUCKETS_US[-1]:<6.0f} us")
    labels[0] = f"    <= {BUCKETS_US[0]:<6.0f} us"
    for label, c in zip(labels, counts):
        bar = "*" * int(c * 40 / peak)
        print(f"{label} : {c:8d} {bar}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
