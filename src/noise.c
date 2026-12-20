/*
 * noise.c - Reproducible pseudo-random noise.
 */
#include "noise.h"
#include "util.h"

#include <math.h>
#include <stdlib.h>
#include "memcheck.h"

#define PI_D 3.14159265358979323846

void rng_seed(Rng *rng, unsigned long long seed)
{
    /* splitmix64 scrambles the seed so that seeds 1, 2, 3 ... differ well */
    unsigned long long z = seed + 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z = z ^ (z >> 31);
    rng->state = z != 0 ? z : 0x2545F4914F6CDD1DULL;
}

unsigned long long rng_next(Rng *rng)
{
    unsigned long long x = rng->state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    rng->state = x;
    return x * 0x2545F4914F6CDD1DULL;
}

double rng_uniform(Rng *rng)
{
    /* 53 random bits -> [0, 1) */
    return (double)(rng_next(rng) >> 11) * (1.0 / 9007199254740992.0);
}

unsigned long rng_range(Rng *rng, unsigned long n)
{
    unsigned long long limit, r;
    if (n <= 1) {
        return 0;
    }
    /* rejection sampling removes modulo bias */
    limit = 0xFFFFFFFFFFFFFFFFULL - (0xFFFFFFFFFFFFFFFFULL % n);
    do {
        r = rng_next(rng);
    } while (r >= limit);
    return (unsigned long)(r % n);
}

double rng_gaussian(Rng *rng)
{
    /* Box-Muller transform */
    double u1, u2;
    do {
        u1 = rng_uniform(rng);
    } while (u1 <= 1e-300);
    u2 = rng_uniform(rng);
    return sqrt(-2.0 * log(u1)) * cos(2.0 * PI_D * u2);
}

Image *noise_salt_pepper(const Image *clean, double density, unsigned long long seed,
                         char *err, size_t errlen)
{
    Image *noisy;
    Rng rng;
    unsigned long n, count, i, *idx;

    if (!(density >= 0.0) || density > 1.0) {
        set_error(err, errlen, "noise density must be within 0..1 (e.g. 0.05 for 5%%)");
        return NULL;
    }
    noisy = image_clone(clean);   /* the clean reference stays untouched */
    if (noisy == NULL) {
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    n = (unsigned long)image_pixel_count(clean);
    count = (unsigned long)floor(density * (double)n + 0.5);
    if (count == 0) {
        return noisy;
    }
    idx = (unsigned long *)mem_alloc((size_t)n * sizeof(unsigned long));
    if (idx == NULL) {
        image_free(noisy);
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    for (i = 0; i < n; i++) {
        idx[i] = i;
    }
    rng_seed(&rng, seed);
    /* partial Fisher-Yates: the first `count` entries become a uniformly
       random set of distinct pixel positions */
    for (i = 0; i < count; i++) {
        unsigned long j = i + rng_range(&rng, n - i);
        unsigned long tmp = idx[i];
        idx[i] = idx[j];
        idx[j] = tmp;
        noisy->pixels[idx[i]] = (unsigned char)(i < count / 2 ? 0 : clean->maxval);
    }
    free(idx);
    return noisy;
}

Image *noise_gaussian(const Image *clean, double sigma, unsigned long long seed,
                      char *err, size_t errlen)
{
    Image *noisy;
    Rng rng;
    size_t i, n;
    if (!(sigma >= 0.0) || sigma > 255.0) {
        set_error(err, errlen, "Gaussian noise sigma must be within 0..255");
        return NULL;
    }
    noisy = image_clone(clean);
    if (noisy == NULL) {
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    rng_seed(&rng, seed);
    n = image_pixel_count(clean);
    for (i = 0; i < n; i++) {
        noisy->pixels[i] = clamp_round(clean->pixels[i] + sigma * rng_gaussian(&rng), clean->maxval);
    }
    return noisy;
}
