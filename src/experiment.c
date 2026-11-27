/*
 * experiment.c - Salt-and-pepper denoising experiment and Canny study.
 */
#include "experiment.h"
#include "edge.h"
#include "filter.h"
#include "image_io.h"
#include "metrics.h"
#include "noise.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    char filter[16];
    int k;
    double mse, psnr, ssim, mae, mse_edge, mse_flat;
    double t_mean, t_min, t_max;
} ExpRow;

void experiment_default_config(ExperimentConfig *cfg)
{
    memset(cfg, 0, sizeof *cfg);
    cfg->densities[0] = 0.05;
    cfg->densities[1] = 0.10;
    cfg->densities[2] = 0.20;
    cfg->ndensities = 3;
    cfg->sizes[0] = 3;
    cfg->sizes[1] = 5;
    cfg->nsizes = 2;
    cfg->include_gaussian = 1;
    cfg->gaussian_sigma = 1.0;
    cfg->base_seed = 20261128ULL;
    cfg->repetitions = 5;
    cfg->edge_threshold = 20.0;
    cfg->save_images = 1;
}

static void psnr_text(double psnr, char *buf, size_t n)
{
    if (psnr >= HUGE_VAL) {
        snprintf(buf, n, "inf");
    } else {
        snprintf(buf, n, "%.4f", psnr);
    }
}

/* MSE restricted to pixels where mask == want */
static double masked_mse(const Image *a, const Image *b, const unsigned char *mask, int want)
{
    size_t i, n = image_pixel_count(a), cnt = 0;
    double sum = 0.0;
    for (i = 0; i < n; i++) {
        if (mask[i] == want) {
            double d = (double)a->pixels[i] - (double)b->pixels[i];
            sum += d * d;
            cnt++;
        }
    }
    return cnt > 0 ? sum / (double)cnt : -1.0;   /* -1: no such pixels (n/a) */
}

static const char *num_or_na(double v, char *buf, size_t n)
{
    if (v < 0.0) {
        snprintf(buf, n, "n/a");
    } else {
        snprintf(buf, n, "%.2f", v);
    }
    return buf;
}

static const char *csv_num(double v, char *buf, size_t n)
{
    if (v < 0.0) {
        snprintf(buf, n, "NA");
    } else {
        snprintf(buf, n, "%.6f", v);
    }
    return buf;
}

static void save_both(const Image *img, const char *dir, const char *stem)
{
    char name[PATH_LEN], path[PATH_LEN], err[ERR_LEN];
    snprintf(name, sizeof name, "%s.pgm", stem);
    util_path_join(path, sizeof path, dir, name);
    if (!pgm_save(img, path, PGM_FORMAT_P2, err, sizeof err)) {
        fprintf(stderr, "  warning: %s\n", err);
    }
    snprintf(name, sizeof name, "%s.bmp", stem);
    util_path_join(path, sizeof path, dir, name);
    if (!bmp_save(img, path, err, sizeof err)) {
        fprintf(stderr, "  warning: %s\n", err);
    }
}

static Image *run_filter(const Image *noisy, const char *filter, int k, double sigma)
{
    char err[ERR_LEN];
    if (strcmp(filter, "mean") == 0) return filter_mean(noisy, k, err, sizeof err);
    if (strcmp(filter, "median") == 0) return filter_median(noisy, k, err, sizeof err);
    return filter_gaussian(noisy, k, sigma, err, sizeof err);
}

static int write_config(const ExperimentConfig *cfg, const char *outdir,
                        const char **images, int nimages)
{
    char path[PATH_LEN], stamp[64];
    FILE *f;
    int i;
    time_t now = time(NULL);
    struct tm *tmv = localtime(&now);
    if (tmv != NULL) {
        strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", tmv);
    } else {
        snprintf(stamp, sizeof stamp, "unknown");
    }
    util_path_join(path, sizeof path, outdir, "experiment_config.txt");
    f = fopen(path, "w");
    if (f == NULL) {
        return 0;
    }
    fprintf(f, "Experiment configuration (written automatically by imgproc)\n");
    fprintf(f, "Run at: %s\n\n", stamp);
    fprintf(f, "Research question: How do filter type and neighbourhood size affect the removal\n");
    fprintf(f, "of salt-and-pepper noise and the preservation of image detail?\n\n");
    fprintf(f, "Hypothesis: the median filter gives a lower MSE / higher PSNR than the mean filter\n");
    fprintf(f, "at every density, because impulse values are outliers that the median ignores while\n");
    fprintf(f, "the mean spreads them into the neighbourhood. Larger (5x5) windows remove more noise\n");
    fprintf(f, "at high densities but blur fine detail (higher edge-region MSE), so 3x3 should win at\n");
    fprintf(f, "low densities and 5x5 may win at 20%% density, especially on smooth images.\n\n");
    fprintf(f, "Independent variables: filter type, neighbourhood size, noise density, image\n");
    fprintf(f, "Dependent variables:   MSE, PSNR, SSIM, MAE, edge-region MSE, flat-region MSE, time\n");
    fprintf(f, "Controlled: same noisy image for every filter, fixed seeds, replicate border policy\n\n");
    fprintf(f, "Images:\n");
    for (i = 0; i < nimages; i++) {
        fprintf(f, "  [%d] %s\n", i, images[i]);
    }
    fprintf(f, "Noise densities:");
    for (i = 0; i < cfg->ndensities; i++) fprintf(f, " %.2f", cfg->densities[i]);
    fprintf(f, "\nNeighbourhood sizes:");
    for (i = 0; i < cfg->nsizes; i++) fprintf(f, " %dx%d", cfg->sizes[i], cfg->sizes[i]);
    fprintf(f, "\nFilters: mean, median%s\n", cfg->include_gaussian ? ", gaussian (extension)" : "");
    if (cfg->include_gaussian) fprintf(f, "Gaussian sigma: %.3f\n", cfg->gaussian_sigma);
    fprintf(f, "Seed for image i, density j: %llu + 1000*i + j\n", cfg->base_seed);
    fprintf(f, "Timing repetitions per configuration: %d (wall clock, high-resolution timer)\n",
            cfg->repetitions);
    fprintf(f, "Edge pixels: Sobel magnitude of the CLEAN image >= %.1f gray levels/pixel\n",
            cfg->edge_threshold);
    fprintf(f, "Boundary policy: replication. PSNR = 10 log10(MAX^2/MSE); 'inf' when MSE = 0.\n");
    fclose(f);
    return 1;
}

int experiment_run(const ExperimentConfig *cfg, const char *outdir,
                   const char **images, int nimages, char *err, size_t errlen)
{
    char path[PATH_LEN], imgdir[PATH_LEN], stem[PATH_LEN], base[256], ptxt[32];
    FILE *csv = NULL, *raw = NULL, *md = NULL;
    const char *filters[3] = { "mean", "median", "gaussian" };
    int nfilters = cfg->include_gaussian ? 3 : 2;
    int im, di, fi, si, rep;
    /* accumulated averages over images: [density][filter][size] */
    double avg_psnr[EXP_MAX_DENSITIES][3][EXP_MAX_SIZES];
    double avg_ssim[EXP_MAX_DENSITIES][3][EXP_MAX_SIZES];
    double avg_edge[EXP_MAX_DENSITIES][3][EXP_MAX_SIZES];
    double avg_time[EXP_MAX_DENSITIES][3][EXP_MAX_SIZES];
    int avg_edge_n[EXP_MAX_DENSITIES][3][EXP_MAX_SIZES];
    double avg_noisy_psnr[EXP_MAX_DENSITIES];
    char e1[32], e2[32];
    int avg_count = 0, inf_seen = 0;

    memset(avg_psnr, 0, sizeof avg_psnr);
    memset(avg_ssim, 0, sizeof avg_ssim);
    memset(avg_edge, 0, sizeof avg_edge);
    memset(avg_edge_n, 0, sizeof avg_edge_n);
    memset(avg_time, 0, sizeof avg_time);
    memset(avg_noisy_psnr, 0, sizeof avg_noisy_psnr);

    if (nimages < 1) {
        set_error(err, errlen, "no images given for the experiment");
        return 0;
    }
    if (!util_mkdir(outdir)) {
        set_error(err, errlen, "cannot create output directory '%s'", outdir);
        return 0;
    }
    util_path_join(imgdir, sizeof imgdir, outdir, "images");
    if (cfg->save_images && !util_mkdir(imgdir)) {
        set_error(err, errlen, "cannot create directory '%s'", imgdir);
        return 0;
    }
    if (!write_config(cfg, outdir, images, nimages)) {
        set_error(err, errlen, "cannot write experiment_config.txt in '%s'", outdir);
        return 0;
    }
    util_path_join(path, sizeof path, outdir, "experiment_results.csv");
    csv = fopen(path, "w");
    util_path_join(path, sizeof path, outdir, "experiment_timings_raw.csv");
    raw = fopen(path, "w");
    util_path_join(path, sizeof path, outdir, "experiment_summary.md");
    md = fopen(path, "w");
    if (csv == NULL || raw == NULL || md == NULL) {
        if (csv) fclose(csv);
        if (raw) fclose(raw);
        if (md) fclose(md);
        set_error(err, errlen, "cannot create result files in '%s'", outdir);
        return 0;
    }
    fprintf(csv, "image,density,seed,filter,k,mse,psnr_db,ssim,mae,mse_edge,mse_flat,"
                 "time_ms_mean,time_ms_min,time_ms_max,repetitions\n");
    fprintf(raw, "image,density,filter,k,repetition,time_ms\n");
    fprintf(md, "# Salt-and-pepper noise removal experiment\n\n");
    fprintf(md, "Generated by `imgproc --experiment`. Configuration: see `experiment_config.txt`; ");
    fprintf(md, "raw data: `experiment_results.csv`, `experiment_timings_raw.csv`.\n\n");
    fprintf(md, "PSNR in dB (higher is better), SSIM (1 = identical), edge MSE = MSE on pixels "
                "that are edges in the clean image (lower = detail better preserved), time in ms "
                "(mean of %d runs).\n\n", cfg->repetitions);

    for (im = 0; im < nimages; im++) {
        Image *clean = pgm_load(images[im], NULL, err, errlen);
        double *mag;
        unsigned char *mask;
        size_t n, i, edge_count = 0;
        if (clean == NULL) {
            fclose(csv); fclose(raw); fclose(md);
            return 0;
        }
        util_basename_noext(images[im], base, sizeof base);
        n = image_pixel_count(clean);
        mag = (double *)malloc(n * sizeof(double));
        mask = (unsigned char *)malloc(n);
        if (mag == NULL || mask == NULL) {
            free(mag); free(mask); image_free(clean);
            fclose(csv); fclose(raw); fclose(md);
            set_error(err, errlen, "out of memory");
            return 0;
        }
        edge_gradients(clean, EDGE_SOBEL, NULL, NULL, mag);
        for (i = 0; i < n; i++) {
            mask[i] = (unsigned char)(mag[i] >= cfg->edge_threshold);
            edge_count += mask[i];
        }
        free(mag);
        printf("\n  Image %s (%dx%d): %.1f%% edge pixels\n", base, clean->width, clean->height,
               100.0 * (double)edge_count / (double)n);
        fprintf(md, "## %s (%dx%d, %.1f%% edge pixels)\n\n", base, clean->width, clean->height,
                100.0 * (double)edge_count / (double)n);
        fprintf(md, "| density | filter | size | MSE | PSNR (dB) | SSIM | edge MSE | flat MSE | time (ms) |\n");
        fprintf(md, "|---|---|---|---:|---:|---:|---:|---:|---:|\n");
        if (cfg->save_images) {
            snprintf(stem, sizeof stem, "%s_clean", base);
            save_both(clean, imgdir, stem);
        }
        printf("  %-8s %-9s %-5s %10s %10s %8s %10s %9s\n", "density", "filter", "size",
               "MSE", "PSNR", "SSIM", "edgeMSE", "time ms");

        for (di = 0; di < cfg->ndensities; di++) {
            double density = cfg->densities[di];
            unsigned long long seed = cfg->base_seed + 1000ULL * (unsigned long long)im + (unsigned long long)di;
            Image *noisy = noise_salt_pepper(clean, density, seed, err, errlen);
            QualityMetrics qm;
            if (noisy == NULL) {
                free(mask); image_free(clean);
                fclose(csv); fclose(raw); fclose(md);
                return 0;
            }
            metrics_compare(clean, noisy, &qm, NULL, 0);
            psnr_text(qm.psnr, ptxt, sizeof ptxt);
            fprintf(csv, "%s,%.2f,%llu,none,0,%.6f,%s,%.6f,%.6f,%s,%s,0,0,0,0\n", base, density,
                    seed, qm.mse, ptxt, qm.ssim, qm.mae,
                    csv_num(masked_mse(clean, noisy, mask, 1), e1, sizeof e1),
                    csv_num(masked_mse(clean, noisy, mask, 0), e2, sizeof e2));
            fprintf(md, "| %.0f%% | (noisy) | - | %.2f | %.2f | %.4f | %s | %s | - |\n",
                    density * 100.0, qm.mse, qm.psnr, qm.ssim,
                    num_or_na(masked_mse(clean, noisy, mask, 1), e1, sizeof e1),
                    num_or_na(masked_mse(clean, noisy, mask, 0), e2, sizeof e2));
            printf("  %-8.2f %-9s %-5s %10.2f %10.2f %8.4f %10s %9s\n", density, "(noisy)", "-",
                   qm.mse, qm.psnr, qm.ssim, num_or_na(masked_mse(clean, noisy, mask, 1), e1, sizeof e1), "-");
            avg_noisy_psnr[di] += qm.psnr;
            if (cfg->save_images) {
                snprintf(stem, sizeof stem, "%s_noisy_%02d", base, (int)(density * 100.0 + 0.5));
                save_both(noisy, imgdir, stem);
            }

            for (fi = 0; fi < nfilters; fi++) {
                for (si = 0; si < cfg->nsizes; si++) {
                    ExpRow row;
                    Image *out = NULL;
                    int k = cfg->sizes[si];
                    memset(&row, 0, sizeof row);
                    snprintf(row.filter, sizeof row.filter, "%s", filters[fi]);
                    row.k = k;
                    row.t_min = 1e30;
                    for (rep = 0; rep < cfg->repetitions; rep++) {
                        double t0 = timer_seconds(), dt;
                        Image *tmp = run_filter(noisy, filters[fi], k, cfg->gaussian_sigma);
                        dt = (timer_seconds() - t0) * 1000.0;
                        if (tmp == NULL) {
                            image_free(out); image_free(noisy); free(mask); image_free(clean);
                            fclose(csv); fclose(raw); fclose(md);
                            set_error(err, errlen, "filter %s %d failed", filters[fi], k);
                            return 0;
                        }
                        fprintf(raw, "%s,%.2f,%s,%d,%d,%.6f\n", base, density, filters[fi], k, rep + 1, dt);
                        row.t_mean += dt;
                        if (dt < row.t_min) row.t_min = dt;
                        if (dt > row.t_max) row.t_max = dt;
                        image_free(out);
                        out = tmp;   /* keep the last result */
                    }
                    row.t_mean /= cfg->repetitions;
                    metrics_compare(clean, out, &qm, NULL, 0);
                    row.mse = qm.mse;
                    row.psnr = qm.psnr;
                    row.ssim = qm.ssim;
                    row.mae = qm.mae;
                    row.mse_edge = masked_mse(clean, out, mask, 1);
                    row.mse_flat = masked_mse(clean, out, mask, 0);
                    if (qm.perfect) inf_seen = 1;
                    psnr_text(row.psnr, ptxt, sizeof ptxt);
                    fprintf(csv, "%s,%.2f,%llu,%s,%d,%.6f,%s,%.6f,%.6f,%s,%s,%.6f,%.6f,%.6f,%d\n",
                            base, density, seed, row.filter, k, row.mse, ptxt, row.ssim, row.mae,
                            csv_num(row.mse_edge, e1, sizeof e1), csv_num(row.mse_flat, e2, sizeof e2),
                            row.t_mean, row.t_min, row.t_max, cfg->repetitions);
                    fprintf(md, "| %.0f%% | %s | %dx%d | %.2f | %s | %.4f | %s | %s | %.3f |\n",
                            density * 100.0, row.filter, k, k, row.mse, ptxt, row.ssim,
                            num_or_na(row.mse_edge, e1, sizeof e1), num_or_na(row.mse_flat, e2, sizeof e2),
                            row.t_mean);
                    printf("  %-8.2f %-9s %dx%-3d %10.2f %10s %8.4f %10s %9.3f\n", density,
                           row.filter, k, k, row.mse, ptxt, row.ssim,
                           num_or_na(row.mse_edge, e1, sizeof e1), row.t_mean);
                    avg_psnr[di][fi][si] += row.psnr >= HUGE_VAL ? 100.0 : row.psnr;
                    avg_ssim[di][fi][si] += row.ssim;
                    if (row.mse_edge >= 0.0) {
                        avg_edge[di][fi][si] += row.mse_edge;
                        avg_edge_n[di][fi][si]++;
                    }
                    avg_time[di][fi][si] += row.t_mean;
                    if (cfg->save_images) {
                        snprintf(stem, sizeof stem, "%s_%s%d_%02d", base, row.filter, k,
                                 (int)(density * 100.0 + 0.5));
                        save_both(out, imgdir, stem);
                    }
                    image_free(out);
                }
            }
            image_free(noisy);
        }
        fprintf(md, "\n");
        free(mask);
        image_free(clean);
        avg_count++;
    }

    /* averages over all images */
    fprintf(md, "## Average over all %d images\n\n", avg_count);
    fprintf(md, "Edge MSE is averaged only over images that contain edge pixels "
                "(a purely smooth image has none, shown as n/a above).\n\n");
    fprintf(md, "| density | filter | size | mean PSNR (dB) | mean SSIM | mean edge MSE | mean time (ms) |\n");
    fprintf(md, "|---|---|---|---:|---:|---:|---:|\n");
    printf("\n  Average over %d image(s):\n", avg_count);
    printf("  %-8s %-9s %-5s %10s %8s %10s %9s\n", "density", "filter", "size", "PSNR", "SSIM",
           "edgeMSE", "time ms");
    for (di = 0; di < cfg->ndensities; di++) {
        int best_f = 0, best_s = 0;
        fprintf(md, "| %.0f%% | (noisy) | - | %.2f | - | - | - |\n", cfg->densities[di] * 100.0,
                avg_noisy_psnr[di] / avg_count);
        for (fi = 0; fi < nfilters; fi++) {
            for (si = 0; si < cfg->nsizes; si++) {
                double p = avg_psnr[di][fi][si] / avg_count;
                double em = avg_edge_n[di][fi][si] > 0 ? avg_edge[di][fi][si] / avg_edge_n[di][fi][si] : -1.0;
                fprintf(md, "| %.0f%% | %s | %dx%d | %.2f | %.4f | %s | %.3f |\n",
                        cfg->densities[di] * 100.0, filters[fi], cfg->sizes[si], cfg->sizes[si], p,
                        avg_ssim[di][fi][si] / avg_count, num_or_na(em, e1, sizeof e1),
                        avg_time[di][fi][si] / avg_count);
                printf("  %-8.2f %-9s %dx%-3d %10.2f %8.4f %10s %9.3f\n", cfg->densities[di],
                       filters[fi], cfg->sizes[si], cfg->sizes[si], p,
                       avg_ssim[di][fi][si] / avg_count, num_or_na(em, e1, sizeof e1),
                       avg_time[di][fi][si] / avg_count);
                if (avg_psnr[di][fi][si] > avg_psnr[di][best_f][best_s]) {
                    best_f = fi;
                    best_s = si;
                }
            }
        }
        printf("  -> best at %.0f%%: %s %dx%d\n", cfg->densities[di] * 100.0, filters[best_f],
               cfg->sizes[best_s], cfg->sizes[best_s]);
    }
    fprintf(md, "\n## Best configuration per density (highest mean PSNR)\n\n");
    for (di = 0; di < cfg->ndensities; di++) {
        int best_f = 0, best_s = 0;
        for (fi = 0; fi < nfilters; fi++) {
            for (si = 0; si < cfg->nsizes; si++) {
                if (avg_psnr[di][fi][si] > avg_psnr[di][best_f][best_s]) {
                    best_f = fi;
                    best_s = si;
                }
            }
        }
        fprintf(md, "- %.0f%% noise: **%s %dx%d** (%.2f dB)\n", cfg->densities[di] * 100.0,
                filters[best_f], cfg->sizes[best_s], cfg->sizes[best_s],
                avg_psnr[di][best_f][best_s] / avg_count);
    }
    if (inf_seen) {
        fprintf(md, "\nNote: at least one filter reproduced the clean image exactly; its PSNR is "
                    "reported as `inf` (perfect reconstruction) and counted as 100 dB in averages.\n");
    }
    fclose(csv);
    fclose(raw);
    fclose(md);
    printf("\n  Results written to %s/ (experiment_results.csv, experiment_timings_raw.csv,\n"
           "  experiment_summary.md, experiment_config.txt%s)\n", outdir,
           cfg->save_images ? ", images/" : "");
    return 1;
}

static void save_double_buffer(const double *buf, int w, int h, double maxv, const char *dir,
                               const char *stem)
{
    Image *img = image_create(w, h, 255);
    size_t i, n = (size_t)w * (size_t)h;
    if (img == NULL) {
        return;
    }
    if (maxv <= 0.0) {
        maxv = 1.0;
    }
    for (i = 0; i < n; i++) {
        img->pixels[i] = clamp_round(buf[i] * 255.0 / maxv, 255);
    }
    save_both(img, dir, stem);
    image_free(img);
}

int experiment_canny(const char *image, const char *outdir, char *err, size_t errlen)
{
    static const double settings[4][3] = {
        { 1.4, 3.0, 8.0 },      /* low thresholds: texture becomes edges */
        { 1.4, 10.0, 25.0 },    /* medium                                */
        { 1.4, 25.0, 50.0 },    /* high thresholds: only strong edges    */
        { 2.5, 10.0, 25.0 }     /* stronger smoothing, medium thresholds */
    };
    char path[PATH_LEN], base[256], stem[PATH_LEN];
    Image *src;
    FILE *f;
    int s;

    src = pgm_load(image, NULL, err, errlen);
    if (src == NULL) {
        return 0;
    }
    if (!util_mkdir(outdir)) {
        image_free(src);
        set_error(err, errlen, "cannot create directory '%s'", outdir);
        return 0;
    }
    util_basename_noext(image, base, sizeof base);
    util_path_join(path, sizeof path, outdir, "canny_settings.csv");
    f = fopen(path, "w");
    if (f == NULL) {
        image_free(src);
        set_error(err, errlen, "cannot create '%s'", path);
        return 0;
    }
    fprintf(f, "image,sigma,low,high,edge_pixels,edge_percent,time_ms,output\n");
    snprintf(stem, sizeof stem, "%s_input", base);
    save_both(src, outdir, stem);
    printf("\n  Canny threshold study on %s\n", image);
    for (s = 0; s < 4; s++) {
        CannyStages st;
        double t0 = timer_seconds(), dt;
        Image *edges = edge_canny(src, settings[s][0], settings[s][1], settings[s][2],
                                  &st, err, errlen);
        size_t i, n, cnt = 0;
        if (edges == NULL) {
            fclose(f);
            image_free(src);
            return 0;
        }
        dt = (timer_seconds() - t0) * 1000.0;
        n = image_pixel_count(edges);
        for (i = 0; i < n; i++) {
            cnt += edges->pixels[i] != 0;
        }
        snprintf(stem, sizeof stem, "%s_canny_s%.1f_l%.0f_h%.0f", base, settings[s][0],
                 settings[s][1], settings[s][2]);
        save_both(edges, outdir, stem);
        fprintf(f, "%s,%.2f,%.1f,%.1f,%lu,%.3f,%.3f,%s\n", base, settings[s][0], settings[s][1],
                settings[s][2], (unsigned long)cnt, 100.0 * (double)cnt / (double)n, dt, stem);
        printf("    sigma=%.1f low=%5.1f high=%5.1f -> %6lu edge pixels (%5.2f%%)  %s\n",
               settings[s][0], settings[s][1], settings[s][2], (unsigned long)cnt,
               100.0 * (double)cnt / (double)n, stem);
        if (s == 1) {
            /* intermediate stages for the report (medium setting) */
            double mmax = 0.0;
            Image *cls = image_create(src->width, src->height, 255);
            for (i = 0; i < n; i++) {
                if (st.magnitude[i] > mmax) mmax = st.magnitude[i];
            }
            snprintf(stem, sizeof stem, "%s_stage1_smoothed", base);
            save_double_buffer(st.smoothed, src->width, src->height, 255.0, outdir, stem);
            snprintf(stem, sizeof stem, "%s_stage2_magnitude", base);
            save_double_buffer(st.magnitude, src->width, src->height, mmax, outdir, stem);
            snprintf(stem, sizeof stem, "%s_stage3_nonmax", base);
            save_double_buffer(st.suppressed, src->width, src->height, mmax, outdir, stem);
            if (cls != NULL) {
                for (i = 0; i < n; i++) {
                    cls->pixels[i] = (unsigned char)(st.classes[i] == 2 ? 255 : (st.classes[i] == 1 ? 110 : 0));
                }
                snprintf(stem, sizeof stem, "%s_stage4_weak_strong", base);
                save_both(cls, outdir, stem);
                image_free(cls);
            }
        }
        canny_stages_free(&st);
        image_free(edges);
    }
    fclose(f);
    image_free(src);
    printf("  Canny results written to %s/\n", outdir);
    return 1;
}
