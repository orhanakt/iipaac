/*
 * samples.h - Deterministic generation of clean test images with
 * different characteristics (smooth regions, sharp boundaries, fine
 * texture, a mixed scene, and small/special images for tests and demos).
 */
#ifndef SAMPLES_H
#define SAMPLES_H

#include <stddef.h>
#include "image.h"

Image *sample_smooth(int w, int h);   /* smooth gradients and soft blobs     */
Image *sample_edges(int w, int h);    /* piecewise-constant shapes           */
Image *sample_texture(int w, int h);  /* fine periodic + random texture      */
Image *sample_scene(int w, int h);    /* mixture of all of the above         */

/* Write all sample images into dir. Returns number of files written. */
int samples_generate(const char *dir, char *err, size_t errlen);

#endif
