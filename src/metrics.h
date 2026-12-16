/*
 * metrics.h - Image quality metrics and timing.
 */
#ifndef METRICS_H
#define METRICS_H

#include <stddef.h>
#include "image.h"

typedef struct {
    double mse;    /* mean squared error (gray levels^2)                 */
    double mae;    /* mean absolute error                                */
    double psnr;   /* 10 log10(MAX^2 / MSE) dB; +infinity when MSE == 0  */
    double ssim;   /* mean structural similarity (7x7 windows), -1..1    */
    int perfect;   /* 1 if the images are identical (MSE == 0)           */
} QualityMetrics;

/* Compare `test` against `reference`. Both must have the same size.
 * Mixed ranges use rounded 0..255 samples. Equal ranges keep the original MAX. Returns 1 on success. */
int metrics_compare(const Image *reference, const Image *test, QualityMetrics *m,
                    char *err, size_t errlen);

double metrics_mse(const Image *a, const Image *b);  /* sizes must match */
double metrics_psnr(double mse, int maxval);          /* HUGE_VAL if mse == 0 */
double metrics_ssim(const Image *a, const Image *b);  /* sizes must match */

/* Format a PSNR value; prints "inf (perfect reconstruction)" for MSE 0. */
void metrics_format_psnr(double psnr, char *buf, size_t n);

/* Monotonic wall-clock time in seconds (high resolution). */
double timer_seconds(void);

#endif
