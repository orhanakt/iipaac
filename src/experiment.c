/*
 * experiment.c - Salt-and-pepper denoising experiment and Canny study.
 *
 * Design of the noise-removal experiment
 *   for every clean image i, noise density j and seed index s:
 *       one noisy image is generated with seed  base + 1000*i + 100*j + s
 *       every filter configuration is applied to THAT SAME noisy image
 *   Repeating the whole measurement with several seeds turns every number
 *   into a mean +- standard deviation, and the paired differences
 *   (e.g. median minus mean on the same noisy image) give a direct,
 *   quantitative test of the hypothesis.
 */
#include "experiment.h"
#include "edge.h"
#include "filter.h"
#include "image_io.h"
#include "metrics.h"
#include "noise.h"
#include "stats.h"
#include "util.h"

#include <math.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define EXP_NFILTERS 3


static const char *FILTER_NAMES[EXP_NFILTERS] = { "mean", "median", "gaussian" };

/* One measurement: one filter configuration on one noisy image. */
typedef struct {
    double mse, psnr, ssim, mae;
    double edge;          /* MSE on edge pixels of the clean image, -1 = n/a */
    double flat;          /* MSE on the remaining pixels, -1 = n/a          */
    double t_mean, t_min, t_max;   /* milliseconds                         */
} Measure;

typedef enum { M_MSE, M_PSNR, M_SSIM, M_EDGE, M_FLAT, M_TIME } MetricKind;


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
    cfg->nseeds = 10;
    cfg->repetitions = 3;
    cfg->edge_threshold = 20.0;
    cfg->save_images = 1;
}

/* ---------------------------------------------------------------------- */
/* Small helpers                                                           */
/* ---------------------------------------------------------------------- */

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

static const char *csv_num(double v, char *buf, size_t n)
{
    if (v < 0.0) {
        snprintf(buf, n, "NA");
    } else if (v >= HUGE_VAL) {
        snprintf(buf, n, "inf");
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

static Image *run_filter(const Image *noisy, int filter, int k, double sigma)
{
    char err[ERR_LEN];
    if (filter == 0) return filter_mean(noisy, k, err, sizeof err);
    if (filter == 1) return filter_median(noisy, k, err, sizeof err);
    return filter_gaussian(noisy, k, sigma, err, sizeof err);
}

static double metric_of(const Measure *m, MetricKind kind)
{
    switch (kind) {
    case M_MSE: return m->mse;
    case M_PSNR: return m->psnr;
    case M_SSIM: return m->ssim;
    case M_EDGE: return m->edge;
    case M_FLAT: return m->flat;
    default: return m->t_mean;
    }
}

static void fmt_stat(Stat s, int decimals, char *buf, size_t n)
{
    if (s.n == 0) {
        snprintf(buf, n, "n/a");
    } else {
        snprintf(buf, n, "%.*f ± %.*f", decimals, s.mean, decimals, s.sd);
    }
}

/* ---------------------------------------------------------------------- */
/* Result storage                                                          */
/* ---------------------------------------------------------------------- */

typedef struct {
    int nimg, nd, nf, ns, nseeds;
    Measure *filtered;   /* [img][density][filter][size][seed] */
    Measure *noisy;      /* [img][density][seed]               */
    int *has_edges;      /* [img]                              */
} Results;

static Measure *res_f(const Results *r, int im, int di, int fi, int si, int s)
{
    size_t idx = ((((size_t)im * r->nd + di) * r->nf + fi) * r->ns + si) * r->nseeds + s;
    return &r->filtered[idx];
}

static Measure *res_n(const Results *r, int im, int di, int s)
{
    return &r->noisy[((size_t)im * r->nd + di) * r->nseeds + s];
}

/* Collect one metric over images [im0, im1) and all seeds. */
static Stat collect(const Results *r, int im0, int im1, int di, int fi, int si,
                    MetricKind kind, double *buf)
{
    int im, s, n = 0;
    for (im = im0; im < im1; im++) {
        for (s = 0; s < r->nseeds; s++) {
            const Measure *m = fi < 0 ? res_n(r, im, di, s) : res_f(r, im, di, fi, si, s);
            double v = metric_of(m,kind);
            if (isfinite(v)) buf[n++] = v;
        }
    }
    return stats_describe(buf, n, kind == M_EDGE || kind == M_FLAT);
}

/* Paired difference (config A minus config B) over all images and seeds. */
static Stat paired(const Results *r, int di, int fa, int sa, int fb, int sb,
                   MetricKind kind, double *buf, int *wins)
{
    int im, s, n = 0;
    *wins = 0;
    for (im = 0; im < r->nimg; im++) {
        for (s = 0; s < r->nseeds; s++) {
            double a = metric_of(res_f(r, im, di, fa, sa, s), kind);
            double b = metric_of(res_f(r, im, di, fb, sb, s), kind);
            if ((kind == M_EDGE || kind == M_FLAT) && (a < 0.0 || b < 0.0)) {
                continue;
            }
            if (!isfinite(a) || !isfinite(b)) continue;
            buf[n] = a - b;
            if (buf[n] > 0.0) (*wins)++;
            n++;
        }
    }
    return stats_describe(buf, n, 0);
}

/* ---------------------------------------------------------------------- */
/* Configuration file                                                      */
/* ---------------------------------------------------------------------- */

/* Preserve published sample paths. Give custom inputs unique, CSV-safe IDs
   even when two directories contain the same filename. */
static void image_id(const char **paths, int count, int index, char *out, size_t n)
{
    char stem[180];
    size_t j;
    util_basename_noext(paths[index],stem,sizeof stem);
    if (count == 3 && !strcmp(paths[0],"data/smooth.pgm") &&
        !strcmp(paths[1],"data/edges.pgm") && !strcmp(paths[2],"data/texture.pgm")) {
        snprintf(out,n,"%s",stem);
        return;
    }
    for (j = 0; stem[j]; ++j) {
        if (!isalnum((unsigned char)stem[j]) && stem[j]!='-' && stem[j]!='_') stem[j]='_';
    }
    snprintf(out,n,"%03d_%s",index+1,stem);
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
    fprintf(f, "Hypotheses (stated before the run):\n");
    fprintf(f, "  H1  The median filter gives a higher PSNR than the mean filter of the same size\n");
    fprintf(f, "      at every density, because impulses are outliers that the median ignores while\n");
    fprintf(f, "      the mean spreads them into the neighbourhood.\n");
    fprintf(f, "  H2  For the median filter, 3x3 beats 5x5 in PSNR at low density (5%%), because the\n");
    fprintf(f, "      larger window removes detail without removing more noise, while 5x5 beats 3x3\n");
    fprintf(f, "      at high density (20%%), because a 3x3 window then often holds a majority of\n");
    fprintf(f, "      noisy pixels. No prediction is made for 10%%.\n");
    fprintf(f, "  H3  The 5x5 median destroys more detail than the 3x3 median: higher MSE on the\n");
    fprintf(f, "      edge pixels of the clean image, at every density.\n\n");
    fprintf(f, "Independent variables: filter type, neighbourhood size, noise density, image\n");
    fprintf(f, "Dependent variables:   MSE, PSNR, SSIM, MAE, edge-region MSE, flat-region MSE, time\n");
    fprintf(f, "Controlled: the same noisy image for every filter, recorded seeds, replicate border\n");
    fprintf(f, "            policy, same machine and build for all timings\n");
    fprintf(f, "Repetition: %d independent noise seeds per (image, density); results are reported as\n",
            cfg->nseeds);
    fprintf(f, "            mean +- sample standard deviation; hypotheses are tested with paired\n");
    fprintf(f, "            differences on the same noisy image (95%% confidence interval, Student t).\n\n");
    fprintf(f, "Images:\n");
    for (i = 0; i < nimages; i++) {
        char id[256];
        image_id(images,nimages,i,id,sizeof id);
        fprintf(f, "  [%d] %s = %s\n", i, id, images[i]);
    }
    fprintf(f, "Noise densities:");
    for (i = 0; i < cfg->ndensities; i++) fprintf(f, " %.2f", cfg->densities[i]);
    fprintf(f, "\nNeighbourhood sizes:");
    for (i = 0; i < cfg->nsizes; i++) fprintf(f, " %dx%d", cfg->sizes[i], cfg->sizes[i]);
    fprintf(f, "\nFilters: mean, median%s\n", cfg->include_gaussian ? ", gaussian (extension)" : "");
    if (cfg->include_gaussian) fprintf(f, "Gaussian sigma: %.3f\n", cfg->gaussian_sigma);
    fprintf(f, "Seed for image i, density j, seed index s: %llu + 1000*i + 100*j + s\n", cfg->base_seed);
    fprintf(f, "Timing repetitions per measurement: %d (wall clock, high-resolution timer)\n",
            cfg->repetitions);
    fprintf(f, "Edge pixels: Sobel magnitude of the CLEAN image >= %.1f gray levels/pixel\n",
            cfg->edge_threshold);
    fprintf(f, "Boundary policy: replication. PSNR = 10 log10(MAX^2/MSE); 'inf' when MSE = 0\n");
    fprintf(f, "Perfect runs counted separately. PSNR statistics use finite values and finite pairs only.\n");
    return util_close_checked(f);   /* 0 if any write failed */
}

/* ---------------------------------------------------------------------- */
/* Measurement                                                             */
/* ---------------------------------------------------------------------- */

static int measure_image(const ExperimentConfig *cfg, const Results *r, int im,
                         const char *path, const char *base, const char *imgdir, FILE *raw, FILE *csv,
                         char *err, size_t errlen)
{
    char stem[PATH_LEN], b1[32], b2[32], b3[32];
    Image *clean = pgm_load(path, NULL, err, errlen);
    unsigned char *mask;
    double *mag;
    size_t i, n, edge_count = 0;
    int di, fi, si, s, rep;

    if (clean == NULL) {
        return 0;
    }
    n = image_pixel_count(clean);
    mag = (double *)malloc(n * sizeof(double));
    mask = (unsigned char *)malloc(n);
    if (mag == NULL || mask == NULL) {
        free(mag);
        free(mask);
        image_free(clean);
        set_error(err, errlen, "out of memory");
        return 0;
    }
    if (!edge_gradients(clean, EDGE_SOBEL, NULL, NULL, mag)) {
        free(mag);
        free(mask);
        image_free(clean);
        set_error(err, errlen, "out of memory computing edge mask");
        return 0;
    }
    for (i = 0; i < n; i++) {
        mask[i] = (unsigned char)(mag[i] >= cfg->edge_threshold);
        edge_count += mask[i];
    }
    free(mag);
    r->has_edges[im] = edge_count > 0;
    printf("  [%d/%d] %s (%dx%d, %.1f%% edge pixels): ", im + 1, r->nimg, base, clean->width,
           clean->height, 100.0 * (double)edge_count / (double)n);
    fflush(stdout);
    if (cfg->save_images) {
        snprintf(stem, sizeof stem, "%s_clean", base);
        save_both(clean, imgdir, stem);
    }

    for (di = 0; di < r->nd; di++) {
        double density = cfg->densities[di];
        for (s = 0; s < r->nseeds; s++) {
            unsigned long long seed = cfg->base_seed + 1000ULL * (unsigned long long)im +
                                      100ULL * (unsigned long long)di + (unsigned long long)s;
            Image *noisy = noise_salt_pepper(clean, density, seed, err, errlen);
            QualityMetrics qm;
            Measure *nm;
            if (noisy == NULL) {
                free(mask);
                image_free(clean);
                return 0;
            }
            nm = res_n(r, im, di, s);
            if (!metrics_compare(clean, noisy, &qm, err, errlen)) {
                image_free(noisy);
                free(mask);
                image_free(clean);
                return 0;
            }
            nm->mse = qm.mse;
            nm->psnr = qm.psnr;
            nm->ssim = qm.ssim;
            nm->mae = qm.mae;
            nm->edge = masked_mse(clean, noisy, mask, 1);
            nm->flat = masked_mse(clean, noisy, mask, 0);
            fprintf(csv, "%s,%.2f,%d,%llu,none,0,%.6f,%s,%.6f,%.6f,%s,%s,0,0,0,0\n", base, density,
                    s, seed, nm->mse, csv_num(nm->psnr, b1, sizeof b1), nm->ssim, nm->mae,
                    csv_num(nm->edge, b2, sizeof b2), csv_num(nm->flat, b3, sizeof b3));
            if (cfg->save_images && s == 0) {
                snprintf(stem, sizeof stem, "%s_noisy_%02d", base, (int)(density * 100.0 + 0.5));
                save_both(noisy, imgdir, stem);
            }
            for (fi = 0; fi < r->nf; fi++) {
                for (si = 0; si < r->ns; si++) {
                    int k = cfg->sizes[si];
                    Measure *m = res_f(r, im, di, fi, si, s);
                    Image *out = NULL;
                    m->t_min = 1e30;
                    m->t_mean = 0.0;
                    m->t_max = 0.0;
                    for (rep = 0; rep < cfg->repetitions; rep++) {
                        double t0 = timer_seconds(), dt;
                        Image *tmp = run_filter(noisy, fi, k, cfg->gaussian_sigma);
                        dt = (timer_seconds() - t0) * 1000.0;
                        if (tmp == NULL) {
                            image_free(out);
                            image_free(noisy);
                            free(mask);
                            image_free(clean);
                            set_error(err, errlen, "filter %s %d failed", FILTER_NAMES[fi], k);
                            return 0;
                        }
                        fprintf(raw, "%s,%.2f,%d,%s,%d,%d,%.6f\n", base, density, s, FILTER_NAMES[fi],
                                k, rep + 1, dt);
                        m->t_mean += dt;
                        if (dt < m->t_min) m->t_min = dt;
                        if (dt > m->t_max) m->t_max = dt;
                        image_free(out);
                        out = tmp;
                    }
                    m->t_mean /= cfg->repetitions;
                    if (!metrics_compare(clean, out, &qm, err, errlen)) {
                        image_free(out);
                        image_free(noisy);
                        free(mask);
                        image_free(clean);
                        return 0;
                    }
                    m->mse = qm.mse;
                    m->psnr = qm.psnr;
                    m->ssim = qm.ssim;
                    m->mae = qm.mae;
                    m->edge = masked_mse(clean, out, mask, 1);
                    m->flat = masked_mse(clean, out, mask, 0);
                    fprintf(csv, "%s,%.2f,%d,%llu,%s,%d,%.6f,%s,%.6f,%.6f,%s,%s,%.6f,%.6f,%.6f,%d\n",
                            base, density, s, seed, FILTER_NAMES[fi], k, m->mse,
                            csv_num(m->psnr, b1, sizeof b1), m->ssim, m->mae,
                            csv_num(m->edge, b2, sizeof b2), csv_num(m->flat, b3, sizeof b3),
                            m->t_mean, m->t_min, m->t_max, cfg->repetitions);
                    if (cfg->save_images && s == 0) {
                        snprintf(stem, sizeof stem, "%s_%s%d_%02d", base, FILTER_NAMES[fi], k,
                                 (int)(density * 100.0 + 0.5));
                        save_both(out, imgdir, stem);
                    }
                    image_free(out);
                }
            }
            image_free(noisy);
        }
        printf("%.0f%% ", density * 100.0);
        fflush(stdout);
    }
    printf("done\n");
    free(mask);
    image_free(clean);
    return 1;
}

/* ---------------------------------------------------------------------- */
/* Reports                                                                 */
/* ---------------------------------------------------------------------- */

static void summary_csv_row(FILE *f, const Results *r, const char *name, int im0, int im1,
                            int di, double density, int fi, int si, int k, double *buf)
{
    Stat p = collect(r, im0, im1, di, fi, si, M_PSNR, buf);
    Stat q = collect(r, im0, im1, di, fi, si, M_SSIM, buf);
    Stat m = collect(r, im0, im1, di, fi, si, M_MSE, buf);
    Stat e = collect(r, im0, im1, di, fi, si, M_EDGE, buf);
    Stat fl = collect(r, im0, im1, di, fi, si, M_FLAT, buf);
    Stat t = collect(r, im0, im1, di, fi, si, M_TIME, buf);
    char e1[32], e2[32], f1[32], f2[32], pm[32], ps[32];
    fprintf(f, "%s,%.2f,%s,%d,%d,%s,%s,%.6f,%.6f,%.6f,%.6f,%s,%s,%s,%s,%.6f,%.6f,%d\n", name,
            density, fi < 0 ? "none" : FILTER_NAMES[fi], k, m.n,
            csv_num(p.n ? p.mean : HUGE_VAL,pm,sizeof pm),csv_num(p.n ? p.sd : -1,ps,sizeof ps),q.mean,q.sd,
            m.mean, m.sd, csv_num(e.n ? e.mean : -1.0, e1, sizeof e1),
            csv_num(e.n ? e.sd : -1.0, e2, sizeof e2), csv_num(fl.n ? fl.mean : -1.0, f1, sizeof f1),
            csv_num(fl.n ? fl.sd : -1.0, f2, sizeof f2), fi < 0 ? 0.0 : t.mean, fi < 0 ? 0.0 : t.sd,m.n-p.n);
}

static void format_psnr_stat(Stat p, int total, char *text, size_t n)
{
    if (!p.n) snprintf(text,n,"inf (%d perfect)",total);
    else if (p.n == total) fmt_stat(p,2,text,n);
    else snprintf(text,n,"%.2f +/- %.2f (%d perfect)",p.mean,p.sd,total-p.n);
}

static void md_table(FILE *md, const ExperimentConfig *cfg, const Results *r, int im0, int im1,
                     double *buf)
{
    int di, fi, si;
    char ps[48], ss[48], es[48], ts[48];
    fprintf(md, "| density | filter | size | PSNR (dB) | SSIM | edge MSE | time (ms) |\n");
    fprintf(md, "|---|---|---|---:|---:|---:|---:|\n");
    for (di = 0; di < r->nd; di++) {
        format_psnr_stat(collect(r, im0, im1, di, -1, 0, M_PSNR, buf), (im1-im0)*r->nseeds, ps, sizeof ps);
        fmt_stat(collect(r, im0, im1, di, -1, 0, M_SSIM, buf), 4, ss, sizeof ss);
        fmt_stat(collect(r, im0, im1, di, -1, 0, M_EDGE, buf), 1, es, sizeof es);
        fprintf(md, "| %.0f%% | *(noisy)* | - | %s | %s | %s | - |\n", cfg->densities[di] * 100.0,
                ps, ss, es);
        for (fi = 0; fi < r->nf; fi++) {
            for (si = 0; si < r->ns; si++) {
                format_psnr_stat(collect(r, im0, im1, di, fi, si, M_PSNR, buf), (im1-im0)*r->nseeds, ps, sizeof ps);
                fmt_stat(collect(r, im0, im1, di, fi, si, M_SSIM, buf), 4, ss, sizeof ss);
                fmt_stat(collect(r, im0, im1, di, fi, si, M_EDGE, buf), 1, es, sizeof es);
                fmt_stat(collect(r, im0, im1, di, fi, si, M_TIME, buf), 3, ts, sizeof ts);
                fprintf(md, "| %.0f%% | %s | %dx%d | %s | %s | %s | %s |\n",
                        cfg->densities[di] * 100.0, FILTER_NAMES[fi], cfg->sizes[si],
                        cfg->sizes[si], ps, ss, es, ts);
            }
        }
    }
    fprintf(md, "\n");
}

/* One hypothesis test line (markdown + CSV + console). */
static void hypothesis_row(FILE *md, FILE *hc, const char *id, const char *label, double density,
                           Stat d, int wins, int decimals, int expect)
{
    double lo, hi;
    const char *verdict;
    /* expect: +1 = predicted positive, -1 = predicted negative, 0 = no prediction */
    if (d.n < 2) {
        fprintf(md,"| %s | %s | %.0f%% | %d | n/a | n/a | %d/%d | insufficient pairs |\n",
                id,label,density*100,d.n,wins,d.n);
        fprintf(hc,"%s,\"%s\",%.2f,%d,NA,NA,NA,NA,%d,insufficient pairs\n",
                id,label,density,d.n,wins);
        return;
    }
    stats_ci95(d, &lo, &hi);
    verdict = stats_verdict(d.n, lo, hi, expect);
    fprintf(md, "| %s | %s | %.0f%% | %d | %+.*f ± %.*f | [%+.*f, %+.*f] | %d/%d | %s |\n", id, label,
            density * 100.0, d.n, decimals, d.mean, decimals, d.sd, decimals, lo, decimals, hi,
            wins, d.n, verdict);
    fprintf(hc, "%s,\"%s\",%.2f,%d,%.6f,%.6f,%.6f,%.6f,%d,%s\n", id, label, density, d.n, d.mean,
            d.sd, lo, hi, wins, verdict);
    printf("  %-3s %-28s %3.0f%%  diff %+8.*f  95%% CI [%+.*f, %+.*f]  %s\n", id, label,
           density * 100.0, decimals, d.mean, decimals, lo, decimals, hi, verdict);
}

int experiment_run(const ExperimentConfig *cfg, const char *outdir,
                   const char **images, int nimages, char *err, size_t errlen)
{
    char path[PATH_LEN], imgdir[PATH_LEN], base[256];
    FILE *csv = NULL, *raw = NULL, *md = NULL, *sum = NULL, *hc = NULL;
    Results r;
    double *buf = NULL;
    int im, di, fi, si, ok = 0, med = 1, mean_f = 0, s3 = -1, s5 = -1, write_failed = 0;
    size_t nf_total;

    memset(&r, 0, sizeof r);
    if (nimages < 1) {
        set_error(err, errlen, "no images given for the experiment");
        return 0;
    }
    if (cfg->nseeds < 1 || cfg->nseeds > 100 || cfg->repetitions < 1) {
        set_error(err, errlen, "seeds must be 1..100 and repetitions >= 1");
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

    r.nimg = nimages;
    r.nd = cfg->ndensities;
    r.nf = cfg->include_gaussian ? 3 : 2;
    r.ns = cfg->nsizes;
    r.nseeds = cfg->nseeds;
    nf_total = (size_t)r.nimg * r.nd * r.nf * r.ns * r.nseeds;
    r.filtered = (Measure *)calloc(nf_total, sizeof(Measure));
    r.noisy = (Measure *)calloc((size_t)r.nimg * r.nd * r.nseeds, sizeof(Measure));
    r.has_edges = (int *)calloc((size_t)r.nimg, sizeof(int));
    buf = (double *)malloc((size_t)r.nimg * r.nseeds * sizeof(double));

    util_path_join(path, sizeof path, outdir, "experiment_results.csv");
    csv = fopen(path, "w");
    util_path_join(path, sizeof path, outdir, "experiment_timings_raw.csv");
    raw = fopen(path, "w");
    util_path_join(path, sizeof path, outdir, "experiment_summary.csv");
    sum = fopen(path, "w");
    util_path_join(path, sizeof path, outdir, "experiment_hypotheses.csv");
    hc = fopen(path, "w");
    util_path_join(path, sizeof path, outdir, "experiment_summary.md");
    md = fopen(path, "w");
    if (r.filtered == NULL || r.noisy == NULL || r.has_edges == NULL || buf == NULL) {
        set_error(err, errlen, "out of memory");
        goto done;
    }
    if (csv == NULL || raw == NULL || sum == NULL || hc == NULL || md == NULL) {
        set_error(err, errlen, "cannot create result files in '%s'", outdir);
        goto done;
    }
    fprintf(csv, "image,density,seed_index,seed,filter,k,mse,psnr_db,ssim,mae,mse_edge,mse_flat,"
                 "time_ms_mean,time_ms_min,time_ms_max,repetitions\n");
    fprintf(raw, "image,density,seed_index,filter,k,repetition,time_ms\n");

    printf("\n  Noise-removal experiment: %d image(s) x %d densities x %d seeds, %d filter "
           "configurations, %d timing run(s) each\n", r.nimg, r.nd, r.nseeds, r.nf * r.ns,
           cfg->repetitions);
    for (im = 0; im < nimages; im++) {
        image_id(images,nimages,im,base,sizeof base);
        if (!measure_image(cfg, &r, im, images[im], base, imgdir, raw, csv, err, errlen)) {
            goto done;
        }
    }

    /* ---- summary CSV (per image and over all images) ---- */
    fprintf(sum, "image,density,filter,k,n,psnr_mean,psnr_sd,ssim_mean,ssim_sd,mse_mean,mse_sd,"
                 "mse_edge_mean,mse_edge_sd,mse_flat_mean,mse_flat_sd,time_ms_mean,time_ms_sd,perfect_count\n");
    for (im = 0; im <= nimages; im++) {
        int im0 = im < nimages ? im : 0, im1 = im < nimages ? im + 1 : nimages;
        if (im < nimages) {
            image_id(images,nimages,im,base,sizeof base);
        } else {
            snprintf(base, sizeof base, "ALL");
        }
        for (di = 0; di < r.nd; di++) {
            summary_csv_row(sum, &r, base, im0, im1, di, cfg->densities[di], -1, 0, 0, buf);
            for (fi = 0; fi < r.nf; fi++) {
                for (si = 0; si < r.ns; si++) {
                    summary_csv_row(sum, &r, base, im0, im1, di, cfg->densities[di], fi, si,
                                    cfg->sizes[si], buf);
                }
            }
        }
    }

    /* ---- markdown summary ---- */
    fprintf(md, "# Salt-and-pepper noise removal experiment\n\n");
    fprintf(md, "Generated by `imgproc --experiment`. Configuration and hypotheses: "
                "`experiment_config.txt`. Raw data: `experiment_results.csv` (one row per "
                "measurement), `experiment_timings_raw.csv`; aggregated: `experiment_summary.csv`, "
                "`experiment_hypotheses.csv`. Charts: run `python tools/plot_results.py`.\n\n");
    fprintf(md, "Every value is **mean ± sample standard deviation over %d noise seeds** "
                "(per image) or over %d images × %d seeds (overall). PSNR in dB (higher is better); "
                "SSIM (1 = identical); edge MSE = MSE on the pixels that are edges in the clean image "
                "(lower = detail better preserved; n/a for an image without edges); time in ms.\n\n",
            r.nseeds, r.nimg, r.nseeds);

    fprintf(md,"Perfect reconstructions are counted separately. PSNR statistics use finite values and finite pairs only.\n\n");
    /* hypothesis tests */
    for (si = 0; si < r.ns; si++) {
        if (cfg->sizes[si] == 3) s3 = si;
        if (cfg->sizes[si] == 5) s5 = si;
    }
    fprintf(md, "## Hypothesis tests (paired differences on the same noisy images)\n\n");
    fprintf(md, "A hypothesis counts as *supported* when the whole 95%% confidence interval of the "
                "paired difference lies on the predicted side of zero.\n\n");
    fprintf(md, "| ID | comparison | density | n | mean diff ± sd | 95%% CI | A > B | verdict |\n");
    fprintf(md, "|---|---|---|---:|---:|---|---:|---|\n");
    fprintf(hc, "id,comparison,density,n,mean_diff,sd_diff,ci95_low,ci95_high,a_greater,verdict\n");
    printf("\n  Hypothesis tests (paired, 95%% CI):\n");
    for (si = 0; si < r.ns; si++) {
        char label[64];
        for (di = 0; di < r.nd; di++) {
            int wins;
            Stat d = paired(&r, di, med, si, mean_f, si, M_PSNR, buf, &wins);
            snprintf(label, sizeof label, "PSNR median%d - mean%d", cfg->sizes[si], cfg->sizes[si]);
            hypothesis_row(md, hc, "H1", label, cfg->densities[di], d, wins, 2, 1);
        }
    }
    if (s3 >= 0 && s5 >= 0) {
        for (di = 0; di < r.nd; di++) {
            int wins;
            Stat d = paired(&r, di, med, s5, med, s3, M_PSNR, buf, &wins);
            int expect = cfg->densities[di] >= 0.20 - 1e-9 ? 1
                       : (cfg->densities[di] <= 0.05 + 1e-9 ? -1 : 0);
            hypothesis_row(md, hc, "H2", "PSNR median5 - median3", cfg->densities[di], d, wins, 2,
                           expect);
        }
        for (di = 0; di < r.nd; di++) {
            int wins;
            Stat d = paired(&r, di, med, s5, med, s3, M_EDGE, buf, &wins);
            hypothesis_row(md, hc, "H3", "edge MSE median5 - median3", cfg->densities[di], d, wins,
                           1, 1);
        }
    }
    fprintf(md, "\nH2 predicts a negative difference (3x3 better) at 5%% and a positive one "
                "(5x5 better) at 20%%; it makes no prediction for 10%%, where the observed "
                "direction is shown instead.\n\n");

    fprintf(md, "## All images (n = %d per cell)\n\n", r.nimg * r.nseeds);
    md_table(md, cfg, &r, 0, nimages, buf);
    for (im = 0; im < nimages; im++) {
        image_id(images,nimages,im,base,sizeof base);
        fprintf(md, "## %s (n = %d per cell)%s\n\n", base, r.nseeds,
                r.has_edges[im] ? "" : " - no edge pixels, edge MSE n/a");
        md_table(md, cfg, &r, im, im + 1, buf);
    }

    /* best configuration per density (console + markdown) */
    fprintf(md, "## Best configuration per density (highest mean PSNR over all images)\n\n");
    printf("\n  Best configuration per density (mean PSNR over all images and seeds):\n");
    for (di = 0; di < r.nd; di++) {
        int bf = 0, bs = 0, incomplete = 0;
        double best = -1e30;
        for (fi = 0; fi < r.nf; fi++) {
            for (si = 0; si < r.ns; si++) {
                Stat p = collect(&r, 0, nimages, di, fi, si, M_PSNR, buf);
                if (p.n < nimages*r.nseeds) incomplete = 1;
                if (p.mean > best) {
                    best = p.mean;
                    bf = fi;
                    bs = si;
                }
            }
        }
        if (incomplete) {
            fprintf(md,"- %.0f%% noise: perfect reconstructions present, see counts instead of a PSNR ranking.\n",cfg->densities[di]*100);
            continue;
        }
        fprintf(md, "- %.0f%% noise: **%s %dx%d** (%.2f dB)\n", cfg->densities[di] * 100.0,
                FILTER_NAMES[bf], cfg->sizes[bs], cfg->sizes[bs], best);
        printf("    %3.0f%%: %s %dx%d (%.2f dB)\n", cfg->densities[di] * 100.0, FILTER_NAMES[bf],
               cfg->sizes[bs], cfg->sizes[bs], best);
    }
    printf("\n  Results written to %s/ (experiment_*.csv, experiment_summary.md, "
           "experiment_config.txt%s)\n", outdir, cfg->save_images ? ", images/" : "");
    ok = 1;

done:
    /* every result file is checked for write errors (e.g. a full disk) */
    write_failed |= (csv != NULL && !util_close_checked(csv));
    write_failed |= (raw != NULL && !util_close_checked(raw));
    write_failed |= (sum != NULL && !util_close_checked(sum));
    write_failed |= (hc != NULL && !util_close_checked(hc));
    write_failed |= (md != NULL && !util_close_checked(md));
    if (ok && write_failed) {
        set_error(err, errlen, "write error while saving the results in '%s' (disk full?)", outdir);
        ok = 0;
    }
    free(r.filtered);
    free(r.noisy);
    free(r.has_edges);
    free(buf);
    return ok;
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

static const double settings[4][3] = {
        { 1.4, 3.0, 8.0 },      /* low thresholds: texture becomes edges */
        { 1.4, 10.0, 25.0 },    /* medium                                */
        { 1.4, 25.0, 50.0 },    /* high thresholds: only strong edges    */
        { 2.5, 10.0, 25.0 }     /* stronger smoothing, medium thresholds */
    };

int experiment_canny(const char *image, const char *outdir, char *err, size_t errlen)
{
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
        if (snprintf(stem, sizeof stem, "%s_canny_s%.1f_l%.0f_h%.0f", base, settings[s][0],
                     settings[s][1], settings[s][2]) >= (int)sizeof stem) {
            stem[sizeof stem - 1] = '\0';   /* cannot happen: base is < 256 characters */
        }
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
    image_free(src);
    if (!util_close_checked(f)) {
        set_error(err, errlen, "write error while saving '%s'", path);
        return 0;
    }
    printf("  Canny results written to %s/\n", outdir);
    return 1;
}

/* Read-only replay of the published default experiment. Compare the
   recorded six-decimal fields, never elapsed time across machines. */
static int check_image(const char *dir, const char *name, const Image *expected,
                       char *err, size_t n)
{
    char path[PATH_LEN];
    Image *disk;
    int ok;
    util_path_join(path,sizeof path,dir,name);
    disk = pgm_load(path,NULL,err,n);
    if (!disk) return 0;
    ok = image_equal(expected,disk);
    image_free(disk);
    if (!ok) set_error(err,n,"pixel mismatch in %s",name);
    return ok;
}

static int check_measurements(FILE *f, FILE *timings, const char *dir, const char *id,
                              int index, char *err, size_t n)
{
    ExperimentConfig cfg;
    char path[128], row[512], expected[512], e[32], a[32], p[32];
    Image *clean, *noisy = NULL, *out = NULL, *repeat = NULL;
    size_t j, count;
    double *mag;
    unsigned char *mask;
    int d,s,k,ok = 0;
    experiment_default_config(&cfg);
    snprintf(path,sizeof path,"data/%s.pgm",id);
    clean = pgm_load(path,NULL,err,n);
    if (!clean) return 0;
    count = image_pixel_count(clean);
    mag = (double *)malloc(count*sizeof *mag);
    mask = (unsigned char *)malloc(count);
    if (!mag || !mask || !edge_gradients(clean,EDGE_SOBEL,NULL,NULL,mag)) {
        set_error(err,n,"insufficient memory for verification");
        goto done;
    }
    for (j=0;j<count;j++) mask[j] = (unsigned char)(mag[j]>=cfg.edge_threshold);
    snprintf(path,sizeof path,"images/%s_clean.pgm",id);
    if (!check_image(dir,path,clean,err,n)) goto done;
    for (d=0;d<3;d++) for (s=0;s<cfg.nseeds;s++) {
        unsigned long long seed = cfg.base_seed+(unsigned long long)(1000*index+100*d+s);
        double density = cfg.densities[d];
        noisy = noise_salt_pepper(clean,density,seed,err,n);
        repeat = noise_salt_pepper(clean,density,seed,err,n);
        if (!noisy || !repeat || !image_equal(noisy,repeat)) {
            set_error(err,n,"cannot reproduce noise for %s, seed %llu",id,seed);
            goto done;
        }
        image_free(repeat);
        repeat = NULL;
        for (k=-1;k<6;k++) {
            QualityMetrics m;
            const char *filter = k<0 ? "none" : FILTER_NAMES[k/2];
            int size = k<0 ? 0 : cfg.sizes[k%2], rep, used=0;
            double t, tmin, tmax;
            const Image *sample;
            if (k>=0) out = run_filter(noisy,k/2,size,cfg.gaussian_sigma);
            sample = k<0 ? noisy : out;
            if (!sample || !metrics_compare(clean,sample,&m,err,n)) {
                set_error(err,n,"cannot measure %s %s",id,filter);
                goto done;
            }
            snprintf(expected,sizeof expected,"%s,%.2f,%d,%llu,%s,%d,%.6f,%s,%.6f,%.6f,%s,%s,",
                     id,density,s,seed,filter,size,m.mse,csv_num(m.psnr,p,sizeof p),m.ssim,m.mae,
                     csv_num(masked_mse(clean,sample,mask,1),e,sizeof e),
                     csv_num(masked_mse(clean,sample,mask,0),a,sizeof a));
            if (!fgets(row,sizeof row,f) || strncmp(row,expected,strlen(expected)) ||
                sscanf(row+strlen(expected),"%lf,%lf,%lf,%d%n",&t,&tmin,&tmax,&rep,&used)!=4 ||
                !isfinite(t) || !isfinite(tmin) || !isfinite(tmax) || tmin<0 || tmin>t || t>tmax ||
                rep!=(k<0 ? 0 : cfg.repetitions) || *util_trim(row+strlen(expected)+used)) {
                set_error(err,n,"experiment_results.csv mismatch: %s seed %llu %s %d",id,seed,filter,size);
                goto done;
            }
            for (rep=1;k>=0 && rep<=cfg.repetitions;rep++) {
                snprintf(expected,sizeof expected,"%s,%.2f,%d,%s,%d,%d,",id,density,s,filter,size,rep);
                if (!fgets(row,sizeof row,timings) || strncmp(row,expected,strlen(expected)) ||
                    sscanf(row+strlen(expected),"%lf%n",&t,&used)!=1 || !isfinite(t) || t<0 ||
                    *util_trim(row+strlen(expected)+used)) {
                    set_error(err,n,"invalid timing row: %s",expected);
                    goto done;
                }
            }
            if (!s) {
                if (k<0) snprintf(path,sizeof path,"images/%s_noisy_%02d.pgm",id,(int)(density*100+.5));
                else snprintf(path,sizeof path,"images/%s_%s%d_%02d.pgm",id,filter,size,(int)(density*100+.5));
                if (!check_image(dir,path,sample,err,n)) goto done;
            }
            image_free(out);
            out = NULL;
        }
        image_free(noisy);
        noisy = NULL;
    }
    ok = 1;
done:
    free(mag); free(mask);
    image_free(out); image_free(repeat); image_free(noisy); image_free(clean);
    return ok;
}

int experiment_verify(const char *dir, char *err, size_t n)
{
    static const char *const files[] = {"experiment_results.csv","experiment_timings_raw.csv",
        "canny/canny_settings.csv","experiment_config.txt","experiment_summary.csv",
        "experiment_hypotheses.csv","experiment_summary.md"};
    static const char *const ids[] = {"smooth","edges","texture"};
    FILE *fp[7] = {NULL};
    Image *src = NULL, *edges = NULL;
    char path[PATH_LEN],line[1024],prefix[160],stem[96];
    int i,ok = 0;
    if (strlen(dir)+128 >= sizeof path) {
        set_error(err,n,"results path too long");
        return 0;
    }
    for (i=0;i<7;i++) {
        util_path_join(path,sizeof path,dir,files[i]);
        fp[i] = fopen(path,"r");
        if (!fp[i] || !fgets(line,sizeof line,fp[i]) || !*util_trim(line)) {
            set_error(err,n,"missing or empty file: %s",files[i]);
            goto done;
        }
    }
    for (i=0;i<3;i++) {
        if (!check_measurements(fp[0],fp[1],dir,ids[i],i,err,n)) goto done;
        printf("Verified %s: 210 measurements, 30 deterministic noise samples.\n",ids[i]);
    }
    src = pgm_load("data/scene.pgm",NULL,err,n);
    if (!src || !check_image(dir,"canny/scene_input.pgm",src,err,n)) goto done;
    for (i=0;i<4;i++) {
        size_t j,c=0;
        double ms;
        int used=0;
        const double *v = settings[i];
        edges = edge_canny(src,v[0],v[1],v[2],NULL,err,n);
        if (!edges) goto done;
        for (j=0;j<image_pixel_count(edges);j++) c+=edges->pixels[j]!=0;
        snprintf(stem,sizeof stem,"scene_canny_s%.1f_l%.0f_h%.0f",v[0],v[1],v[2]);
        snprintf(path,sizeof path,"canny/%s.pgm",stem);
        if (!check_image(dir,path,edges,err,n)) goto done;
        snprintf(prefix,sizeof prefix,"scene,%.2f,%.1f,%.1f,%lu,%.3f,",v[0],v[1],v[2],
                 (unsigned long)c,100.0*(double)c/(double)image_pixel_count(edges));
        if (!fgets(line,sizeof line,fp[2]) || strncmp(line,prefix,strlen(prefix)) ||
            sscanf(line+strlen(prefix),"%lf,%n",&ms,&used)!=1 || !used || !isfinite(ms) || ms<0 ||
            strcmp(util_trim(line+strlen(prefix)+used),stem)) {
            set_error(err,n,"Canny result mismatch: %s",stem);
            goto done;
        }
        image_free(edges);
        edges = NULL;
    }
    for (i=0;i<3;i++) if (fgetc(fp[i])!=EOF || ferror(fp[i])) {
        set_error(err,n,"unexpected data or read error: %s",files[i]);
        goto done;
    }
    puts("PASS: 630 quality rows, 1620 timing records, 4 Canny settings and representative PGM pixels.");
    ok = 1;
done:
    image_free(src); image_free(edges);
    for (i=0;i<7;i++) if (fp[i]) fclose(fp[i]);
    return ok;
}
