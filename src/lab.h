#ifndef IMGPROC_LAB_H
#define IMGPROC_LAB_H

#include "metrics.h"
#include "intensity.h"
#include "ops.h"
#include "lbp.h"

#define LAB_FILTERS 6
typedef struct {
    Image *noisy, *output[LAB_FILTERS];
    QualityMetrics quality[LAB_FILTERS];
    double ms[LAB_FILTERS], edge_mse[LAB_FILTERS];
    Op noise, filter[LAB_FILTERS];
} FilterLab;

/* Output structs must be empty on entry. All returned images belong to them. */
int lab_filters(FilterLab *lab, const Image *clean, int percent, int seed, char *err, size_t n);
void lab_filters_free(FilterLab *lab);
int lab_csv(const FilterLab *lab, const char *path, char *err, size_t n);
const char *lab_filter_name(int i);

typedef struct {
    Image *stage[5];
    size_t edge_count;
    double *suppressed;
} EdgeLab;

int lab_edges(EdgeLab *lab, const Image *src, double sigma, int low, int high, char *err, size_t n);
void lab_edges_free(EdgeLab *lab);

typedef struct {
    Image *map[2];
    double hist[2][256], l1, chi2;
    int peak_diff;
} TextureLab;

int lab_texture(TextureLab *lab, const Image *a, const Image *b, LbpMode mode, char *err, size_t n);
void lab_texture_free(TextureLab *lab);

int lab_study(const char *dir, char *err, size_t n);

/* Pixel explanations use a replicated 3x3 neighbourhood. */
typedef struct {
    int raw[9], sorted[9], sum;
    double weights[9], smooth, gx, gy, magnitude;
} PixelDetail;
int lab_pixel(const Image *img, int x, int y, double sigma, PixelDetail *d);

typedef struct {
    Histogram hist;
    ImageStats stats;
    QualityMetrics quality;
    double edge_percent;
    int comparable;
} Region;
int lab_region(const Image *img, const Image *reference, int x, int y, int width,
               int height, Region *r, char *err, size_t n);

/* Multi-source breadth-first traversal of the Canny class image.
   0 background, 1 unreached weak, 2 strong, 3 connected weak. */
typedef struct {
    Image *map;
    size_t *queue, head, tail;
    int level;
} EdgeWalk;
int walk_start(EdgeWalk *walk, const Image *classes);
int walk_step(EdgeWalk *walk);
void walk_free(EdgeWalk *walk);

int lab_trial(FilterLab *lab, const Image *clean, int percent, int seed, char *err, size_t n);
#endif
