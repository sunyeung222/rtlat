/*
 * rtlat - Real-Time Latency & Jitter Analyzer for QNX 8.0
 *
 * Measures the wake-up latency of a periodic real-time loop: a thread
 * sleeps until an absolute deadline with clock_nanosleep(TIMER_ABSTIME)
 * and records how late (or early) each wake-up is relative to the
 * scheduled instant. The run is summarised with min / mean / max,
 * standard deviation, exact percentiles and a latency histogram, and
 * can be dumped to CSV for host-side analysis (tools/analyze.py).
 *
 * Why this matters: on a real-time OS the worst case, not the average,
 * decides whether a control loop, a medical device or a robot meets
 * its deadline. rtlat gives developers on QNX 8.0 a small, dependency-
 * free tool to quantify that worst case on their actual target -
 * including the QNX 8.0 QEMU x86_64 target, so no hardware is needed.
 *
 * Pure POSIX (clock_gettime / clock_nanosleep / pthread scheduling),
 * so the same source builds and runs on QNX 8.0 (qcc) and on a Linux
 * host (gcc) for development and CI.
 *
 * SPDX-License-Identifier: MIT
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "stats.h"

#define RTLAT_DEFAULT_ITERATIONS 10000u
#define RTLAT_DEFAULT_PERIOD_US  1000u
#define RTLAT_DEFAULT_PRIORITY   50

static int64_t ts_to_ns(const struct timespec *ts)
{
    return (int64_t)ts->tv_sec * 1000000000LL + (int64_t)ts->tv_nsec;
}

static struct timespec ns_to_ts(int64_t ns)
{
    struct timespec ts;
    ts.tv_sec = (time_t)(ns / 1000000000LL);
    ts.tv_nsec = (long)(ns % 1000000000LL);
    return ts;
}

static void usage(const char *prog)
{
    fprintf(stderr,
        "Usage: %s [options]\n"
        "  -n N        number of measurement iterations (default %u)\n"
        "  -p US       wake-up period in microseconds (default %u)\n"
        "  -P PRIO     SCHED_FIFO priority for the measurement thread\n"
        "              (default %d; needs privilege, degrades gracefully)\n"
        "  -o FILE     write per-sample CSV (index,latency_ns) to FILE\n"
        "  -q          quiet: print only the one-line summary\n"
        "  -h          this help\n",
        prog, RTLAT_DEFAULT_ITERATIONS, RTLAT_DEFAULT_PERIOD_US,
        RTLAT_DEFAULT_PRIORITY);
}

/* Histogram bucket upper bounds in nanoseconds (last bucket is overflow). */
static const int64_t kBucketsNs[] = {
    1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000
};
#define N_BUCKETS (sizeof(kBucketsNs) / sizeof(kBucketsNs[0]) + 1)

static void print_histogram(const rtlat_stats_t *st)
{
    uint64_t counts[N_BUCKETS];
    uint64_t i;
    size_t b;
    uint64_t peak = 0;

    memset(counts, 0, sizeof(counts));
    for (i = 0; i < st->stored; i++) {
        int64_t v = st->samples[i];
        size_t idx = N_BUCKETS - 1;
        for (b = 0; b < N_BUCKETS - 1; b++) {
            if (v <= kBucketsNs[b]) {
                idx = b;
                break;
            }
        }
        counts[idx]++;
        if (counts[idx] > peak) {
            peak = counts[idx];
        }
    }

    printf("\nLatency histogram (wake-up lateness):\n");
    for (b = 0; b < N_BUCKETS; b++) {
        char bar[41];
        size_t stars = 0;
        if (peak > 0) {
            stars = (size_t)((counts[b] * 40u) / peak);
        }
        memset(bar, '*', stars);
        bar[stars] = '\0';
        if (b == 0) {
            printf("     <= %6.0f us : %8" PRIu64 " %s\n",
                   (double)kBucketsNs[0] / 1000.0, counts[b], bar);
        } else if (b < N_BUCKETS - 1) {
            printf("%6.0f-%6.0f us : %8" PRIu64 " %s\n",
                   (double)kBucketsNs[b - 1] / 1000.0,
                   (double)kBucketsNs[b] / 1000.0, counts[b], bar);
        } else {
            printf("      > %6.0f us : %8" PRIu64 " %s\n",
                   (double)kBucketsNs[N_BUCKETS - 2] / 1000.0, counts[b], bar);
        }
    }
}

static int try_raise_priority(int prio)
{
    struct sched_param sp;
    int rc;

    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = prio;
    rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    if (rc != 0) {
        fprintf(stderr,
                "rtlat: warning: could not set SCHED_FIFO priority %d (%s); "
                "measuring at the default scheduling policy\n",
                prio, strerror(rc));
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    uint32_t iterations = RTLAT_DEFAULT_ITERATIONS;
    uint32_t period_us = RTLAT_DEFAULT_PERIOD_US;
    int priority = RTLAT_DEFAULT_PRIORITY;
    const char *csv_path = NULL;
    int quiet = 0;
    int opt;

    rtlat_stats_t st;
    struct timespec res;
    struct timespec start_ts;
    int64_t period_ns;
    int64_t next_ns;
    uint32_t i;
    FILE *csv = NULL;
    int prio_applied;

    while ((opt = getopt(argc, argv, "n:p:P:o:qh")) != -1) {
        switch (opt) {
        case 'n': iterations = (uint32_t)strtoul(optarg, NULL, 10); break;
        case 'p': period_us = (uint32_t)strtoul(optarg, NULL, 10); break;
        case 'P': priority = atoi(optarg); break;
        case 'o': csv_path = optarg; break;
        case 'q': quiet = 1; break;
        case 'h': usage(argv[0]); return 0;
        default:  usage(argv[0]); return 2;
        }
    }
    if (iterations == 0 || period_us == 0) {
        fprintf(stderr, "rtlat: iterations and period must be > 0\n");
        return 2;
    }

    if (rtlat_stats_init(&st, iterations) != 0) {
        fprintf(stderr, "rtlat: out of memory for %u samples\n", iterations);
        return 1;
    }

    if (csv_path != NULL) {
        csv = fopen(csv_path, "w");
        if (csv == NULL) {
            fprintf(stderr, "rtlat: cannot open %s: %s\n",
                    csv_path, strerror(errno));
            rtlat_stats_free(&st);
            return 1;
        }
        fprintf(csv, "index,latency_ns\n");
    }

    prio_applied = (try_raise_priority(priority) == 0);

    if (clock_getres(CLOCK_MONOTONIC, &res) == 0 && !quiet) {
        printf("rtlat: CLOCK_MONOTONIC resolution: %" PRId64 " ns\n",
               ts_to_ns(&res));
    }

    period_ns = (int64_t)period_us * 1000LL;

    /* Settle on the first absolute deadline one period from now. */
    clock_gettime(CLOCK_MONOTONIC, &start_ts);
    next_ns = ts_to_ns(&start_ts) + period_ns;

    for (i = 0; i < iterations; i++) {
        struct timespec deadline = ns_to_ts(next_ns);
        struct timespec now;
        int64_t latency;
        int rc;

        do {
            rc = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME,
                                 &deadline, NULL);
        } while (rc == EINTR);
        if (rc != 0) {
            fprintf(stderr, "rtlat: clock_nanosleep failed: %s\n",
                    strerror(rc));
            if (csv) fclose(csv);
            rtlat_stats_free(&st);
            return 1;
        }

        clock_gettime(CLOCK_MONOTONIC, &now);
        latency = ts_to_ns(&now) - next_ns;
        rtlat_stats_add(&st, latency);
        if (csv) {
            fprintf(csv, "%u,%" PRId64 "\n", i, latency);
        }

        next_ns += period_ns;
        /* If we fell behind by more than one period (heavy load or a
         * suspended VM), re-base instead of bursting to catch up. */
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (next_ns < ts_to_ns(&now)) {
            next_ns = ts_to_ns(&now) + period_ns;
        }
    }

    if (csv) {
        fclose(csv);
    }

    if (!quiet) {
        printf("rtlat: %u iterations, period %u us, SCHED_FIFO %s\n",
               iterations, period_us,
               prio_applied ? "applied" : "not applied");
        printf("  min    : %10.3f us\n", rtlat_stats_min(&st) / 1000.0);
        printf("  mean   : %10.3f us\n", rtlat_stats_mean(&st) / 1000.0);
        printf("  max    : %10.3f us\n", rtlat_stats_max(&st) / 1000.0);
        printf("  stddev : %10.3f us\n", rtlat_stats_stddev(&st) / 1000.0);
        printf("  jitter : %10.3f us  (max - min)\n",
               rtlat_stats_jitter(&st) / 1000.0);
        printf("  p50    : %10.3f us\n",
               rtlat_stats_percentile(&st, 50.0) / 1000.0);
        printf("  p99    : %10.3f us\n",
               rtlat_stats_percentile(&st, 99.0) / 1000.0);
        printf("  p99.9  : %10.3f us\n",
               rtlat_stats_percentile(&st, 99.9) / 1000.0);
        print_histogram(&st);
    } else {
        printf("iterations=%" PRIu64 " min_us=%.3f mean_us=%.3f max_us=%.3f "
               "stddev_us=%.3f jitter_us=%.3f p99_us=%.3f\n",
               rtlat_stats_count(&st),
               rtlat_stats_min(&st) / 1000.0,
               rtlat_stats_mean(&st) / 1000.0,
               rtlat_stats_max(&st) / 1000.0,
               rtlat_stats_stddev(&st) / 1000.0,
               rtlat_stats_jitter(&st) / 1000.0,
               rtlat_stats_percentile(&st, 99.0) / 1000.0);
    }

    rtlat_stats_free(&st);
    return 0;
}
