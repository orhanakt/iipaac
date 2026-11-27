/*
 * samples.c - Synthetic, reproducible sample images.
 */
#include "samples.h"
#include "image_io.h"
#include "noise.h"
#include "util.h"

#include <math.h>
#include <stdio.h>

#define PI_D 3.14159265358979323846

Image *sample_smooth(int w, int h)
{
    Image *img = image_create(w, h, 255);
    int x, y;
    if (img == NULL) {
        return NULL;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            double u = (double)x / w, v = (double)y / h;
            double val = 60.0 + 90.0 * u + 30.0 * v;                    /* gradient */
            double dx1 = u - 0.30, dy1 = v - 0.35, dx2 = u - 0.70, dy2 = v - 0.70;
            val += 70.0 * exp(-(dx1 * dx1 + dy1 * dy1) / 0.02);         /* bright blob */
            val -= 50.0 * exp(-(dx2 * dx2 + dy2 * dy2) / 0.03);         /* dark blob   */
            val += 12.0 * sin(2.0 * PI_D * u * 1.5) * cos(2.0 * PI_D * v);
            IMG_AT(img, x, y) = clamp_round(val, 255);
        }
    }
    return img;
}

Image *sample_edges(int w, int h)
{
    Image *img = image_create(w, h, 255);
    int x, y;
    if (img == NULL) {
        return NULL;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            double u = (double)x / w, v = (double)y / h;
            int val = 40;
            double cx = u - 0.68, cy = v - 0.32;
            if (u > 0.08 && u < 0.45 && v > 0.10 && v < 0.45) val = 200;          /* rectangle */
            if (cx * cx + cy * cy < 0.18 * 0.18) val = 120;                       /* disc      */
            if (cx * cx + cy * cy < 0.08 * 0.08) val = 250;                       /* inner disc */
            if (v > 0.55 && v < 0.92 && fabs(u - 0.30) < (v - 0.55) * 0.6) val = 230; /* triangle */
            if (u > 0.58 && u < 0.95 && v > 0.60 && v < 0.92) {                   /* bars of decreasing width */
                int bar = (int)((u - 0.58) * w);
                int period = 2 + bar / 12;
                val = ((bar / period) % 2 == 0) ? 15 : 180;
            }
            if (v > 0.47 && v < 0.50 && u > 0.05 && u < 0.95) val = 255;          /* thin line */
            IMG_AT(img, x, y) = (unsigned char)val;
        }
    }
    return img;
}

Image *sample_texture(int w, int h)
{
    Image *img = image_create(w, h, 255);
    Rng rng;
    int x, y;
    if (img == NULL) {
        return NULL;
    }
    rng_seed(&rng, 777);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            double val = 128.0;
            if (y < h / 2) {
                val += 55.0 * sin(2.0 * PI_D * x / 4.0) * sin(2.0 * PI_D * y / 5.0);   /* fine grating */
            } else {
                val += (((x / 3) + (y / 3)) % 2 == 0) ? 45.0 : -45.0;              /* 3x3 checker */
            }
            if (x >= w / 2) {
                val += 40.0 * (rng_uniform(&rng) - 0.5);                           /* random grain */
                val += 25.0 * sin(2.0 * PI_D * (x + y) / 7.0);                     /* diagonal weave */
            }
            IMG_AT(img, x, y) = clamp_round(val, 255);
        }
    }
    return img;
}

Image *sample_scene(int w, int h)
{
    Image *img = image_create(w, h, 255);
    Rng rng;
    int x, y;
    if (img == NULL) {
        return NULL;
    }
    rng_seed(&rng, 4242);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            double u = (double)x / w, v = (double)y / h, val;
            if (v < 0.45) {
                val = 210.0 - 120.0 * v;                                   /* sky gradient */
                {
                    double sx = u - 0.78, sy = v - 0.15;                  /* sun */
                    if (sx * sx + sy * sy < 0.07 * 0.07) val = 250.0;
                }
            } else {
                val = 90.0 + 25.0 * sin(2.0 * PI_D * x / 6.0) * sin(2.0 * PI_D * y / 6.0)
                      + 30.0 * (rng_uniform(&rng) - 0.5);                  /* textured ground */
            }
            if (u > 0.12 && u < 0.38 && v > 0.25 && v < 0.75) {           /* building */
                val = 60.0;
                if (fmod(u * 40.0, 2.0) < 1.0 && fmod(v * 30.0, 2.0) < 1.0) val = 230.0;  /* windows */
            }
            if (fabs(u - 0.6) < 0.25 * (v - 0.35) && v > 0.35 && v < 0.8) {  /* mountain */
                val = 140.0 + 40.0 * (v - 0.35);
            }
            IMG_AT(img, x, y) = clamp_round(val, 255);
        }
    }
    return img;
}

static int save_sample(Image *img, const char *dir, const char *name, PgmFormat fmt,
                       int *written, char *err, size_t errlen)
{
    char path[PATH_LEN];
    int ok;
    if (img == NULL) {
        set_error(err, errlen, "out of memory generating %s", name);
        return 0;
    }
    util_path_join(path, sizeof path, dir, name);
    ok = pgm_save(img, path, fmt, err, errlen);
    if (ok) {
        printf("  wrote %s (%dx%d, maxval %d, %s)\n", path, img->width, img->height,
               img->maxval, fmt == PGM_FORMAT_P5 ? "P5" : "P2");
        (*written)++;
    }
    image_free(img);
    return ok;
}

int samples_generate(const char *dir, char *err, size_t errlen)
{
    int written = 0, x, y;
    Image *img;
    if (!util_mkdir(dir)) {
        set_error(err, errlen, "cannot create directory '%s'", dir);
        return 0;
    }
    if (!save_sample(sample_smooth(256, 256), dir, "smooth.pgm", PGM_FORMAT_P2, &written, err, errlen)) return written;
    if (!save_sample(sample_edges(256, 256), dir, "edges.pgm", PGM_FORMAT_P2, &written, err, errlen)) return written;
    if (!save_sample(sample_texture(256, 256), dir, "texture.pgm", PGM_FORMAT_P2, &written, err, errlen)) return written;
    if (!save_sample(sample_scene(320, 240), dir, "scene.pgm", PGM_FORMAT_P2, &written, err, errlen)) return written;
    if (!save_sample(sample_scene(320, 240), dir, "scene_binary.pgm", PGM_FORMAT_P5, &written, err, errlen)) return written;

    /* constant-intensity image */
    img = image_create(32, 32, 255);
    if (img != NULL) {
        for (y = 0; y < 32; y++) for (x = 0; x < 32; x++) IMG_AT(img, x, y) = 100;
    }
    if (!save_sample(img, dir, "constant.pgm", PGM_FORMAT_P2, &written, err, errlen)) return written;

    /* low maximum gray value (maxval 15) */
    img = image_create(64, 64, 15);
    if (img != NULL) {
        for (y = 0; y < 64; y++) for (x = 0; x < 64; x++) IMG_AT(img, x, y) = (unsigned char)((x / 4 + y / 16) % 16);
    }
    if (!save_sample(img, dir, "lowrange_15.pgm", PGM_FORMAT_P2, &written, err, errlen)) return written;

    /* small 4x3 image (smaller than a 5x5 neighbourhood) */
    img = image_create(4, 3, 255);
    if (img != NULL) {
        static const unsigned char v[12] = { 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120 };
        for (x = 0; x < 12; x++) img->pixels[x] = v[x];
    }
    if (!save_sample(img, dir, "tiny_4x3.pgm", PGM_FORMAT_P2, &written, err, errlen)) return written;

    return written;
}
