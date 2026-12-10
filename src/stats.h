/*
 * stats.h - Descriptive statistics and the paired-difference test used to
 * decide the experiment's hypotheses. Kept separate from experiment.c so
 * that every formula can be checked with hand-calculated tests.
 */
#ifndef STATS_H
#define STATS_H

typedef struct {
    int n;          /* number of values used                       */
    double mean;    /* arithmetic mean (-1 if n == 0)              */
    double sd;      /* SAMPLE standard deviation, divisor n - 1    */
} Stat;

/* Mean and sample standard deviation of v[0..n-1]. With skip_negative,
 * negative values mean "not available" and are left out. */
Stat stats_describe(const double *v, int n, int skip_negative);

/* Two-sided 95% critical value of Student's t distribution with df
 * degrees of freedom (exact table for df 1..30, 1.96 above). */
double stats_t_critical95(int df);

/* 95% confidence interval of the mean: mean -+ t(n-1) * sd / sqrt(n).
 * For n < 2 the interval collapses to the mean. */
void stats_ci95(Stat s, double *lo, double *hi);

/* Verdict for a hypothesis about a paired difference A - B whose 95%
 * confidence interval is [lo, hi]:
 *   expect = +1  (A > B predicted)  -> "supported" if lo > 0,
 *                                      "contradicted" if hi < 0,
 *                                      otherwise "inconclusive";
 *   expect = -1  (A < B predicted)  -> mirror image;
 *   expect =  0  (no prediction)    -> "no prediction (...)" with the
 *                                      direction that was observed.
 * n == 0 gives "no data". */
const char *stats_verdict(int n, double lo, double hi, int expect);

#endif
