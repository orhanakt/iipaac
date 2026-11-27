/*
 * edge.h - Edge detection: Sobel, Prewitt and Canny.
 *
 * Gradient scaling (so thresholds have a clear meaning):
 *   The input is first mapped to the 0..255 range (v * 255 / maxval).
 *   Sobel:   Gx, Gy from the [-1 0 1; -2 0 2; -1 0 1] kernels, divided by 4
 *   Prewitt: Gx, Gy from the [-1 0 1; -1 0 1; -1 0 1] kernels, divided by 3
 *   Magnitude = sqrt(Gx^2 + Gy^2). After the division the magnitude is
 *   the intensity change per pixel in gray levels (0..255 scale): a sharp
 *   step from 0 to 255 gives about 255 for Sobel/Prewitt (max ~360 at
 *   diagonal corners). Edge-strength images clamp this to 0..255 and then
 *   rescale to the image's maxval.
 *   Canny uses the same normalised Sobel magnitude after Gaussian
 *   smoothing, so its low/high thresholds are also gray levels per pixel.
 * Intermediate gradients are kept in double precision.
 * Borders use replication, as for the filters.
 */
#ifndef EDGE_H
#define EDGE_H

#include <stddef.h>
#include "image.h"

typedef enum { EDGE_SOBEL = 0, EDGE_PREWITT = 1 } EdgeKernel;

/* Normalised gradients of an image (0..255 scale). gx, gy, mag may be
 * NULL if not needed. Each buffer holds width*height doubles. */
void edge_gradients(const Image *src, EdgeKernel kernel, double *gx, double *gy, double *mag);

/* Gradients of a double buffer (already 0..255 scaled), Sobel normalised. */
void edge_gradients_double(const double *in, int w, int h, EdgeKernel kernel,
                           double *gx, double *gy, double *mag);

/* Edge-strength image. threshold < 0: grayscale strength;
 * threshold >= 0: binary map (maxval where magnitude >= threshold). */
Image *edge_detect(const Image *src, EdgeKernel kernel, double threshold,
                   char *err, size_t errlen);

/* Optional intermediate results of Canny (each width*height). */
typedef struct {
    double *smoothed;       /* Gaussian-smoothed input (0..255)        */
    double *magnitude;      /* gradient magnitude                      */
    double *direction;      /* gradient direction in radians           */
    double *suppressed;     /* magnitude after non-maximum suppression */
    unsigned char *classes; /* 0 = none, 1 = weak, 2 = strong          */
} CannyStages;

/* Complete Canny detector: Gaussian smoothing (sigma, kernel size
 * 2*ceil(3 sigma)+1), Sobel gradient magnitude and direction,
 * non-maximum suppression, double threshold, hysteresis edge tracking.
 * Requires 0 <= low < high. Output: maxval = edge, 0 = background.
 * stages may be NULL; if given, its buffers are allocated and must be
 * released with canny_stages_free. */
Image *edge_canny(const Image *src, double sigma, double low, double high,
                  CannyStages *stages, char *err, size_t errlen);

void canny_stages_free(CannyStages *stages);

/* Non-maximum suppression on magnitude/direction buffers. */
void canny_nonmax_suppression(const double *mag, const double *dir, int w, int h,
                              double *out);

/* Double threshold + hysteresis on a suppressed magnitude buffer.
 * Strong pixels (>= high) are edges; weak pixels (low <= m < high) are
 * kept when they are connected to a strong pixel through a chain of
 * 8-connected weak pixels (iterative flood fill, any chain length).
 * edges receives 1 for edge pixels and 0 otherwise; classes (optional)
 * receives 0/1/2. Returns 1 on success, 0 on allocation failure. */
int canny_hysteresis(const double *nms, int w, int h, double low, double high,
                     unsigned char *edges, unsigned char *classes);

#endif
