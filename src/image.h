/*
 * image.h - Core grayscale image structure and memory management.
 *
 * Pixels are stored row-major in a single dynamically allocated array:
 *     pixel(x, y) = pixels[y * width + x],  0 <= value <= maxval
 * The declared maximum gray value (1..255) is PRESERVED on load; every
 * operation keeps its result inside [0, maxval] (see README, "Range policy").
 */
#ifndef IMAGE_H
#define IMAGE_H

#include <stddef.h>

#define IMAGE_MAX_DIM     65535          /* largest accepted width/height */
#define IMAGE_MAX_PIXELS  100000000UL    /* largest accepted width*height */

typedef struct {
    int width;               /* number of columns (> 0)            */
    int height;              /* number of rows    (> 0)            */
    int maxval;              /* maximum gray value, 1..255         */
    unsigned char *pixels;   /* width*height values, row-major     */
} Image;

#define IMG_AT(img, x, y) ((img)->pixels[(size_t)(y) * (size_t)(img)->width + (size_t)(x)])

/* Returns 1 if width x height is a legal, overflow-free image size. */
int image_size_ok(long width, long height);

/* Allocate a zero-filled image. Returns NULL on invalid size / no memory. */
Image *image_create(int width, int height, int maxval);

/* Release an image (NULL is allowed). */
void image_free(Image *img);

/* Deep copy. Returns NULL on allocation failure. */
Image *image_clone(const Image *img);

/* 1 if both images have identical size, maxval and pixels. */
int image_equal(const Image *a, const Image *b);

/* Number of pixels as size_t. */
size_t image_pixel_count(const Image *img);

/* Clamp helper used by all intensity computations. */
int clamp_int(int v, int lo, int hi);

/* Round a double and clamp it to [0, maxval]. */
unsigned char clamp_round(double v, int maxval);

/* Compare at native range when equal, otherwise use the display range 0..255. */
int image_sample(const Image *img, size_t index, int range);

/* Pixel with replicated border (coordinates outside are clamped). */
int image_get_replicate(const Image *img, int x, int y);

#endif
