/*
 * filter.h - Spatial (neighbourhood) filters.
 *
 * Boundary policy (used by EVERY filter in this file): REPLICATION.
 * A neighbour outside the image takes the value of the nearest border
 * pixel (coordinates are clamped). Thus images smaller than the
 * neighbourhood (even 1x1) are processed correctly.
 *
 * All filters read from the unchanged source image and write to a
 * separate, newly allocated destination image.
 */
#ifndef FILTER_H
#define FILTER_H

#include <stddef.h>
#include "image.h"

#define FILTER_MIN_K 3
#define FILTER_MAX_K 15

/* 1 if k is an accepted neighbourhood size (odd, 3..15). */
int filter_size_ok(int k);

/* Mean (average) filter: out = round(sum of k*k neighbours / (k*k)). */
Image *filter_mean(const Image *src, int k, char *err, size_t errlen);

/* Gaussian filter with standard deviation sigma > 0. The k x k kernel
 * w(i,j) = exp(-(i^2+j^2)/(2 sigma^2)) is normalised to sum 1. */
Image *filter_gaussian(const Image *src, int k, double sigma, char *err, size_t errlen);

/* Median filter: middle value of the sorted k*k neighbourhood. */
Image *filter_median(const Image *src, int k, char *err, size_t errlen);

/* Sliding histogram median and adaptive median (3..max_k in odd steps). */
Image *filter_median_fast(const Image *src, int k, char *err, size_t errlen);
Image *filter_median_adaptive(const Image *src, int max_k, char *err, size_t errlen);

/* Extension: morphological erosion (min) / dilation (max). */
Image *filter_min(const Image *src, int k, char *err, size_t errlen);
Image *filter_max(const Image *src, int k, char *err, size_t errlen);

/* Extension: unsharp masking  out = v + amount * (v - gaussian(v)). */
Image *filter_unsharp(const Image *src, int k, double sigma, double amount,
                      char *err, size_t errlen);

/* Build the normalised 2-D Gaussian kernel (k*k doubles, row-major).
 * Returns 1 on success. */
int filter_gaussian_kernel(int k, double sigma, double *kernel);

/* Gaussian smoothing of a double buffer (separable, replicate border).
 * Used by Canny. src and dst may not overlap. Returns 1 on success. */
int filter_gaussian_double(const double *src, double *dst, int w, int h,
                           int k, double sigma);

/* Box mean of an image into a double buffer (replicate border). */
int filter_box_mean_double(const Image *src, int k, double *out);

#endif
