/*
 * stats.h - streaming latency statistics with exact percentiles.
 *
 * Samples are stored so that percentiles are exact (not estimated).
 * The caller chooses a capacity up front; when the store is full the
 * streaming aggregates (count/min/max/mean/variance) keep updating but
 * no further samples are retained for percentile computation.
 *
 * Part of rtlat - Real-Time Latency & Jitter Analyzer for QNX 8.0.
 * SPDX-License-Identifier: MIT
 */
#ifndef RTLAT_STATS_H
#define RTLAT_STATS_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint64_t count;        /* total samples seen                     */
    uint64_t stored;       /* samples retained for percentiles       */
    uint64_t capacity;     /* max samples retained                   */
    int64_t  min_ns;
    int64_t  max_ns;
    double   mean_ns;      /* Welford running mean                   */
    double   m2;           /* Welford sum of squared deviations      */
    int64_t *samples;      /* retained samples (unsorted)            */
    int      sorted_valid; /* internal: samples[] sorted in place    */
} rtlat_stats_t;

/* Initialise a stats accumulator retaining up to `capacity` samples.
 * Returns 0 on success, -1 on allocation failure. */
int  rtlat_stats_init(rtlat_stats_t *s, uint64_t capacity);
void rtlat_stats_free(rtlat_stats_t *s);
void rtlat_stats_add(rtlat_stats_t *s, int64_t value_ns);

uint64_t rtlat_stats_count(const rtlat_stats_t *s);
int64_t  rtlat_stats_min(const rtlat_stats_t *s);
int64_t  rtlat_stats_max(const rtlat_stats_t *s);
double   rtlat_stats_mean(const rtlat_stats_t *s);
/* Population standard deviation (ns). */
double   rtlat_stats_stddev(const rtlat_stats_t *s);
/* Jitter defined as max - min (ns). */
int64_t  rtlat_stats_jitter(const rtlat_stats_t *s);
/* Exact percentile of the retained samples, p in [0,100].
 * Uses the nearest-rank method. Returns 0 when no samples are stored. */
int64_t  rtlat_stats_percentile(rtlat_stats_t *s, double p);

#endif /* RTLAT_STATS_H */
