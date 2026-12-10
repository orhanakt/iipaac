/*
 * transform.h - Geometric transformations.
 * Every function returns a NEW image (the source is never modified) or
 * NULL with an explanation in err.
 */
#ifndef TRANSFORM_H
#define TRANSFORM_H

#include <stddef.h>
#include "image.h"

#define TRANSFORM_MAX_FACTOR 16

/* Nearest-neighbour enlargement by an integer factor 1..16. */
Image *transform_enlarge(const Image *src, int factor, char *err, size_t errlen);

/* What reduce does when width or height is not divisible by the divisor
 * (the two options named in the specification). */
typedef enum {
    REDUCE_DISCARD = 0,   /* default: drop the incomplete edge blocks   */
    REDUCE_REJECT = 1     /* refuse the divisor with an error message   */
} ReducePolicy;

/* Block-averaging reduction by an integer divisor.
 * REDUCE_DISCARD: incomplete edge blocks are discarded, the result is
 * floor(w/d) x floor(h/d). REDUCE_REJECT: w and h must be multiples of d.
 * In both cases the divisor must not exceed width or height. */
Image *transform_reduce(const Image *src, int divisor, ReducePolicy policy,
                        char *err, size_t errlen);

/* Extension: bilinear resize to an arbitrary size. */
Image *transform_resize_bilinear(const Image *src, int new_w, int new_h,
                                 char *err, size_t errlen);

/* Rotation by 90, 180 or 270 degrees clockwise (-90 = 270 etc.). */
Image *transform_rotate(const Image *src, int degrees, char *err, size_t errlen);

/* Extension: rotation by an arbitrary angle (degrees, clockwise) using
 * bilinear interpolation. expand=1 grows the canvas so nothing is cut,
 * expand=0 keeps the original size. Uncovered pixels become `fill`. */
Image *transform_rotate_any(const Image *src, double degrees, int expand, int fill,
                            char *err, size_t errlen);

/* Horizontal (mirror left-right) or vertical (upside-down) flip. */
Image *transform_flip(const Image *src, int horizontal, char *err, size_t errlen);

/* Extract the rectangle with top-left corner (x, y) and size w x h. */
Image *transform_crop(const Image *src, int x, int y, int w, int h,
                      char *err, size_t errlen);

/* Bilinear sample at real coordinates (replicated border). */
double transform_sample_bilinear(const Image *src, double x, double y);

#endif
