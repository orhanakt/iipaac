/*
 * noise.h - Reproducible noise generation.
 *
 * A self-contained 64-bit PRNG (splitmix64 seeding + xorshift64*) is used
 * instead of rand(), so the same seed gives the same noise on every
 * compiler and operating system.
 */
#ifndef NOISE_H
#define NOISE_H

#include <stddef.h>
#include "image.h"

typedef struct {
    unsigned long long state;
} Rng;

void rng_seed(Rng *rng, unsigned long long seed);
unsigned long long rng_next(Rng *rng);
double rng_uniform(Rng *rng);                       /* [0, 1)            */
unsigned long rng_range(Rng *rng, unsigned long n); /* unbiased [0, n)   */
double rng_gaussian(Rng *rng);                      /* N(0, 1)           */

/* Salt-and-pepper noise. EXACTLY round(density * N) distinct pixels are
 * chosen (partial Fisher-Yates shuffle); half of them become 0 (pepper)
 * and the rest maxval (salt). The clean image is not modified: a new
 * image is returned. density in [0, 1]. */
Image *noise_salt_pepper(const Image *clean, double density, unsigned long long seed,
                         char *err, size_t errlen);

/* Extension: additive Gaussian noise with standard deviation sigma
 * (in gray levels of the image's own range). */
Image *noise_gaussian(const Image *clean, double sigma, unsigned long long seed,
                      char *err, size_t errlen);

#endif
