/*
 * lbp.c - Local Binary Patterns (see lbp.h for the bit layout).
 */
#include "lbp.h"
#include "util.h"

#include <math.h>
#include <string.h>

/* clockwise from top-left; index 0 -> bit 7 (MSB) ... index 7 -> bit 0 */
static const int NB_DX[8] = { -1, 0, 1, 1, 1, 0, -1, -1 };
static const int NB_DY[8] = { -1, -1, -1, 0, 1, 1, 1, 0 };

unsigned char lbp_code_at(const Image *img, int x, int y)
{
    int center = IMG_AT(img, x, y), p, code = 0;
    for (p = 0; p < 8; p++) {
        int v = IMG_AT(img, x + NB_DX[p], y + NB_DY[p]);
        if (v >= center) {
            code |= 1 << (7 - p);
        }
    }
    return (unsigned char)code;
}

unsigned char lbp_rotation_min(unsigned char code)
{
    unsigned best = code, c = code;
    int r;
    for (r = 1; r < 8; r++) {
        c = ((c >> 1) | ((c & 1u) << 7)) & 0xFFu;
        if (c < best) {
            best = c;
        }
    }
    return (unsigned char)best;
}

int lbp_transitions(unsigned char code)
{
    int t = 0, i;
    for (i = 0; i < 8; i++) {
        int a = (code >> i) & 1;
        int b = (code >> ((i + 1) % 8)) & 1;
        if (a != b) {
            t++;
        }
    }
    return t;
}

unsigned char lbp_map_code(unsigned char code, LbpMode mode)
{
    if (mode == LBP_RI) {
        return lbp_rotation_min(code);
    }
    if (mode == LBP_UNIFORM) {
        if (lbp_transitions(code) <= 2) {
            int ones = 0, i;
            for (i = 0; i < 8; i++) {
                ones += (code >> i) & 1;
            }
            return (unsigned char)ones;   /* 0..8 */
        }
        return 9;                         /* all non-uniform patterns */
    }
    return code;
}

Image *lbp_image(const Image *src, LbpMode mode, char *err, size_t errlen)
{
    Image *dst;
    int x, y;
    if (src->width < 3 || src->height < 3) {
        set_error(err, errlen, "LBP needs an image of at least 3x3 pixels");
        return NULL;
    }
    dst = image_create(src->width, src->height, 255);
    if (dst == NULL) {
        set_error(err, errlen, "out of memory");
        return NULL;
    }
    for (y = 1; y < src->height - 1; y++) {
        for (x = 1; x < src->width - 1; x++) {
            unsigned char c = lbp_map_code(lbp_code_at(src, x, y), mode);
            IMG_AT(dst, x, y) = (unsigned char)(mode == LBP_UNIFORM ? c * 28 : c);
        }
    }
    return dst;  /* border pixels stay 0 */
}

size_t lbp_histogram(const Image *src, LbpMode mode, double hist[256],
                     char *err, size_t errlen)
{
    unsigned long counts[256];
    size_t used;
    int x, y, i;
    memset(counts, 0, sizeof counts);
    for (i = 0; i < 256; i++) {
        hist[i] = 0.0;
    }
    if (src->width < 3 || src->height < 3) {
        set_error(err, errlen, "LBP needs an image of at least 3x3 pixels");
        return 0;
    }
    for (y = 1; y < src->height - 1; y++) {
        for (x = 1; x < src->width - 1; x++) {
            counts[lbp_map_code(lbp_code_at(src, x, y), mode)]++;
        }
    }
    used = (size_t)(src->width - 2) * (size_t)(src->height - 2);
    for (i = 0; i < 256; i++) {
        hist[i] = (double)counts[i] / (double)used;
    }
    return used;
}

double lbp_distance(const double a[256], const double b[256], LbpDistance kind)
{
    double d = 0.0;
    int i;
    for (i = 0; i < 256; i++) {
        if (kind == LBP_DIST_CHI2) {
            double s = a[i] + b[i];
            if (s > 0.0) {
                d += (a[i] - b[i]) * (a[i] - b[i]) / s;
            }
        } else if (kind == LBP_DIST_INTERSECTION) {
            d += a[i] < b[i] ? a[i] : b[i];
        } else {
            d += fabs(a[i] - b[i]);
        }
    }
    if (kind == LBP_DIST_INTERSECTION) {
        d = 1.0 - d;
        if (d < 0.0) d = 0.0;
    }
    return d;
}

const char *lbp_mode_name(LbpMode mode)
{
    switch (mode) {
    case LBP_RI: return "ri";
    case LBP_UNIFORM: return "uniform";
    default: return "basic";
    }
}

const char *lbp_distance_name(LbpDistance kind)
{
    switch (kind) {
    case LBP_DIST_CHI2: return "chi-square";
    case LBP_DIST_INTERSECTION: return "1 - intersection";
    default: return "L1 (sum of absolute differences)";
    }
}
