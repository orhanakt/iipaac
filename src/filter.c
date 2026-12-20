/*
 * filter.c - Mean, Gaussian, median and morphological filters.
 * Boundary policy: replication (see filter.h).
 */
#include "filter.h"
#include "util.h"

#include <math.h>
#include <stdlib.h>
#include "memcheck.h"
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
    long *rows = (long *)mem_alloc((size_t)w * (size_t)h * sizeof(long));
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
    sums = (long *)mem_alloc(n * sizeof(long));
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

int filter_box_mean_double(const Image *src, int k, double *out)
{
    size_t i, n = image_pixel_count(src);
    long *sums = (long *)mem_alloc(n * sizeof(long));
    double area = (double)k * k;
    if (sums == NULL || !box_sums(src, k, sums)) {
        free(sums);
        return 0;
    }
    for (i = 0; i < n; i++) {
        out[i] = (double)sums[i] / area;
    }
    free(sums);
    return 1;
}

/* ---------------------------------------------------------------------- */
/* Gaussian                                                               */
/* ---------------------------------------------------------------------- */

static int gaussian_1d(int k, double sigma, double *g)
{
    int r = k / 2, i;
    double sum = 0.0;
    if (!(sigma > 0.0) || !isfinite(sigma)) {
        return 0;
    }
    for (i = -r; i <= r; i++) {
        /* Below this scale even the nearest off-centre weight rounds to 0. */
        g[i + r] = i == 0 ? 1.0 : sigma < 0.01 ? 0.0 :
                   exp(-(double)(i * i) / (2.0 * sigma * sigma));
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
    tmp = (double *)mem_alloc((size_t)w * (size_t)h * sizeof(double));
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
    double *buf = (double *)mem_alloc(n * sizeof(double));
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
    out = (double *)mem_alloc(n * sizeof(double));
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

/* Two levels: locate the group of 16, then the exact intensity.
 * Each horizontal step replaces only the outgoing and incoming columns. */
typedef struct { int bins[256], groups[16]; } RankHistogram;

static void rank_change(RankHistogram *h, int value, int delta)
{
    h->bins[value] += delta;
    h->groups[value >> 4] += delta;
}

static int rank_middle(const RankHistogram *h, int k)
{
    int target = k * k / 2, v = 0;
    while (target >= h->groups[v]) target -= h->groups[v++];
    v *= 16;
    while (target >= h->bins[v]) target -= h->bins[v++];
    return v;
}

Image *filter_median_fast(const Image *src, int k, char *err, size_t errlen)
{
    int x, y, i, j, r = k / 2;
    Image *dst;
    if (!check_size(k, err, errlen)) return NULL;
    dst = new_like(src, err, errlen);
    if (!dst) return NULL;
    for (y = 0; y < src->height; y++) {
        RankHistogram hist = { {0}, {0} };
        for (j = -r; j <= r; j++)
            for (i = -r; i <= r; i++)
                rank_change(&hist, image_get_replicate(src, i, y+j), 1);
        for (x = 0; x < src->width; x++) {
            if (x > 0) {
                int left = clamp_int(x-r-1, 0, src->width-1);
                int right = clamp_int(x+r, 0, src->width-1);
                for (j = -r; j <= r; j++) {
                    int row = clamp_int(y+j, 0, src->height-1);
                    rank_change(&hist, IMG_AT(src, left, row), -1);
                    rank_change(&hist, IMG_AT(src, right, row), 1);
                }
            }
            IMG_AT(dst, x, y) = (unsigned char)rank_middle(&hist, k);
        }
    }
    return dst;
}

Image *filter_median_adaptive(const Image *src, int max_k, char *err, size_t errlen)
{
    int x, y;
    Image *dst;
    if (!check_size(max_k, err, errlen)) return NULL;
    dst = new_like(src, err, errlen);
    if (!dst) return NULL;
    for (y = 0; y < src->height; y++) {
        for (x = 0; x < src->width; x++) {
            int center = IMG_AT(src, x, y), lo = center, hi = center, mid = center, r;
            RankHistogram hist = { {0}, {0} };
            rank_change(&hist, center, 1);
            for (r = 1; r <= max_k/2; r++) {
                int i, j;
                /* Grow by one ring. Replicate image boundaries as in filter_median. */
                for (j = -r; j <= r; j++) {
                    for (i = -r; i <= r; i += (abs(j) == r ? 1 : 2*r)) {
                        int v = image_get_replicate(src, x+i, y+j);
                        if (v < lo) lo = v;
                        if (v > hi) hi = v;
                        rank_change(&hist, v, 1);
                    }
                }
                mid = rank_middle(&hist, 2*r+1);
                if (lo < mid && mid < hi) {
                    if (lo < center && center < hi) mid = center;
                    break;
                }
            }
            IMG_AT(dst, x, y) = (unsigned char)mid;
        }
    }
    return dst;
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
