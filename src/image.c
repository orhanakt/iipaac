/*
 * image.c - Image allocation, copying and small helpers.
 */
#include "image.h"

#include <math.h>
#include <stdlib.h>
#include "memcheck.h"
#include <string.h>

int image_size_ok(long width, long height)
{
    if (width <= 0 || height <= 0) {
        return 0;
    }
    if (width > IMAGE_MAX_DIM || height > IMAGE_MAX_DIM) {
        return 0;
    }
    /* both factors are <= 65535, so the product fits in unsigned long long
       and cannot overflow; compare against the pixel limit. */
    if ((unsigned long long)width * (unsigned long long)height > IMAGE_MAX_PIXELS) {
        return 0;
    }
    return 1;
}

Image *image_create(int width, int height, int maxval)
{
    Image *img;
    size_t count;
    if (!image_size_ok(width, height) || maxval < 1 || maxval > 255) {
        return NULL;
    }
    count = (size_t)width * (size_t)height;
    img = (Image *)mem_alloc(sizeof(Image));
    if (img == NULL) {
        return NULL;
    }
    img->pixels = (unsigned char *)mem_calloc(count, sizeof(unsigned char));
    if (img->pixels == NULL) {
        free(img);
        return NULL;
    }
    img->width = width;
    img->height = height;
    img->maxval = maxval;
    return img;
}

void image_free(Image *img)
{
    if (img != NULL) {
        free(img->pixels);
        free(img);
    }
}

Image *image_clone(const Image *img)
{
    Image *copy;
    if (img == NULL) {
        return NULL;
    }
    copy = image_create(img->width, img->height, img->maxval);
    if (copy != NULL) {
        memcpy(copy->pixels, img->pixels, image_pixel_count(img));
    }
    return copy;
}

int image_equal(const Image *a, const Image *b)
{
    if (a == NULL || b == NULL) {
        return 0;
    }
    if (a->width != b->width || a->height != b->height || a->maxval != b->maxval) {
        return 0;
    }
    return memcmp(a->pixels, b->pixels, image_pixel_count(a)) == 0;
}

size_t image_pixel_count(const Image *img)
{
    return (size_t)img->width * (size_t)img->height;
}

int clamp_int(int v, int lo, int hi)
{
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

unsigned char clamp_round(double v, int maxval)
{
    if (v <= 0.0) {
        return 0;
    }
    if (v >= (double)maxval) {
        return (unsigned char)maxval;
    }
    return (unsigned char)(int)floor(v + 0.5);
}

int image_sample(const Image *img, size_t index, int range)
{
    return ((int)img->pixels[index] * range + img->maxval / 2) / img->maxval;
}

int image_get_replicate(const Image *img, int x, int y)
{
    x = clamp_int(x, 0, img->width - 1);
    y = clamp_int(y, 0, img->height - 1);
    return IMG_AT(img, x, y);
}
