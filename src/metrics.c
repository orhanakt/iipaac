/*
 * metrics.c - MSE, PSNR, SSIM and a portable high-resolution timer.
 */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 199309L
#endif

#include "metrics.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "memcheck.h"
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static int common_range(const Image *a, const Image *b)
{
    return a->maxval == b->maxval ? a->maxval : 255;
}

double metrics_mse(const Image *a, const Image *b)
{
    size_t i, n = image_pixel_count(a);
    int range = common_range(a, b);
    double sum = 0.0;
    for (i = 0; i < n; i++) {
        double d = image_sample(a, i, range) - image_sample(b, i, range);
        sum += d * d;
    }
    return sum / (double)n;
}

double metrics_psnr(double mse, int maxval)
{
    if (mse <= 0.0) {
        return HUGE_VAL;  /* never divide by zero: perfect reconstruction */
    }
    return 10.0 * log10((double)maxval * (double)maxval / mse);
}

/* Mean SSIM over all 7x7 windows (uniform weights), constants
 * C1 = (0.01 L)^2, C2 = (0.03 L)^2. Windows are computed with integral
 * images, so the cost is O(N). Images smaller than 7x7 use square windows
 * of side min(width, height). */
double metrics_ssim(const Image *a, const Image *b)
{
    int w = a->width, h = a->height, win = 7, x, y;
    int range = common_range(a, b);
    double L = range;
    double c1 = (0.01 * L) * (0.01 * L), c2 = (0.03 * L) * (0.03 * L);
    double total = 0.0;
    long windows = 0;
    size_t stride = (size_t)w + 1, cells = stride * ((size_t)h + 1);
    double *sa, *sb, *saa, *sbb, *sab;

    if (w < win || h < win) {
        win = w < h ? w : h;
    }
    sa = (double *)mem_calloc(cells, sizeof(double));
    sb = (double *)mem_calloc(cells, sizeof(double));
    saa = (double *)mem_calloc(cells, sizeof(double));
    sbb = (double *)mem_calloc(cells, sizeof(double));
    sab = (double *)mem_calloc(cells, sizeof(double));
    if (sa == NULL || sb == NULL || saa == NULL || sbb == NULL || sab == NULL) {
        free(sa); free(sb); free(saa); free(sbb); free(sab);
        return -2.0; /* signals failure */
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            size_t pixel = (size_t)y * w + x;
            double va = image_sample(a, pixel, range), vb = image_sample(b, pixel, range);
            size_t i = (size_t)(y + 1) * stride + (size_t)(x + 1);
            size_t up = i - stride, left = i - 1, ul = i - stride - 1;
            sa[i] = va + sa[up] + sa[left] - sa[ul];
            sb[i] = vb + sb[up] + sb[left] - sb[ul];
            saa[i] = va * va + saa[up] + saa[left] - saa[ul];
            sbb[i] = vb * vb + sbb[up] + sbb[left] - sbb[ul];
            sab[i] = va * vb + sab[up] + sab[left] - sab[ul];
        }
    }
    {
        double area = (double)win * win;
        for (y = 0; y + win <= h; y++) {
            for (x = 0; x + win <= w; x++) {
                size_t i11 = (size_t)y * stride + (size_t)x;
                size_t i12 = (size_t)y * stride + (size_t)(x + win);
                size_t i21 = (size_t)(y + win) * stride + (size_t)x;
                size_t i22 = (size_t)(y + win) * stride + (size_t)(x + win);
#define BOX(s) ((s)[i22] - (s)[i12] - (s)[i21] + (s)[i11])
                double ma = BOX(sa) / area, mb = BOX(sb) / area;
                double va = BOX(saa) / area - ma * ma;
                double vb = BOX(sbb) / area - mb * mb;
                double cov = BOX(sab) / area - ma * mb;
#undef BOX
                total += ((2.0 * ma * mb + c1) * (2.0 * cov + c2)) /
                         ((ma * ma + mb * mb + c1) * (va + vb + c2));
                windows++;
            }
        }
    }
    free(sa); free(sb); free(saa); free(sbb); free(sab);
    return windows > 0 ? total / (double)windows : 1.0;
}

int metrics_compare(const Image *reference, const Image *test, QualityMetrics *m,
                    char *err, size_t errlen)
{
    size_t i, n;
    double abs_sum = 0.0;
    int range;
    if (reference == NULL || test == NULL) {
        set_error(err, errlen, "missing image");
        return 0;
    }
    if (reference->width != test->width || reference->height != test->height) {
        set_error(err, errlen, "images must have the same size (%dx%d vs %dx%d)",
                  reference->width, reference->height, test->width, test->height);
        return 0;
    }
    range = common_range(reference, test);
    n = image_pixel_count(reference);
    for (i = 0; i < n; i++) {
        abs_sum += fabs((double)image_sample(reference, i, range) - image_sample(test, i, range));
    }
    m->mse = metrics_mse(reference, test);
    m->mae = abs_sum / (double)n;
    m->perfect = m->mse == 0.0;
    m->psnr = metrics_psnr(m->mse, range);
    m->ssim = metrics_ssim(reference, test);
    if (m->ssim < -1.5) {
        set_error(err, errlen, "out of memory computing SSIM");
        return 0;
    }
    return 1;
}

void metrics_format_psnr(double psnr, char *buf, size_t n)
{
    if (psnr >= HUGE_VAL) {
        snprintf(buf, n, "inf (perfect reconstruction)");
    } else {
        snprintf(buf, n, "%.3f dB", psnr);
    }
}

double timer_seconds(void)
{
#ifdef _WIN32
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart / (double)freq.QuadPart;
#elif defined(CLOCK_MONOTONIC)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
#else
    return (double)clock() / (double)CLOCKS_PER_SEC;
#endif
}
