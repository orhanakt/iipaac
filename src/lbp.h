/*
 * lbp.h - Local Binary Pattern texture descriptor.
 *
 * Neighbour traversal order and bit significance (basic 8-neighbour LBP):
 *
 *        +-----+-----+-----+
 *        | b7  | b6  | b5  |      b7 = top-left      (weight 128, MSB)
 *        +-----+-----+-----+      b6 = top           (weight  64)
 *        | b0  |  c  | b4  |      b5 = top-right     (weight  32)
 *        +-----+-----+-----+      b4 = right         (weight  16)
 *        | b1  | b2  | b3  |      b3 = bottom-right  (weight   8)
 *        +-----+-----+-----+      b2 = bottom        (weight   4)
 *                                 b1 = bottom-left   (weight   2)
 *                                 b0 = left          (weight   1, LSB)
 *
 * i.e. the neighbours are visited CLOCKWISE starting at the top-left
 * pixel, and the first visited neighbour is the most significant bit.
 * Bit = 1 if neighbour >= centre, else 0.
 *
 * Border policy: border pixels (first/last row and column) have an
 * incomplete neighbourhood; they are set to 0 in the LBP image and are
 * EXCLUDED from the histogram. Images narrower or shorter than 3 pixels
 * therefore have no valid LBP codes.
 */
#ifndef LBP_H
#define LBP_H

#include <stddef.h>
#include "image.h"

typedef enum {
    LBP_BASIC = 0,     /* 256 codes                                        */
    LBP_RI = 1,        /* rotation-invariant: min over 8 circular shifts   */
    LBP_UNIFORM = 2    /* rotation-invariant uniform (riu2): 10 codes 0..9 */
} LbpMode;

typedef enum {
    LBP_DIST_L1 = 0,           /* sum of absolute differences (0..2)  */
    LBP_DIST_CHI2 = 1,         /* chi-square distance                 */
    LBP_DIST_INTERSECTION = 2  /* 1 - histogram intersection (0..1)   */
} LbpDistance;

/* Basic LBP code of interior pixel (x, y). */
unsigned char lbp_code_at(const Image *img, int x, int y);

/* Rotation-invariant code: minimum value over the 8 circular bit rotations. */
unsigned char lbp_rotation_min(unsigned char code);

/* Number of 0/1 transitions in the circular 8-bit pattern. */
int lbp_transitions(unsigned char code);

/* Map a basic code to the requested mode. */
unsigned char lbp_map_code(unsigned char code, LbpMode mode);

/* LBP image (maxval 255). For LBP_UNIFORM the codes 0..9 are scaled by
 * 28 for visibility. Returns NULL (err set) for images smaller than 3x3. */
Image *lbp_image(const Image *src, LbpMode mode, char *err, size_t errlen);

/* Normalised 256-bin LBP histogram of the interior pixels (sum = 1).
 * Returns the number of pixels used, or 0 if the image is smaller than
 * 3x3 (err set). */
size_t lbp_histogram(const Image *src, LbpMode mode, double hist[256],
                     char *err, size_t errlen);

/* Distance between two normalised histograms. Smaller = more similar. */
double lbp_distance(const double a[256], const double b[256], LbpDistance kind);

const char *lbp_mode_name(LbpMode mode);
const char *lbp_distance_name(LbpDistance kind);

#endif
