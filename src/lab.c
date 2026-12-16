/* Shared comparison calculations for the Windows viewer and the photo study. */
#include "lab.h"
#include "edge.h"
#include "filter.h"
#include "image_io.h"
#include "transform.h"
#include "util.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const commands[LAB_FILTERS] = {
    "mean 3", "mean 5", "median 3", "median 5", "amedian 7", "median_fast 5"
};

const char *lab_filter_name(int i)
{
    return i >= 0 && i < LAB_FILTERS ? commands[i] : "";
}

void lab_filters_free(FilterLab *lab)
{
    int i;
    image_free(lab->noisy);
    for (i = 0; i < LAB_FILTERS; i++) image_free(lab->output[i]);
    memset(lab, 0, sizeof *lab);
}

int lab_filters(FilterLab *lab, const Image *clean, int percent, int seed, char *err, size_t n)
{
    size_t count = image_pixel_count(clean), j, edges = 0;
    double *mag;
    char cmd[80];
    int i;
    memset(lab, 0, sizeof *lab);
    snprintf(cmd, sizeof cmd, "saltpepper %d%% %d", percent, seed);
    if (!op_parse_line(cmd, &lab->noise, err, n)) return 0;
    lab->noisy = op_apply(clean, &lab->noise, err, n);
    if (!lab->noisy) return 0;
    mag = (double *)malloc(count * sizeof *mag);
    if (!mag || !edge_gradients(clean, EDGE_SOBEL, NULL, NULL, mag)) {
        set_error(err, n, "out of memory computing detail mask");
        goto fail;
    }
    for (j = 0; j < count; j++) edges += mag[j] >= 20.0;
    for (i = 0; i < LAB_FILTERS; i++) {
        double start, sum = 0;
        if (!op_parse_line(commands[i], &lab->filter[i], err, n)) goto fail;
        start = timer_seconds();
        lab->output[i] = op_apply(lab->noisy, &lab->filter[i], err, n);
        lab->ms[i] = 1000.0 * (timer_seconds() - start);
        if (!lab->output[i] || !metrics_compare(clean, lab->output[i], &lab->quality[i], err, n)) goto fail;
        for (j = 0; j < count; j++) {
            if (mag[j] >= 20.0) {
                double d = clean->pixels[j] - lab->output[i]->pixels[j];
                sum += d*d;
            }
        }
        lab->edge_mse[i] = edges ? sum / (double)edges : -1.0;
    }
    if (!image_equal(lab->output[3], lab->output[5])) {
        set_error(err, n, "histogram median disagrees with sorted median");
        goto fail;
    }
    free(mag);
    return 1;
fail:
    free(mag);
    lab_filters_free(lab);
    return 0;
}

static void csv_header(FILE *f)
{
    fprintf(f, "image,width,height,percent,seed,operation,mse,psnr_db,ssim,edge_mse,time_ms\n");
}

static void csv_rows(FILE *f, const FilterLab *lab, const char *name)
{
    int i;
    for (i = 0; i < LAB_FILTERS; i++) {
        const QualityMetrics *m = &lab->quality[i];
        fprintf(f, "%s,%d,%d,%.0f,%.0f,%s,%.8f,%.8f,%.8f,", name, lab->noisy->width, lab->noisy->height,
                lab->noise.p[0]*100, lab->noise.p[1], commands[i], m->mse, m->psnr, m->ssim);
        if (lab->edge_mse[i] < 0) fprintf(f, "NA");
        else fprintf(f, "%.8f", lab->edge_mse[i]);
        fprintf(f, ",%.6f\n", lab->ms[i]);
    }
}

int lab_csv(const FilterLab *lab, const char *path, char *err, size_t n)
{
    FILE *f;
    if (!lab->noisy) {
        set_error(err, n, "run the comparison first");
        return 0;
    }
    f = fopen(path, "w");
    if (f) {
        csv_header(f);
        csv_rows(f, lab, "current");
        if (util_close_checked(f)) return 1;
    }
    set_error(err, n, "cannot write %s", path);
    return 0;
}

void lab_edges_free(EdgeLab *lab)
{
    int i;
    for (i = 0; i < 5; i++) image_free(lab->stage[i]);
    memset(lab, 0, sizeof *lab);
}

int lab_edges(EdgeLab *lab, const Image *src, double sigma, int low, int high, char *err, size_t n)
{
    CannyStages st;
    size_t j, count = image_pixel_count(src);
    double peak = 0;
    int i;
    memset(lab, 0, sizeof *lab);
    lab->stage[4] = edge_canny(src, sigma, low, high, &st, err, n);
    if (!lab->stage[4]) return 0;
    for (i = 0; i < 4; i++) {
        lab->stage[i] = image_create(src->width, src->height, 255);
        if (!lab->stage[i]) {
            set_error(err, n, "out of memory showing Canny stages");
            lab_edges_free(lab);
            canny_stages_free(&st);
            return 0;
        }
    }
    for (j = 0; j < count; j++) if (st.magnitude[j] > peak) peak = st.magnitude[j];
    if (peak <= 0) peak = 1;
    for (j = 0; j < count; j++) {
        lab->stage[0]->pixels[j] = clamp_round(st.smoothed[j], 255);
        lab->stage[1]->pixels[j] = clamp_round(st.magnitude[j]*255/peak, 255);
        lab->stage[2]->pixels[j] = clamp_round(st.suppressed[j]*255/peak, 255);
        lab->stage[3]->pixels[j] = (unsigned char)(st.classes[j] == 2 ? 255 : st.classes[j] ? 110 : 0);
        lab->edge_count += lab->stage[4]->pixels[j] != 0;
    }
    canny_stages_free(&st);
    return 1;
}

void lab_texture_free(TextureLab *lab)
{
    image_free(lab->map[0]);
    image_free(lab->map[1]);
    memset(lab, 0, sizeof *lab);
}

int lab_texture(TextureLab *lab, const Image *a, const Image *b, LbpMode mode, char *err, size_t n)
{
    int i;
    double peak = -1;
    memset(lab, 0, sizeof *lab);
    for (i = 0; i < 2; i++) {
        const Image *src = i ? b : a;
        lab->map[i] = lbp_image(src, mode, err, n);
        if (!lab->map[i] || !lbp_histogram(src, mode, lab->hist[i], err, n)) {
            lab_texture_free(lab);
            return 0;
        }
    }
    lab->l1 = lbp_distance(lab->hist[0], lab->hist[1], LBP_DIST_L1);
    lab->chi2 = lbp_distance(lab->hist[0], lab->hist[1], LBP_DIST_CHI2);
    for (i = 0; i < 256; i++) {
        double delta = fabs(lab->hist[0][i] - lab->hist[1][i]);
        if (delta > peak) { peak = delta; lab->peak_diff = i; }
    }
    return 1;
}

/* Timings over several sizes, checking every output pixel on each trial. */
static int benchmark(FILE *f, const Image *camera, char *err, size_t n)
{
    int size, k, rep;
    fprintf(f, "size,k,repeat,sorted_ms,histogram_ms,identical\n");
    for (size = 128; size <= 512; size *= 2) {
        Image *sample = transform_resize_bilinear(camera, size, size, err, n);
        if (!sample) return 0;
        for (k = 3; k <= 9; k += (k == 3 ? 2 : 4)) {
            for (rep = 0; rep < 3; rep++) {
                double start = timer_seconds(), t1, t2;
                Image *a = filter_median(sample, k, err, n), *b;
                int equal;
                t1 = timer_seconds();
                b = filter_median_fast(sample, k, err, n);
                t2 = timer_seconds();
                equal = image_equal(a, b);
                fprintf(f, "%d,%d,%d,%.6f,%.6f,%d\n", size, k, rep+1, (t1-start)*1000, (t2-t1)*1000, equal);
                image_free(a);
                image_free(b);
                if (!equal) {
                    image_free(sample);
                    set_error(err, n, "median benchmark failed at %d, K=%d", size, k);
                    return 0;
                }
            }
        }
        image_free(sample);
    }
    return 1;
}

int lab_study(const char *dir, char *err, size_t n)
{
    const char *names[] = {"camera", "clock_motion", "astronaut"};
    const int densities[] = {5, 10, 20, 30, 40};
    int im, d, s, ok = 0;
    char path[PATH_LEN];
    FILE *csv, *speed;
    Image *src = NULL;
    if (err && n) *err = 0;
    if (!util_mkdir(dir)) {
        set_error(err, n, "cannot create study directory");
        return 0;
    }
    util_path_join(path, sizeof path, dir, "plan.txt");
    csv = fopen(path, "w");
    if (csv) {
        fprintf(csv, "Does adaptive median retain edges better than fixed 5x5 at 20%% impulses?\n"
                     "Prediction: lower mean edge MSE for adaptive (maximum 7) on each photograph.\n"
                     "camera, clock_motion, astronaut (native PGM); 5/10/20/30/40%%; 10 paired seeds.\n"
                     "seed=20261128+1000*image_index+100*density_index+trial (zero based).\n"
                     "One noisy copy per condition. Replication. Clean Sobel >= 20. NA for empty masks.\n"
                     "Quality versus clean, single wall-clock filter times. Extra densities exploratory.\n"
                     "Benchmark: clean camera resized to 128,256,512 square; K=3,5,9; 3 trials.\n"
                     "Prediction: histogram median agrees exactly and is faster at K=9.\n");
    }
    if (!csv || !util_close_checked(csv)) {
        set_error(err, n, "cannot write plan");
        return 0;
    }
    util_path_join(path, sizeof path, dir, "photos.csv");
    csv = fopen(path, "w");
    util_path_join(path, sizeof path, dir, "speed.csv");
    speed = fopen(path, "w");
    if (!csv || !speed) {
        set_error(err, n, "cannot open study files");
        goto done;
    }
    csv_header(csv);
    for (im = 0; im < 3; im++) {
        snprintf(path, sizeof path, "data/photos/%s.pgm", names[im]);
        src = pgm_load(path, NULL, err, n);
        if (!src) goto done;
        if (im == 0 && !benchmark(speed, src, err, n)) goto done;
        for (d = 0; d < 5; d++) {
            for (s = 0; s < 10; s++) {
                FilterLab lab;
                if (!lab_filters(&lab, src, densities[d], 20261128 + im*1000 + d*100 + s, err, n)) goto done;
                csv_rows(csv, &lab, names[im]);
                lab_filters_free(&lab);
            }
        }
        image_free(src);
        src = NULL;
    }
    ok = 1;
done:
    image_free(src);
    if (csv && !util_close_checked(csv)) ok = 0;
    if (speed && !util_close_checked(speed)) ok = 0;
    if (!ok && err && n && !*err) set_error(err, n, "error writing photo study");
    return ok;
}
