/*
 * transform.c - Geometric transformations.
 */
#include "transform.h"
#include "util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI_D 3.14159265358979323846

static Image *alloc_or_error(int w, int h, int maxval, char *err, size_t errlen)
{
    Image *img;
    if (!image_size_ok(w, h)) {
        set_error(err, errlen, "result size %dx%d is not supported (max %d per side, %lu pixels)",
                  w, h, IMAGE_MAX_DIM, (unsigned long)IMAGE_MAX_PIXELS);
        return NULL;
    }
    img = image_create(w, h, maxval);
    if (img == NULL) {
        set_error(err, errlen, "out of memory allocating %dx%d image", w, h);
    }
    return img;
}

Image *transform_enlarge(const Image *src, int factor, char *err, size_t errlen)
{
    Image *dst;
    long nw, nh;
    int x, y;
    if (factor < 1 || factor > TRANSFORM_MAX_FACTOR) {
        set_error(err, errlen, "enlargement factor must be an integer 1..%d", TRANSFORM_MAX_FACTOR);
        return NULL;
    }
    nw = (long)src->width * factor;
    nh = (long)src->height * factor;
    if (!image_size_ok(nw, nh)) {
        set_error(err, errlen, "enlarged image %ldx%ld would exceed the size limit", nw, nh);
        return NULL;
    }
    dst = alloc_or_error((int)nw, (int)nh, src->maxval, err, errlen);
    if (dst == NULL) {
        return NULL;
    }
    for (y = 0; y < dst->height; y++) {
        for (x = 0; x < dst->width; x++) {
            IMG_AT(dst, x, y) = IMG_AT(src, x / factor, y / factor);
        }
    }
    return dst;
}

Image *transform_reduce(const Image *src, int divisor, ReducePolicy policy,
                        char *err, size_t errlen)
{
    Image *dst;
    int nw, nh, x, y, i, j;
    long area;
    if (divisor < 1) {
        set_error(err, errlen, "reduction divisor must be a positive integer");
        return NULL;
    }
    if (divisor > src->width || divisor > src->height) {
        set_error(err, errlen, "divisor %d is larger than the image (%dx%d)",
                  divisor, src->width, src->height);
        return NULL;
    }
    if (policy == REDUCE_REJECT && (src->width % divisor != 0 || src->height % divisor != 0)) {
        set_error(err, errlen, "the image size %dx%d is not divisible by %d (policy 'reject'; "
                  "'reduce %d' discards the incomplete edge blocks instead)",
                  src->width, src->height, divisor, divisor);
        return NULL;
    }
    nw = src->width / divisor;   /* REDUCE_DISCARD: incomplete edge blocks are dropped */
    nh = src->height / divisor;
    dst = alloc_or_error(nw, nh, src->maxval, err, errlen);
    if (dst == NULL) {
        return NULL;
    }
    area = (long)divisor * divisor;
    for (y = 0; y < nh; y++) {
        for (x = 0; x < nw; x++) {
            long sum = 0;
            for (j = 0; j < divisor; j++) {
                for (i = 0; i < divisor; i++) {
                    sum += IMG_AT(src, x * divisor + i, y * divisor + j);
                }
            }
            /* rounded integer average */
            IMG_AT(dst, x, y) = (unsigned char)((sum + area / 2) / area);
        }
    }
    return dst;
}

double transform_sample_bilinear(const Image *src, double x, double y)
{
    int x0, y0;
    double fx, fy, a, b, c, d;
    if (x < 0.0) x = 0.0;
    if (y < 0.0) y = 0.0;
    if (x > src->width - 1) x = (double)(src->width - 1);
    if (y > src->height - 1) y = (double)(src->height - 1);
    x0 = (int)floor(x);
    y0 = (int)floor(y);
    fx = x - x0;
    fy = y - y0;
    a = image_get_replicate(src, x0, y0);
    b = image_get_replicate(src, x0 + 1, y0);
    c = image_get_replicate(src, x0, y0 + 1);
    d = image_get_replicate(src, x0 + 1, y0 + 1);
    return (a * (1.0 - fx) + b * fx) * (1.0 - fy) + (c * (1.0 - fx) + d * fx) * fy;
}

Image *transform_resize_bilinear(const Image *src, int new_w, int new_h,
                                 char *err, size_t errlen)
{
    Image *dst;
    int x, y;
    double sx, sy;
    if (new_w < 1 || new_h < 1) {
        set_error(err, errlen, "new width and height must be positive");
        return NULL;
    }
    dst = alloc_or_error(new_w, new_h, src->maxval, err, errlen);
    if (dst == NULL) {
        return NULL;
    }
    sx = (double)src->width / new_w;
    sy = (double)src->height / new_h;
    for (y = 0; y < new_h; y++) {
        /* pixel-centre alignment */
        double fy = (y + 0.5) * sy - 0.5;
        for (x = 0; x < new_w; x++) {
            double fx = (x + 0.5) * sx - 0.5;
            IMG_AT(dst, x, y) = clamp_round(transform_sample_bilinear(src, fx, fy), src->maxval);
        }
    }
    return dst;
}

Image *transform_rotate(const Image *src, int degrees, char *err, size_t errlen)
{
    Image *dst;
    int x, y, w = src->width, h = src->height;
    int d = degrees % 360;
    if (d < 0) {
        d += 360;
    }
    if (d != 90 && d != 180 && d != 270) {
        set_error(err, errlen, "rotation must be 90, 180 or 270 degrees (got %d)", degrees);
        return NULL;
    }
    if (d == 180) {
        dst = alloc_or_error(w, h, src->maxval, err, errlen);
    } else {
        dst = alloc_or_error(h, w, src->maxval, err, errlen);
    }
    if (dst == NULL) {
        return NULL;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            unsigned char v = IMG_AT(src, x, y);
            if (d == 90) {            /* clockwise */
                IMG_AT(dst, h - 1 - y, x) = v;
            } else if (d == 180) {
                IMG_AT(dst, w - 1 - x, h - 1 - y) = v;
            } else {                  /* 270 clockwise = 90 counter-clockwise */
                IMG_AT(dst, y, w - 1 - x) = v;
            }
        }
    }
    return dst;
}

Image *transform_rotate_any(const Image *src, double degrees, int expand, int fill,
                            char *err, size_t errlen)
{
    Image *dst;
    double rad = degrees * PI_D / 180.0;
    double cs = cos(rad), sn = sin(rad);
    double cx_src = (src->width - 1) / 2.0, cy_src = (src->height - 1) / 2.0;
    double cx_dst, cy_dst;
    int nw = src->width, nh = src->height, x, y;

    if (degrees != degrees || degrees < -3600.0 || degrees > 3600.0) {
        set_error(err, errlen, "angle must be between -3600 and 3600 degrees");
        return NULL;
    }
    if (fill < 0 || fill > src->maxval) {
        set_error(err, errlen, "fill value must be within 0..%d", src->maxval);
        return NULL;
    }
    if (expand) {
        double bw = fabs(src->width * cs) + fabs(src->height * sn);
        double bh = fabs(src->width * sn) + fabs(src->height * cs);
        nw = (int)ceil(bw - 1e-9);
        nh = (int)ceil(bh - 1e-9);
        if (nw < 1) nw = 1;
        if (nh < 1) nh = 1;
    }
    dst = alloc_or_error(nw, nh, src->maxval, err, errlen);
    if (dst == NULL) {
        return NULL;
    }
    cx_dst = (nw - 1) / 2.0;
    cy_dst = (nh - 1) / 2.0;
    for (y = 0; y < nh; y++) {
        for (x = 0; x < nw; x++) {
            /* inverse mapping: rotate destination point back (clockwise
               rotation in image coordinates where y points down) */
            double dx = x - cx_dst, dy = y - cy_dst;
            double sx = cs * dx + sn * dy + cx_src;
            double sy = -sn * dx + cs * dy + cy_src;
            if (sx < -0.5 || sy < -0.5 || sx > src->width - 0.5 || sy > src->height - 0.5) {
                IMG_AT(dst, x, y) = (unsigned char)fill;
            } else {
                IMG_AT(dst, x, y) = clamp_round(transform_sample_bilinear(src, sx, sy), src->maxval);
            }
        }
    }
    return dst;
}

Image *transform_flip(const Image *src, int horizontal, char *err, size_t errlen)
{
    Image *dst = alloc_or_error(src->width, src->height, src->maxval, err, errlen);
    int x, y;
    if (dst == NULL) {
        return NULL;
    }
    for (y = 0; y < src->height; y++) {
        for (x = 0; x < src->width; x++) {
            if (horizontal) {
                IMG_AT(dst, src->width - 1 - x, y) = IMG_AT(src, x, y);
            } else {
                IMG_AT(dst, x, src->height - 1 - y) = IMG_AT(src, x, y);
            }
        }
    }
    return dst;
}

Image *transform_crop(const Image *src, int x, int y, int w, int h,
                      char *err, size_t errlen)
{
    Image *dst;
    int row;
    if (x < 0 || y < 0) {
        set_error(err, errlen, "crop origin (%d,%d) must not be negative", x, y);
        return NULL;
    }
    if (w < 1 || h < 1) {
        set_error(err, errlen, "crop width and height must be positive (got %dx%d)", w, h);
        return NULL;
    }
    if (x >= src->width || y >= src->height ||
        (long)x + w > src->width || (long)y + h > src->height) {
        set_error(err, errlen, "crop rectangle x=%d y=%d w=%d h=%d lies outside the %dx%d image",
                  x, y, w, h, src->width, src->height);
        return NULL;
    }
    dst = alloc_or_error(w, h, src->maxval, err, errlen);
    if (dst == NULL) {
        return NULL;
    }
    for (row = 0; row < h; row++) {
        memcpy(&IMG_AT(dst, 0, row), &IMG_AT(src, x, y + row), (size_t)w);
    }
    return dst;
}
