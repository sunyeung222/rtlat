/*
 * test_stats.c - unit tests for the rtlat statistics module.
 * Deterministic data with hand-computed expected values.
 * SPDX-License-Identifier: MIT
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "../src/stats.h"

static int failures = 0;

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                 \
        }                                                               \
    } while (0)

#define CHECK_CLOSE(got, want)                                          \
    do {                                                                \
        double g_ = (got), w_ = (want);                                 \
        if (fabs(g_ - w_) > 1e-6) {                                     \
            printf("FAIL %s:%d: %s = %.9f, want %.9f\n",                \
                   __FILE__, __LINE__, #got, g_, w_);                   \
            failures++;                                                 \
        }                                                               \
    } while (0)

int main(void)
{
    rtlat_stats_t st;
    int i;

    /* Samples 1..100 ns: min 1, max 100, mean 50.5,
     * population variance = (100^2 - 1) / 12 = 833.25,
     * stddev = sqrt(833.25) = 28.8665...
     * nearest-rank percentiles: p50 -> rank 50 -> 50,
     * p99 -> rank 99 -> 99, p100 -> 100, p0 -> 1. */
    if (rtlat_stats_init(&st, 100) != 0) {
        printf("FAIL: init\n");
        return 1;
    }
    for (i = 1; i <= 100; i++) {
        rtlat_stats_add(&st, i);
    }
    CHECK(rtlat_stats_count(&st) == 100);
    CHECK(rtlat_stats_min(&st) == 1);
    CHECK(rtlat_stats_max(&st) == 100);
    CHECK(rtlat_stats_jitter(&st) == 99);
    CHECK_CLOSE(rtlat_stats_mean(&st), 50.5);
    CHECK_CLOSE(rtlat_stats_stddev(&st), sqrt(833.25));
    CHECK(rtlat_stats_percentile(&st, 50.0) == 50);
    CHECK(rtlat_stats_percentile(&st, 99.0) == 99);
    CHECK(rtlat_stats_percentile(&st, 100.0) == 100);
    CHECK(rtlat_stats_percentile(&st, 0.0) == 1);
    rtlat_stats_free(&st);

    /* Unsorted input must give the same percentiles. */
    if (rtlat_stats_init(&st, 5) != 0) {
        printf("FAIL: init\n");
        return 1;
    }
    rtlat_stats_add(&st, 5000);
    rtlat_stats_add(&st, 1000);
    rtlat_stats_add(&st, 3000);
    rtlat_stats_add(&st, 2000);
    rtlat_stats_add(&st, 4000);
    CHECK(rtlat_stats_min(&st) == 1000);
    CHECK(rtlat_stats_max(&st) == 5000);
    CHECK(rtlat_stats_percentile(&st, 50.0) == 3000);
    CHECK(rtlat_stats_percentile(&st, 20.0) == 1000);
    rtlat_stats_free(&st);

    /* Empty accumulator: everything is 0, nothing crashes. */
    if (rtlat_stats_init(&st, 4) != 0) {
        printf("FAIL: init\n");
        return 1;
    }
    CHECK(rtlat_stats_count(&st) == 0);
    CHECK(rtlat_stats_min(&st) == 0);
    CHECK(rtlat_stats_max(&st) == 0);
    CHECK(rtlat_stats_percentile(&st, 99.0) == 0);
    CHECK_CLOSE(rtlat_stats_stddev(&st), 0.0);
    rtlat_stats_free(&st);

    /* Capacity cap: aggregates see all samples, store keeps the first N. */
    if (rtlat_stats_init(&st, 2) != 0) {
        printf("FAIL: init\n");
        return 1;
    }
    rtlat_stats_add(&st, 10);
    rtlat_stats_add(&st, 20);
    rtlat_stats_add(&st, 30);
    CHECK(rtlat_stats_count(&st) == 3);
    CHECK(rtlat_stats_max(&st) == 30);
    CHECK(st.stored == 2);
    rtlat_stats_free(&st);

    if (failures == 0) {
        printf("test_stats: ALL TESTS PASSED\n");
        return 0;
    }
    printf("test_stats: %d FAILURE(S)\n", failures);
    return 1;
}
