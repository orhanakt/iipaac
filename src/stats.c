/*
 * stats.c - Mean, sample standard deviation, Student-t confidence
 * intervals and hypothesis verdicts (see stats.h).
 */
#include "stats.h"

#include <math.h>

Stat stats_describe(const double *v, int n, int skip_negative)
{
    Stat s;
    int i;
    double sum = 0.0, sq = 0.0;
    s.n = 0;
    for (i = 0; i < n; i++) {
        if (skip_negative && v[i] < 0.0) continue;
        sum += v[i];
        s.n++;
    }
    s.mean = s.n > 0 ? sum / s.n : -1.0;
    for (i = 0; i < n; i++) {
        if (skip_negative && v[i] < 0.0) continue;
        sq += (v[i] - s.mean) * (v[i] - s.mean);
    }
    s.sd = s.n > 1 ? sqrt(sq / (s.n - 1)) : 0.0;
    return s;
}

double stats_t_critical95(int df)
{
    static const double t[30] = {
        12.706, 4.303, 3.182, 2.776, 2.571, 2.447, 2.365, 2.306, 2.262, 2.228,
        2.201, 2.179, 2.160, 2.145, 2.131, 2.120, 2.110, 2.101, 2.093, 2.086,
        2.080, 2.074, 2.069, 2.064, 2.060, 2.056, 2.052, 2.048, 2.045, 2.042
    };
    if (df < 1) return 0.0;
    if (df <= 30) return t[df - 1];
    return 1.96;   /* normal approximation for large samples */
}

void stats_ci95(Stat s, double *lo, double *hi)
{
    double half = s.n > 1 ? stats_t_critical95(s.n - 1) * s.sd / sqrt((double)s.n) : 0.0;
    *lo = s.mean - half;
    *hi = s.mean + half;
}

const char *stats_verdict(int n, double lo, double hi, int expect)
{
    if (n == 0) {
        return "no data";
    }
    if (expect == 0) {
        return lo > 0.0 ? "no prediction (A > B)"
                        : (hi < 0.0 ? "no prediction (A < B)" : "no prediction (no clear difference)");
    }
    if (expect > 0 ? lo > 0.0 : hi < 0.0) {
        return "supported";
    }
    if (expect > 0 ? hi < 0.0 : lo > 0.0) {
        return "contradicted";
    }
    return "inconclusive";
}
