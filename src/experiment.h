/*
 * experiment.h - Required experimental investigation:
 *   "How do filter type and neighbourhood size affect the removal of
 *    salt-and-pepper noise and the preservation of image detail?"
 *
 * For every clean image, noise density and seed (default 10 seeds), ONE
 * noisy image is generated
 * (recorded seed) and every filter configuration is applied to
 * that same noisy image. Measured: MSE, PSNR, SSIM, MAE, MSE restricted
 * to edge pixels / flat pixels of the clean image (detail preservation),
 * and processing time. Results are mean +- sd over the seeds, and the
 * hypotheses are tested with paired differences and 95% confidence intervals.
 * Supplementary: Canny with several threshold settings on one image.
 */
#ifndef EXPERIMENT_H
#define EXPERIMENT_H

#include <stddef.h>

#define EXP_MAX_DENSITIES 8
#define EXP_MAX_SIZES 4

typedef struct {
    double densities[EXP_MAX_DENSITIES];
    int ndensities;
    int sizes[EXP_MAX_SIZES];
    int nsizes;
    int include_gaussian;       /* extension: also test a Gaussian filter */
    double gaussian_sigma;
    unsigned long long base_seed;
    int nseeds;                 /* independent noise seeds per condition  */
    int repetitions;            /* timing repetitions per measurement     */
    double edge_threshold;      /* Sobel magnitude defining "edge" pixels */
    int save_images;            /* write noisy/filtered images (PGM+BMP)  */
} ExperimentConfig;

int experiment_verify(const char *dir, char *err, size_t n);
void experiment_default_config(ExperimentConfig *cfg);

/* Run the noise-removal experiment on the given images, writing all
 * results into outdir. Returns 1 on success. */
int experiment_run(const ExperimentConfig *cfg, const char *outdir,
                   const char **images, int nimages, char *err, size_t errlen);

/* Supplementary Canny investigation: three (or more) threshold settings
 * on one image; images and intermediate stages written into outdir. */
int experiment_canny(const char *image, const char *outdir, char *err, size_t errlen);

#endif
