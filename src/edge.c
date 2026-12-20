/*
 * edge.c - Sobel, Prewitt and Canny edge detection.
 */
#include "edge.h"
#include "filter.h"
#include "util.h"

#include <math.h>
#include <stdlib.h>
#include "memcheck.h"
#include <string.h>

#define PI_D 3.14159265358979323846

static double *image_to_255(const Image *src)
{
    size_t i, n = image_pixel_count(src);
    double *buf = (double *)mem_alloc(n * sizeof(double));
    double scale = 255.0 / src->maxval;
    if (buf != NULL) {
        for (i = 0; i < n; i++) {
            buf[i] = src->pixels[i] * scale;
        }
    }
    return buf;
}

void edge_gradients_double(const double *in, int w, int h, EdgeKernel kernel,
                           double *gx, double *gy, double *mag)
{
    /* side weight 2 for Sobel, 1 for Prewitt; normalisation 4 or 3 */
    double c = (kernel == EDGE_SOBEL) ? 2.0 : 1.0;
    double norm = (kernel == EDGE_SOBEL) ? 4.0 : 3.0;
    int x, y;
    for (y = 0; y < h; y++) {
        int ym = clamp_int(y - 1, 0, h - 1), yp = clamp_int(y + 1, 0, h - 1);
        for (x = 0; x < w; x++) {
            int xm = clamp_int(x - 1, 0, w - 1), xp = clamp_int(x + 1, 0, w - 1);
            double tl = in[(size_t)ym * w + xm], t = in[(size_t)ym * w + x], tr = in[(size_t)ym * w + xp];
            double l = in[(size_t)y * w + xm], r = in[(size_t)y * w + xp];
            double bl = in[(size_t)yp * w + xm], b = in[(size_t)yp * w + x], br = in[(size_t)yp * w + xp];
            double sx = ((tr + c * r + br) - (tl + c * l + bl)) / norm;
            double sy = ((bl + c * b + br) - (tl + c * t + tr)) / norm;
            size_t idx = (size_t)y * w + x;
            if (gx != NULL) gx[idx] = sx;
            if (gy != NULL) gy[idx] = sy;
            if (mag != NULL) mag[idx] = sqrt(sx * sx + sy * sy);
        }
    }
}

int edge_gradients(const Image *src, EdgeKernel kernel, double *gx, double *gy, double *mag)
{
    double *in = image_to_255(src);
    if (in == NULL) {
        return 0;
    }
    edge_gradients_double(in, src->width, src->height, kernel, gx, gy, mag);
    free(in);
    return 1;
}

Image *edge_detect(const Image *src, EdgeKernel kernel, double threshold,
                   char *err, size_t errlen)
{
    size_t i, n = image_pixel_count(src);
    double *in, *mag;
    Image *dst;
    if (threshold > 1000.0) {
        set_error(err, errlen, "edge threshold must be within 0..1000 (gray levels per pixel)");
        return NULL;
    }
    in = image_to_255(src);
    mag = (double *)mem_alloc(n * sizeof(double));
    dst = image_create(src->width, src->height, src->maxval);
    if (in == NULL || mag == NULL || dst == NULL) {
        free(in);
        free(mag);
        image_free(dst);
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    edge_gradients_double(in, src->width, src->height, kernel, NULL, NULL, mag);
    for (i = 0; i < n; i++) {
        if (threshold >= 0.0) {
            dst->pixels[i] = (unsigned char)(mag[i] >= threshold ? src->maxval : 0);
        } else {
            double strength = mag[i] > 255.0 ? 255.0 : mag[i];
            dst->pixels[i] = clamp_round(strength * src->maxval / 255.0, src->maxval);
        }
    }
    free(in);
    free(mag);
    return dst;
}

/* ---------------------------------------------------------------------- */
/* Canny                                                                   */
/* ---------------------------------------------------------------------- */

void canny_nonmax_suppression(const double *mag, const double *dir, int w, int h,
                              double *out)
{
    int x, y;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            size_t idx = (size_t)y * w + x;
            double m = mag[idx], n1, n2;
            /* quantise the gradient direction into 0, 45, 90, 135 degrees */
            double angle = dir[idx] * 180.0 / PI_D;
            int dx1, dy1;
            if (angle < 0.0) {
                angle += 180.0;
            }
            if (angle < 22.5 || angle >= 157.5) {
                dx1 = 1; dy1 = 0;          /* horizontal gradient: compare left/right */
            } else if (angle < 67.5) {
                dx1 = 1; dy1 = 1;          /* 45 degrees (y grows downwards) */
            } else if (angle < 112.5) {
                dx1 = 0; dy1 = 1;          /* vertical gradient: compare up/down */
            } else {
                dx1 = -1; dy1 = 1;         /* 135 degrees */
            }
            n1 = mag[(size_t)clamp_int(y + dy1, 0, h - 1) * w + clamp_int(x + dx1, 0, w - 1)];
            n2 = mag[(size_t)clamp_int(y - dy1, 0, h - 1) * w + clamp_int(x - dx1, 0, w - 1)];
            /* keep only local maxima along the gradient (ties: keep >= one
               side and > the other so that plateaus produce thin lines) */
            out[idx] = (m >= n1 && m > n2) ? m : 0.0;
        }
    }
}

int canny_hysteresis(const double *nms, int w, int h, double low, double high,
                     unsigned char *edges, unsigned char *classes)
{
    size_t n = (size_t)w * (size_t)h, i, top = 0;
    size_t *stack;
    unsigned char *cls = classes;
    unsigned char *own = NULL;

    if (cls == NULL) {
        own = (unsigned char *)mem_alloc(n);
        if (own == NULL) {
            return 0;
        }
        cls = own;
    }
    stack = (size_t *)mem_alloc(n * sizeof(size_t));
    if (stack == NULL) {
        free(own);
        return 0;
    }
    /* 1. double threshold classification */
    for (i = 0; i < n; i++) {
        edges[i] = 0;
        if (nms[i] >= high) {
            cls[i] = 2;
        } else if (nms[i] >= low && nms[i] > 0.0) {
            cls[i] = 1;
        } else {
            cls[i] = 0;
        }
        if (cls[i] == 2) {
            edges[i] = 1;
            stack[top++] = i;
        }
    }
    /* 2. edge tracking: grow from every strong pixel through 8-connected
       weak pixels. Each pixel is pushed at most once (edges[] marks it),
       so arbitrarily long weak chains are followed. */
    while (top > 0) {
        size_t p = stack[--top];
        int px = (int)(p % (size_t)w), py = (int)(p / (size_t)w), dx, dy;
        for (dy = -1; dy <= 1; dy++) {
            for (dx = -1; dx <= 1; dx++) {
                int qx = px + dx, qy = py + dy;
                size_t q;
                if ((dx == 0 && dy == 0) || qx < 0 || qy < 0 || qx >= w || qy >= h) {
                    continue;
                }
                q = (size_t)qy * w + qx;
                if (cls[q] == 1 && !edges[q]) {
                    edges[q] = 1;
                    stack[top++] = q;
                }
            }
        }
    }
    free(stack);
    free(own);
    return 1;
}

void canny_stages_free(CannyStages *stages)
{
    if (stages == NULL) {
        return;
    }
    free(stages->smoothed);
    free(stages->magnitude);
    free(stages->direction);
    free(stages->suppressed);
    free(stages->classes);
    memset(stages, 0, sizeof *stages);
}

Image *edge_canny(const Image *src, double sigma, double low, double high,
                  CannyStages *stages, char *err, size_t errlen)
{
    size_t i, n = image_pixel_count(src);
    int w = src->width, h = src->height, k;
    double *in = NULL, *smooth = NULL, *gx = NULL, *gy = NULL, *mag = NULL, *dir = NULL, *nms = NULL;
    unsigned char *edges = NULL, *classes = NULL;
    Image *dst = NULL;

    if (!(sigma > 0.0) || sigma > 10.0) {
        set_error(err, errlen, "Canny sigma must be in (0, 10]");
        return NULL;
    }
    if (low < 0.0 || high < 0.0) {
        set_error(err, errlen, "Canny thresholds must not be negative");
        return NULL;
    }
    if (!(low < high)) {
        set_error(err, errlen, "Canny low threshold (%g) must be below the high threshold (%g)",
                  low, high);
        return NULL;
    }
    k = 2 * (int)ceil(3.0 * sigma) + 1;
    if (k > 61) {
        k = 61;
    }

    in = image_to_255(src);
    smooth = (double *)mem_alloc(n * sizeof(double));
    gx = (double *)mem_alloc(n * sizeof(double));
    gy = (double *)mem_alloc(n * sizeof(double));
    mag = (double *)mem_alloc(n * sizeof(double));
    dir = (double *)mem_alloc(n * sizeof(double));
    nms = (double *)mem_alloc(n * sizeof(double));
    edges = (unsigned char *)mem_alloc(n);
    classes = (unsigned char *)mem_alloc(n);
    dst = image_create(w, h, src->maxval);
    if (in == NULL || smooth == NULL || gx == NULL || gy == NULL || mag == NULL ||
        dir == NULL || nms == NULL || edges == NULL || classes == NULL || dst == NULL) {
        set_error(err, errlen, "out of memory");
        goto fail;
    }

    /* 1. Gaussian smoothing (floating point, normalised kernel) */
    if (!filter_gaussian_double(in, smooth, w, h, k, sigma)) {
        set_error(err, errlen, "out of memory");
        goto fail;
    }
    /* 2. gradient magnitude and direction (Sobel, normalised by 4) */
    edge_gradients_double(smooth, w, h, EDGE_SOBEL, gx, gy, mag);
    for (i = 0; i < n; i++) {
        dir[i] = atan2(gy[i], gx[i]);
    }
    /* 3. non-maximum suppression */
    canny_nonmax_suppression(mag, dir, w, h, nms);
    /* 4 + 5. double threshold and hysteresis edge tracking */
    if (!canny_hysteresis(nms, w, h, low, high, edges, classes)) {
        set_error(err, errlen, "out of memory");
        goto fail;
    }
    for (i = 0; i < n; i++) {
        dst->pixels[i] = (unsigned char)(edges[i] ? src->maxval : 0);
    }

    if (stages != NULL) {
        memset(stages, 0, sizeof *stages);
        stages->smoothed = smooth;
        stages->magnitude = mag;
        stages->direction = dir;
        stages->suppressed = nms;
        stages->classes = classes;
        smooth = mag = dir = nms = NULL;
        classes = NULL;
    }
    free(in);
    free(smooth);
    free(gx);
    free(gy);
    free(mag);
    free(dir);
    free(nms);
    free(edges);
    free(classes);
    return dst;

fail:
    free(in);
    free(smooth);
    free(gx);
    free(gy);
    free(mag);
    free(dir);
    free(nms);
    free(edges);
    free(classes);
    image_free(dst);
    return NULL;
}
