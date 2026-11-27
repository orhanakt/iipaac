/*
 * intensity.h - Point (intensity) operations, statistics and histograms.
 *
 * Range policy: the image's own maxval M is preserved. Every result is
 * rounded and clamped to [0, M]. Histograms are always 256 bins over the
 * normalised range 0..255: a value v is counted in bin round(v*255/M).
 */
#ifndef INTENSITY_H
#define INTENSITY_H

#include <stddef.h>
#include "image.h"

typedef struct {
    unsigned long counts[256];  /* 256 bins, normalised 0..255 range */
    unsigned long total;        /* number of pixels counted          */
} Histogram;

typedef struct {
    int min;          /* minimum raw intensity       */
    int max;          /* maximum raw intensity       */
    double mean;      /* arithmetic mean             */
    double stddev;    /* population standard dev.    */
    double median;    /* median raw intensity        */
    double entropy;   /* Shannon entropy in bits     */
    int distinct;     /* number of distinct values   */
    size_t count;     /* number of pixels            */
} ImageStats;

/* Statistics (min, max, mean, stddev, median, entropy). */
void image_stats(const Image *img, ImageStats *st);

/* 256-bin histogram over the normalised range 0..255. */
void histogram_compute(const Image *img, Histogram *h);

/* Print a compact text bar chart of a histogram (grouped into `bars` bars). */
void histogram_print_ascii(const Histogram *h, int bars, int height);

/* out = M - v */
Image *intensity_negative(const Image *src, char *err, size_t errlen);

/* out = clamp(v + offset), offset in [-255, 255] */
Image *intensity_brightness(const Image *src, int offset, char *err, size_t errlen);

/* Linear contrast stretching. With low_pct = 0 and high_pct = 100 this is
 * the classic min-max stretch out = (v - min) * M / (max - min).
 * Otherwise lo/hi are the given percentiles (saturating stretch).
 * If hi == lo (constant image) the image is returned unchanged. */
Image *intensity_contrast_stretch(const Image *src, double low_pct, double high_pct,
                                  char *err, size_t errlen);

/* Binary thresholding: out = M if v >= t, else 0. t in [0, M]. */
Image *intensity_threshold(const Image *src, int t, char *err, size_t errlen);

/* Extension: Otsu's automatic threshold value (returned via *t_out) and
 * the thresholded image. */
int intensity_otsu_value(const Image *src);
Image *intensity_otsu(const Image *src, int *t_out, char *err, size_t errlen);

/* Extension: adaptive (local mean) thresholding.
 * out = M if v > mean_k(x,y) - c else 0, window k x k (odd 3..51). */
Image *intensity_adaptive_threshold(const Image *src, int k, int c, char *err, size_t errlen);

/* Histogram equalization:
 * out = round((cdf(v) - cdf_min) / (N - cdf_min) * M).
 * A constant image (N == cdf_min) is returned unchanged. */
Image *intensity_equalize(const Image *src, char *err, size_t errlen);

/* Extension: gamma correction out = M * (v/M)^gamma, gamma in (0, 10]. */
Image *intensity_gamma(const Image *src, double gamma, char *err, size_t errlen);

/* Extension: rescale values from [0, M] to [0, 255] and set maxval 255. */
Image *intensity_normalize(const Image *src, char *err, size_t errlen);

/* Extension: absolute difference |a - b| (same size and maxval needed). */
Image *intensity_abs_diff(const Image *a, const Image *b, int amplify,
                          char *err, size_t errlen);

#endif
