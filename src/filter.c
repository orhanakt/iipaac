/*
 * filter.c - Mean, Gaussian, median and morphological filters.
 * Boundary policy: replication (see filter.h).
 */
#include "filter.h"
#include "util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int filter_size_ok(int k)
{
    return k >= FILTER_MIN_K && k <= FILTER_MAX_K && (k % 2) == 1;
}

static int check_size(int k, char *err, size_t errlen)
{
    if (!filter_size_ok(k)) {
        set_error(err, errlen, "neighbourhood size must be odd and within %d..%d (e.g. 3 or 5)",
                  FILTER_MIN_K, FILTER_MAX_K);
        return 0;
    }
    return 1;
}

static Image *new_like(const Image *src, char *err, size_t errlen)
{
    Image *dst = image_create(src->width, src->height, src->maxval);
    if (dst == NULL) {
        set_error(err, errlen, "out of memory");
    }
    return dst;
}

/* ---------------------------------------------------------------------- */
/* Mean filter: separable exact integer sums (row sums, then column sums)  */
/* ---------------------------------------------------------------------- */

/* Writes the k x k neighbourhood SUM of every pixel into sums (long). */
static int box_sums(const Image *src, int k, long *sums)
{
    int w = src->width, h = src->height, r = k / 2, x, y, d;
    long *rows = (long *)malloc((size_t)w * (size_t)h * sizeof(long));
    if (rows == NULL) {
        return 0;
    }
    /* horizontal pass on the unchanged source */
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            long s = 0;
            for (d = -r; d <= r; d++) {
                s += IMG_AT(src, clamp_int(x + d, 0, w - 1), y);
            }
            rows[(size_t)y * w + x] = s;
        }
    }
    /* vertical pass on the row sums (separate buffer) */
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            long s = 0;
            for (d = -r; d <= r; d++) {
                s += rows[(size_t)clamp_int(y + d, 0, h - 1) * w + x];
            }
            sums[(size_t)y * w + x] = s;
        }
    }
    free(rows);
    return 1;
}

Image *filter_mean(const Image *src, int k, char *err, size_t errlen)
{
    Image *dst;
    long *sums, area = (long)k * k;
    size_t i, n;
    if (!check_size(k, err, errlen)) {
        return NULL;
    }
    n = image_pixel_count(src);
    sums = (long *)malloc(n * sizeof(long));
    if (sums == NULL) {
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    if (!box_sums(src, k, sums)) {
        free(sums);
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    dst = new_like(src, err, errlen);
    if (dst != NULL) {
        for (i = 0; i < n; i++) {
            dst->pixels[i] = (unsigned char)((sums[i] + area / 2) / area); /* rounded */
        }
    }
    free(sums);
    return dst;
}

void filter_box_mean_double(const Image *src, int k, double *out)
{
    size_t i, n = image_pixel_count(src);
    long *sums = (long *)malloc(n * sizeof(long));
    double area = (double)k * k;
    if (sums == NULL || !box_sums(src, k, sums)) {
        /* fall back to the pixel values themselves */
        for (i = 0; i < n; i++) {
            out[i] = src->pixels[i];
        }
        free(sums);
        return;
    }
    for (i = 0; i < n; i++) {
        out[i] = (double)sums[i] / area;
    }
    free(sums);
}

/* ---------------------------------------------------------------------- */
/* Gaussian                                                               */
/* ---------------------------------------------------------------------- */

static int gaussian_1d(int k, double sigma, double *g)
{
    int r = k / 2, i;
    double sum = 0.0;
    if (!(sigma > 0.0)) {
        return 0;
    }
    for (i = -r; i <= r; i++) {
        g[i + r] = exp(-(double)(i * i) / (2.0 * sigma * sigma));
        sum += g[i + r];
    }
    for (i = 0; i < k; i++) {
        g[i] /= sum;   /* normalise: weights sum to 1 */
    }
    return 1;
}

int filter_gaussian_kernel(int k, double sigma, double *kernel)
{
    double g[64];
    int i, j;
    if (k < 1 || k > 63 || k % 2 == 0 || !gaussian_1d(k, sigma, g)) {
        return 0;
    }
    /* the outer product of two normalised 1-D kernels is the normalised
       2-D kernel exp(-(i^2+j^2)/(2 sigma^2)) / sum */
    for (j = 0; j < k; j++) {
        for (i = 0; i < k; i++) {
            kernel[j * k + i] = g[j] * g[i];
        }
    }
    return 1;
}

int filter_gaussian_double(const double *src, double *dst, int w, int h,
                           int k, double sigma)
{
    double g[64];
    double *tmp;
    int r = k / 2, x, y, d;
    if (k < 1 || k > 63 || k % 2 == 0 || !gaussian_1d(k, sigma, g)) {
        return 0;
    }
    tmp = (double *)malloc((size_t)w * (size_t)h * sizeof(double));
    if (tmp == NULL) {
        return 0;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            double s = 0.0;
            for (d = -r; d <= r; d++) {
                s += g[d + r] * src[(size_t)y * w + clamp_int(x + d, 0, w - 1)];
            }
            tmp[(size_t)y * w + x] = s;
        }
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            double s = 0.0;
            for (d = -r; d <= r; d++) {
                s += g[d + r] * tmp[(size_t)clamp_int(y + d, 0, h - 1) * w + x];
            }
            dst[(size_t)y * w + x] = s;
        }
    }
    free(tmp);
    return 1;
}

static double *image_to_double(const Image *src)
{
    size_t i, n = image_pixel_count(src);
    double *buf = (double *)malloc(n * sizeof(double));
    if (buf != NULL) {
        for (i = 0; i < n; i++) {
            buf[i] = src->pixels[i];
        }
    }
    return buf;
}

Image *filter_gaussian(const Image *src, int k, double sigma, char *err, size_t errlen)
{
    double *in, *out;
    Image *dst;
    size_t i, n;
    if (!check_size(k, err, errlen)) {
        return NULL;
    }
    if (!(sigma > 0.0) || sigma > 100.0) {
        set_error(err, errlen, "Gaussian standard deviation must be positive (0 < sigma <= 100)");
        return NULL;
    }
    n = image_pixel_count(src);
    in = image_to_double(src);
    out = (double *)malloc(n * sizeof(double));
    if (in == NULL || out == NULL) {
        free(in);
        free(out);
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    if (!filter_gaussian_double(in, out, src->width, src->height, k, sigma)) {
        free(in);
        free(out);
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    dst = new_like(src, err, errlen);
    if (dst != NULL) {
        for (i = 0; i < n; i++) {
            dst->pixels[i] = clamp_round(out[i], src->maxval);
        }
    }
    free(in);
    free(out);
    return dst;
}

/* ---------------------------------------------------------------------- */
/* Median and rank filters                                                 */
/* ---------------------------------------------------------------------- */

typedef enum { RANK_MEDIAN, RANK_MIN, RANK_MAX } RankKind;

static Image *rank_filter(const Image *src, int k, RankKind kind, char *err, size_t errlen)
{
    Image *dst;
    int w = src->width, h = src->height, r = k / 2, x, y, i, j;
    int area = k * k;
    unsigned char window[FILTER_MAX_K * FILTER_MAX_K];
    if (!check_size(k, err, errlen)) {
        return NULL;
    }
    dst = new_like(src, err, errlen);
    if (dst == NULL) {
        return NULL;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int cnt = 0;
            for (j = -r; j <= r; j++) {
                int yy = clamp_int(y + j, 0, h - 1);
                for (i = -r; i <= r; i++) {
                    window[cnt++] = IMG_AT(src, clamp_int(x + i, 0, w - 1), yy);
                }
            }
            if (kind == RANK_MEDIAN) {
                /* insertion sort of at most 225 values, then take the middle */
                int a, b;
                for (a = 1; a < area; a++) {
                    unsigned char key = window[a];
                    b = a - 1;
                    while (b >= 0 && window[b] > key) {
                        window[b + 1] = window[b];
                        b--;
                    }
                    window[b + 1] = key;
                }
                IMG_AT(dst, x, y) = window[area / 2];
            } else {
                unsigned char best = window[0];
                int a;
                for (a = 1; a < area; a++) {
                    if (kind == RANK_MIN ? window[a] < best : window[a] > best) {
                        best = window[a];
                    }
                }
                IMG_AT(dst, x, y) = best;
            }
        }
    }
    return dst;
}

Image *filter_median(const Image *src, int k, char *err, size_t errlen)
{
    return rank_filter(src, k, RANK_MEDIAN, err, errlen);
}

Image *filter_min(const Image *src, int k, char *err, size_t errlen)
{
    return rank_filter(src, k, RANK_MIN, err, errlen);
}

Image *filter_max(const Image *src, int k, char *err, size_t errlen)
{
    return rank_filter(src, k, RANK_MAX, err, errlen);
}

Image *filter_unsharp(const Image *src, int k, double sigma, double amount,
                      char *err, size_t errlen)
{
    Image *blur, *dst;
    size_t i, n;
    if (!(amount > 0.0) || amount > 10.0) {
        set_error(err, errlen, "unsharp amount must be in (0, 10]");
        return NULL;
    }
    blur = filter_gaussian(src, k, sigma, err, errlen);
    if (blur == NULL) {
        return NULL;
    }
    dst = new_like(src, err, errlen);
    if (dst != NULL) {
        n = image_pixel_count(src);
        for (i = 0; i < n; i++) {
            double v = src->pixels[i] + amount * ((double)src->pixels[i] - blur->pixels[i]);
            dst->pixels[i] = clamp_round(v, src->maxval);
        }
    }
    image_free(blur);
    return dst;
}
