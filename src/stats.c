/*
 * stats.c - see stats.h.
 * SPDX-License-Identifier: MIT
 */
#include "stats.h"

#include <math.h>
#include <stdlib.h>

int rtlat_stats_init(rtlat_stats_t *s, uint64_t capacity)
{
    s->count = 0;
    s->stored = 0;
    s->capacity = capacity;
    s->min_ns = 0;
    s->max_ns = 0;
    s->mean_ns = 0.0;
    s->m2 = 0.0;
    s->sorted_valid = 0;
    s->samples = NULL;
    if (capacity > 0) {
        s->samples = (int64_t *)malloc((size_t)capacity * sizeof(int64_t));
        if (s->samples == NULL) {
            return -1;
        }
    }
    return 0;
}

void rtlat_stats_free(rtlat_stats_t *s)
{
    free(s->samples);
    s->samples = NULL;
    s->stored = 0;
    s->capacity = 0;
}

void rtlat_stats_add(rtlat_stats_t *s, int64_t value_ns)
{
    double delta;

    if (s->count == 0 || value_ns < s->min_ns) {
        s->min_ns = value_ns;
    }
    if (s->count == 0 || value_ns > s->max_ns) {
        s->max_ns = value_ns;
    }
    s->count++;

    /* Welford's online algorithm for a numerically stable mean/variance. */
    delta = (double)value_ns - s->mean_ns;
    s->mean_ns += delta / (double)s->count;
    s->m2 += delta * ((double)value_ns - s->mean_ns);

    if (s->stored < s->capacity) {
        s->samples[s->stored++] = value_ns;
        s->sorted_valid = 0;
    }
}

uint64_t rtlat_stats_count(const rtlat_stats_t *s)
{
    return s->count;
}

int64_t rtlat_stats_min(const rtlat_stats_t *s)
{
    return s->count ? s->min_ns : 0;
}

int64_t rtlat_stats_max(const rtlat_stats_t *s)
{
    return s->count ? s->max_ns : 0;
}

double rtlat_stats_mean(const rtlat_stats_t *s)
{
    return s->count ? s->mean_ns : 0.0;
}

double rtlat_stats_stddev(const rtlat_stats_t *s)
{
    if (s->count == 0) {
        return 0.0;
    }
    return sqrt(s->m2 / (double)s->count);
}

int64_t rtlat_stats_jitter(const rtlat_stats_t *s)
{
    return s->count ? (s->max_ns - s->min_ns) : 0;
}

static int cmp_i64(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a;
    int64_t y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

int64_t rtlat_stats_percentile(rtlat_stats_t *s, double p)
{
    uint64_t rank;

    if (s->stored == 0) {
        return 0;
    }
    if (!s->sorted_valid) {
        qsort(s->samples, (size_t)s->stored, sizeof(int64_t), cmp_i64);
        s->sorted_valid = 1;
    }
    if (p <= 0.0) {
        return s->samples[0];
    }
    if (p >= 100.0) {
        return s->samples[s->stored - 1];
    }
    /* Nearest-rank: rank = ceil(p/100 * N), 1-based. */
    rank = (uint64_t)ceil((p / 100.0) * (double)s->stored);
    if (rank < 1) {
        rank = 1;
    }
    if (rank > s->stored) {
        rank = s->stored;
    }
    return s->samples[rank - 1];
}
