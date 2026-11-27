/*
 * intensity.c - Point operations, statistics and histograms.
 */
#include "intensity.h"
#include "filter.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* raw-value histogram (maxval+1 used bins) */
static void raw_histogram(const Image *img, unsigned long hist[256])
{
    size_t i, n = image_pixel_count(img);
    memset(hist, 0, 256 * sizeof(unsigned long));
    for (i = 0; i < n; i++) {
        hist[img->pixels[i]]++;
    }
}

static Image *clone_or_error(const Image *src, char *err, size_t errlen)
{
    Image *dst = image_clone(src);
    if (dst == NULL) {
        set_error(err, errlen, "out of memory");
    }
    return dst;
}

void image_stats(const Image *img, ImageStats *st)
{
    unsigned long hist[256];
    size_t n = image_pixel_count(img), half, acc;
    double sum = 0.0, sumsq = 0.0, var;
    int v, lower = -1, upper = -1;

    raw_histogram(img, hist);
    memset(st, 0, sizeof *st);
    st->count = n;
    st->min = -1;
    for (v = 0; v < 256; v++) {
        if (hist[v] == 0) {
            continue;
        }
        if (st->min < 0) {
            st->min = v;
        }
        st->max = v;
        st->distinct++;
        sum += (double)v * (double)hist[v];
        sumsq += (double)v * (double)v * (double)hist[v];
        {
            double p = (double)hist[v] / (double)n;
            st->entropy -= p * (log(p) / log(2.0));
        }
    }
    st->mean = sum / (double)n;
    var = sumsq / (double)n - st->mean * st->mean;
    st->stddev = var > 0.0 ? sqrt(var) : 0.0;  /* constant image -> 0 */
    if (st->entropy < 0.0) {
        st->entropy = 0.0;
    }

    /* median: average of the two middle elements for even counts */
    half = n / 2;
    acc = 0;
    for (v = 0; v < 256; v++) {
        acc += hist[v];
        if (lower < 0 && acc >= (n % 2 == 0 ? half : half + 1)) {
            lower = v;
        }
        if (upper < 0 && acc >= half + 1) {
            upper = v;
            break;
        }
    }
    if (lower < 0) lower = st->max;
    if (upper < 0) upper = st->max;
    st->median = (n % 2 == 0) ? (lower + upper) / 2.0 : (double)upper;
}

void histogram_compute(const Image *img, Histogram *h)
{
    size_t i, n = image_pixel_count(img);
    int map[256], v;
    memset(h, 0, sizeof *h);
    for (v = 0; v < 256; v++) {
        int scaled = (v * 255 + img->maxval / 2) / img->maxval;
        map[v] = scaled > 255 ? 255 : scaled;
    }
    for (i = 0; i < n; i++) {
        h->counts[map[img->pixels[i]]]++;
    }
    h->total = (unsigned long)n;
}

void histogram_print_ascii(const Histogram *h, int bars, int height)
{
    unsigned long groups[256];
    unsigned long peak = 0;
    int per, b, r, i;
    if (bars < 8) bars = 8;
    if (bars > 128) bars = 128;
    if (height < 4) height = 4;
    per = (256 + bars - 1) / bars;
    bars = (256 + per - 1) / per;
    for (b = 0; b < bars; b++) {
        groups[b] = 0;
        for (i = b * per; i < (b + 1) * per && i < 256; i++) {
            groups[b] += h->counts[i];
        }
        if (groups[b] > peak) {
            peak = groups[b];
        }
    }
    if (peak == 0) {
        printf("  (empty histogram)\n");
        return;
    }
    for (r = height; r >= 1; r--) {
        printf("  |");
        for (b = 0; b < bars; b++) {
            double level = (double)groups[b] * height / (double)peak;
            putchar(level >= r ? '#' : (level >= r - 0.5 ? '.' : ' '));
        }
        putchar('\n');
    }
    printf("  +");
    for (b = 0; b < bars; b++) {
        putchar('-');
    }
    printf("\n   0%*s255   (each column = %d bins, peak column = %lu pixels)\n",
           bars - 4, "", per, peak);
}

Image *intensity_negative(const Image *src, char *err, size_t errlen)
{
    Image *dst = clone_or_error(src, err, errlen);
    size_t i, n;
    if (dst == NULL) {
        return NULL;
    }
    n = image_pixel_count(dst);
    for (i = 0; i < n; i++) {
        dst->pixels[i] = (unsigned char)(src->maxval - src->pixels[i]);
    }
    return dst;
}

Image *intensity_brightness(const Image *src, int offset, char *err, size_t errlen)
{
    Image *dst;
    size_t i, n;
    if (offset < -255 || offset > 255) {
        set_error(err, errlen, "brightness offset must be within -255..255");
        return NULL;
    }
    dst = clone_or_error(src, err, errlen);
    if (dst == NULL) {
        return NULL;
    }
    n = image_pixel_count(dst);
    for (i = 0; i < n; i++) {
        dst->pixels[i] = (unsigned char)clamp_int(src->pixels[i] + offset, 0, src->maxval);
    }
    return dst;
}

/* smallest value v such that at least pct% of pixels are <= v */
static int percentile_value(const unsigned long hist[256], size_t n, double pct)
{
    double target = pct / 100.0 * (double)n;
    unsigned long acc = 0;
    int v;
    if (target < 1.0) target = 1.0;
    for (v = 0; v < 256; v++) {
        acc += hist[v];
        if ((double)acc >= target - 1e-9) {
            return v;
        }
    }
    return 255;
}

Image *intensity_contrast_stretch(const Image *src, double low_pct, double high_pct,
                                  char *err, size_t errlen)
{
    unsigned long hist[256];
    Image *dst;
    size_t i, n = image_pixel_count(src);
    int lo, hi, v;
    unsigned char lut[256];

    if (low_pct < 0.0 || high_pct > 100.0 || low_pct >= high_pct) {
        set_error(err, errlen, "percentiles must satisfy 0 <= low < high <= 100");
        return NULL;
    }
    raw_histogram(src, hist);
    if (low_pct <= 0.0) {
        for (lo = 0; lo < 255 && hist[lo] == 0; lo++) {
        }
    } else {
        lo = percentile_value(hist, n, low_pct);
    }
    if (high_pct >= 100.0) {
        for (hi = 255; hi > 0 && hist[hi] == 0; hi--) {
        }
    } else {
        hi = percentile_value(hist, n, high_pct);
    }
    dst = clone_or_error(src, err, errlen);
    if (dst == NULL) {
        return NULL;
    }
    if (hi <= lo) {
        /* constant (or nearly constant) image: nothing to stretch, and
           dividing by (hi - lo) would be a division by zero */
        return dst;
    }
    for (v = 0; v < 256; v++) {
        lut[v] = clamp_round((double)(v - lo) * src->maxval / (double)(hi - lo), src->maxval);
    }
    for (i = 0; i < n; i++) {
        dst->pixels[i] = lut[src->pixels[i]];
    }
    return dst;
}

Image *intensity_threshold(const Image *src, int t, char *err, size_t errlen)
{
    Image *dst;
    size_t i, n;
    if (t < 0 || t > src->maxval) {
        set_error(err, errlen, "threshold must be within 0..%d", src->maxval);
        return NULL;
    }
    dst = clone_or_error(src, err, errlen);
    if (dst == NULL) {
        return NULL;
    }
    n = image_pixel_count(dst);
    for (i = 0; i < n; i++) {
        dst->pixels[i] = (unsigned char)(src->pixels[i] >= t ? src->maxval : 0);
    }
    return dst;
}

int intensity_otsu_value(const Image *src)
{
    unsigned long hist[256];
    double total = (double)image_pixel_count(src), sum_all = 0.0;
    double w0 = 0.0, sum0 = 0.0, best = -1.0;
    int v, best_t = 0;
    raw_histogram(src, hist);
    for (v = 0; v <= src->maxval; v++) {
        sum_all += (double)v * (double)hist[v];
    }
    for (v = 0; v <= src->maxval; v++) {
        double w1, m0, m1, between;
        w0 += (double)hist[v];
        sum0 += (double)v * (double)hist[v];
        w1 = total - w0;
        if (w0 <= 0.0 || w1 <= 0.0) {
            continue;   /* avoids division by zero (also constant images) */
        }
        m0 = sum0 / w0;
        m1 = (sum_all - sum0) / w1;
        between = w0 * w1 * (m0 - m1) * (m0 - m1);
        if (between > best) {
            best = between;
            best_t = v;
        }
    }
    if (best < 0.0) {
        /* constant image: put the threshold at the single value so the
           image becomes uniformly white (v >= t) */
        return src->pixels[0];
    }
    /* class 0 is v <= best_t, so binary rule "v >= t" uses best_t + 1 */
    return best_t + 1 > src->maxval ? src->maxval : best_t + 1;
}

Image *intensity_otsu(const Image *src, int *t_out, char *err, size_t errlen)
{
    int t = intensity_otsu_value(src);
    if (t_out != NULL) {
        *t_out = t;
    }
    return intensity_threshold(src, t, err, errlen);
}

Image *intensity_adaptive_threshold(const Image *src, int k, int c, char *err, size_t errlen)
{
    double *mean;
    Image *dst;
    size_t i, n = image_pixel_count(src);
    if (k < 3 || k > 51 || k % 2 == 0) {
        set_error(err, errlen, "adaptive window must be odd and within 3..51");
        return NULL;
    }
    if (c < -255 || c > 255) {
        set_error(err, errlen, "adaptive constant C must be within -255..255");
        return NULL;
    }
    mean = (double *)malloc(n * sizeof(double));
    if (mean == NULL) {
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    filter_box_mean_double(src, k, mean);
    dst = image_create(src->width, src->height, src->maxval);
    if (dst == NULL) {
        free(mean);
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    for (i = 0; i < n; i++) {
        dst->pixels[i] = (unsigned char)((double)src->pixels[i] > mean[i] - c ? src->maxval : 0);
    }
    free(mean);
    return dst;
}

Image *intensity_equalize(const Image *src, char *err, size_t errlen)
{
    unsigned long hist[256], cdf[256], cdf_min = 0;
    unsigned char lut[256];
    Image *dst;
    size_t i, n = image_pixel_count(src);
    int v;
    raw_histogram(src, hist);
    cdf[0] = hist[0];
    for (v = 1; v < 256; v++) {
        cdf[v] = cdf[v - 1] + hist[v];
    }
    for (v = 0; v < 256; v++) {
        if (hist[v] != 0) {
            cdf_min = cdf[v];
            break;
        }
    }
    dst = clone_or_error(src, err, errlen);
    if (dst == NULL) {
        return NULL;
    }
    if ((unsigned long)n == cdf_min) {
        return dst;   /* constant image: denominator would be zero */
    }
    for (v = 0; v < 256; v++) {
        double num = cdf[v] >= cdf_min ? (double)(cdf[v] - cdf_min) : 0.0;
        lut[v] = clamp_round(num * src->maxval / (double)((unsigned long)n - cdf_min), src->maxval);
    }
    for (i = 0; i < n; i++) {
        dst->pixels[i] = lut[src->pixels[i]];
    }
    return dst;
}

Image *intensity_gamma(const Image *src, double gamma, char *err, size_t errlen)
{
    unsigned char lut[256];
    Image *dst;
    size_t i, n;
    int v;
    if (!(gamma > 0.0) || gamma > 10.0) {
        set_error(err, errlen, "gamma must be in the range (0, 10]");
        return NULL;
    }
    for (v = 0; v < 256; v++) {
        double x = v > src->maxval ? 1.0 : (double)v / src->maxval;
        lut[v] = clamp_round(pow(x, gamma) * src->maxval, src->maxval);
    }
    dst = clone_or_error(src, err, errlen);
    if (dst == NULL) {
        return NULL;
    }
    n = image_pixel_count(dst);
    for (i = 0; i < n; i++) {
        dst->pixels[i] = lut[src->pixels[i]];
    }
    return dst;
}

Image *intensity_normalize(const Image *src, char *err, size_t errlen)
{
    Image *dst = image_create(src->width, src->height, 255);
    size_t i, n;
    if (dst == NULL) {
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    n = image_pixel_count(src);
    for (i = 0; i < n; i++) {
        dst->pixels[i] = clamp_round((double)src->pixels[i] * 255.0 / src->maxval, 255);
    }
    return dst;
}

Image *intensity_abs_diff(const Image *a, const Image *b, int amplify,
                          char *err, size_t errlen)
{
    Image *dst;
    size_t i, n;
    if (a->width != b->width || a->height != b->height) {
        set_error(err, errlen, "images differ in size (%dx%d vs %dx%d)",
                  a->width, a->height, b->width, b->height);
        return NULL;
    }
    if (amplify < 1) {
        amplify = 1;
    }
    dst = image_create(a->width, a->height, a->maxval > b->maxval ? a->maxval : b->maxval);
    if (dst == NULL) {
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    n = image_pixel_count(a);
    for (i = 0; i < n; i++) {
        int d = abs((int)a->pixels[i] - (int)b->pixels[i]) * amplify;
        dst->pixels[i] = (unsigned char)clamp_int(d, 0, dst->maxval);
    }
    return dst;
}
