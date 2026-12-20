/*
 * test_main.c - Automated correctness tests for imgproc.
 *
 * Run from the project root:   test_runner [--md docs/TEST_RESULTS.md]
 * Each test records: ID, category, description, input, expected result,
 * actual result and PASS/FAIL. The table is printed and (optionally)
 * written as Markdown for the test document.
 */
#include "edge.h"
#include "experiment.h"
#include "filter.h"
#include "gui.h"
#include "history.h"
#include "image.h"
#include "image_io.h"
#include "intensity.h"
#include "lbp.h"
#include "lab.h"
#include "memcheck.h"
#include "metrics.h"
#include "noise.h"
#include "ops.h"
#include "samples.h"
#include "script.h"
#include "session.h"
#include "stats.h"
#include "transform.h"
#include "util.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DATA "tests/data/"
#define OUT  "tests/out/"
#define MAX_TESTS 256

typedef struct {
    char category[24];
    char name[96];
    char input[128];
    char expected[160];
    char actual[200];
    int pass;
} TestResult;

static TestResult g_results[MAX_TESTS];
static int g_count = 0;

static void record(const char *category, const char *name, const char *input,
                   const char *expected, int pass, const char *actual_fmt, ...)
{
    TestResult *r;
    va_list ap;
    if (g_count >= MAX_TESTS) {
        return;
    }
    r = &g_results[g_count++];
    snprintf(r->category, sizeof r->category, "%s", category);
    snprintf(r->name, sizeof r->name, "%s", name);
    snprintf(r->input, sizeof r->input, "%s", input);
    snprintf(r->expected, sizeof r->expected, "%s", expected);
    va_start(ap, actual_fmt);
    vsnprintf(r->actual, sizeof r->actual, actual_fmt, ap);
    va_end(ap);
    r->pass = pass;
    printf("[%s] T%02d %-58s %s\n", pass ? "PASS" : "FAIL", g_count, name, pass ? "" : r->actual);
}

/* Build an image from an array literal. */
static Image *make_image(int w, int h, int maxval, const int *values)
{
    Image *img = image_create(w, h, maxval);
    int i;
    if (img != NULL && values != NULL) {
        for (i = 0; i < w * h; i++) {
            img->pixels[i] = (unsigned char)values[i];
        }
    }
    return img;
}

static Image *make_constant(int w, int h, int value)
{
    Image *img = image_create(w, h, 255);
    if (img != NULL) {
        memset(img->pixels, value, image_pixel_count(img));
    }
    return img;
}

static int pixels_match(const Image *img, const int *expected, int n)
{
    int i;
    if (img == NULL || (int)image_pixel_count(img) != n) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (img->pixels[i] != expected[i]) {
            return 0;
        }
    }
    return 1;
}

static void format_pixels(const Image *img, char *buf, size_t n)
{
    size_t i, count, used = 0;
    buf[0] = '\0';
    if (img == NULL) {
        snprintf(buf, n, "(no image)");
        return;
    }
    count = image_pixel_count(img);
    for (i = 0; i < count && used + 6 < n; i++) {
        used += (size_t)snprintf(buf + used, n - used, "%s%d", i ? "," : "", img->pixels[i]);
    }
}

/* Expect pgm_load to fail and the message to contain `needle`. */
static void expect_load_error(const char *name, const char *file, const char *needle)
{
    char err[ERR_LEN] = "";
    char path[PATH_LEN];
    Image *img;
    snprintf(path, sizeof path, DATA "%s", file);
    img = pgm_load(path, NULL, err, sizeof err);
    record("file I/O", name, file, "load rejected with explanatory message",
           img == NULL && strstr(err, needle) != NULL, "%s", img == NULL ? err : "image was accepted");
    image_free(img);
}

/* ------------------------------------------------------------------ */
/* File handling                                                       */
/* ------------------------------------------------------------------ */

static void test_file_io(void)
{
    char err[ERR_LEN] = "", buf[256];
    Image *img, *back;
    PgmFormat fmt;
    int ok;

    img = pgm_load(DATA "does_not_exist.pgm", NULL, err, sizeof err);
    record("file I/O", "Missing file is reported", "does_not_exist.pgm",
           "NULL + 'cannot open' message", img == NULL && strstr(err, "cannot open") != NULL, "%s", err);
    image_free(img);

    expect_load_error("Invalid identifier P3 (colour PPM) rejected", "bad_magic_p3.pgm", "unsupported format");
    expect_load_error("Invalid identifier 'XY' rejected", "bad_magic_xy.pgm", "unsupported format");
    expect_load_error("Empty file rejected", "empty.pgm", "empty");

    {
        static const int expect[6] = { 0, 128, 255, 10, 20, 30 };
        img = pgm_load(DATA "valid_comments.pgm", &fmt, err, sizeof err);
        format_pixels(img, buf, sizeof buf);
        record("file I/O", "Comment lines and irregular whitespace accepted", "valid_comments.pgm",
               "3x2, maxval 255, pixels 0,128,255,10,20,30",
               img != NULL && img->width == 3 && img->height == 2 && img->maxval == 255 &&
               pixels_match(img, expect, 6),
               "%dx%d max %d: %s", img ? img->width : 0, img ? img->height : 0,
               img ? img->maxval : 0, img ? buf : err);
        image_free(img);
    }

    expect_load_error("Zero width rejected", "invalid_dims_zero.pgm", "positive");
    expect_load_error("Negative width rejected", "invalid_dims_negative.pgm", "positive");
    expect_load_error("Non-numeric width rejected", "invalid_dims_text.pgm", "not a valid number");
    expect_load_error("Oversized dimensions rejected (no overflow)", "invalid_dims_overflow.pgm", "exceeds");
    expect_load_error("Pixel above maxval rejected", "out_of_range_pixel.pgm", "outside 0..100");
    expect_load_error("Negative pixel rejected", "negative_pixel.pgm", "malformed");
    expect_load_error("Missing pixel data detected", "missing_data.pgm", "found only 5");
    expect_load_error("Malformed pixel token detected", "malformed_pixel.pgm", "malformed pixel");
    expect_load_error("maxval 0 rejected", "maxval_zero.pgm", "1..255");
    expect_load_error("16-bit maxval reported as unsupported", "maxval_16bit.pgm", "16-bit");
    expect_load_error("Incomplete header detected", "header_incomplete.pgm", "maxval is missing");

    /* save and reload, P2 and P5 */
    img = sample_scene(64, 48);
    ok = img != NULL && pgm_save(img, OUT "roundtrip_p2.pgm", PGM_FORMAT_P2, err, sizeof err);
    back = ok ? pgm_load(OUT "roundtrip_p2.pgm", NULL, err, sizeof err) : NULL;
    record("file I/O", "Save P2 and reload: pixels unchanged", "64x48 scene",
           "identical size, maxval, pixels", image_equal(img, back), "identical=%d %s",
           back ? image_equal(img, back) : 0, back ? "" : err);
    image_free(back);
    ok = img != NULL && pgm_save(img, OUT "roundtrip_p5.pgm", PGM_FORMAT_P5, err, sizeof err);
    back = ok ? pgm_load(OUT "roundtrip_p5.pgm", &fmt, err, sizeof err) : NULL;
    record("file I/O", "Save P5 (binary, ext.) and reload: pixels unchanged", "64x48 scene",
           "identical, format P5", image_equal(img, back) && fmt == PGM_FORMAT_P5,
           "identical=%d %s", back ? image_equal(img, back) : 0, back ? "" : err);
    image_free(back);
    image_free(img);

    {
        static const int v[4] = { 0, 5, 10, 15 };
        img = make_image(2, 2, 15, v);
        ok = pgm_save(img, OUT "maxval15.pgm", PGM_FORMAT_P2, err, sizeof err);
        back = ok ? pgm_load(OUT "maxval15.pgm", NULL, err, sizeof err) : NULL;
        record("file I/O", "maxval 15 preserved through save/reload", "2x2, maxval 15",
               "maxval 15, pixels 0,5,10,15", image_equal(img, back), "maxval=%d",
               back ? back->maxval : -1);
        image_free(img);
        image_free(back);
    }

    /* truncated P5 */
    {
        FILE *f = fopen(OUT "truncated_p5.pgm", "wb");
        if (f != NULL) {
            fputs("P5\n4 4\n255\n", f);
            fputs("abcdef", f);
            fclose(f);
        }
        img = pgm_load(OUT "truncated_p5.pgm", NULL, err, sizeof err);
        record("file I/O", "Truncated binary P5 data detected", "P5 4x4 with 6 bytes",
               "load rejected: missing pixel data", img == NULL && strstr(err, "missing") != NULL, "%s", err);
        image_free(img);
    }
}

/* ------------------------------------------------------------------ */
/* Geometry                                                            */
/* ------------------------------------------------------------------ */

static void test_geometry(void)
{
    char err[ERR_LEN] = "", buf[256];
    Image *src = sample_edges(37, 23), *a, *b, *c, *d;

    a = transform_rotate(src, 90, err, sizeof err);
    b = transform_rotate(a, 90, err, sizeof err);
    c = transform_rotate(b, 90, err, sizeof err);
    d = transform_rotate(c, 90, err, sizeof err);
    record("geometry", "Four 90-degree rotations restore the original", "37x23 image",
           "identical to original; intermediate size 23x37",
           image_equal(src, d) && a->width == 23 && a->height == 37, "equal=%d, after one: %dx%d",
           image_equal(src, d), a->width, a->height);
    {
        Image *r270 = transform_rotate(src, 270, err, sizeof err);
        record("geometry", "rotate 270 equals three rotations of 90", "37x23 image", "identical",
               image_equal(r270, c), "equal=%d", image_equal(r270, c));
        image_free(r270);
    }
    image_free(a); image_free(b); image_free(c); image_free(d);

    {
        static const int v[6] = { 1, 2, 3, 4, 5, 6 };           /* 3x2 */
        static const int cw[6] = { 4, 1, 5, 2, 6, 3 };          /* 2x3 */
        Image *m = make_image(3, 2, 255, v);
        a = transform_rotate(m, 90, err, sizeof err);
        format_pixels(a, buf, sizeof buf);
        record("geometry", "rotate 90 clockwise hand example", "[1 2 3; 4 5 6]",
               "2x3: [4 1; 5 2; 6 3]", a && a->width == 2 && a->height == 3 && pixels_match(a, cw, 6),
               "%s", buf);
        image_free(a);
        a = transform_flip(m, 1, err, sizeof err);
        b = transform_flip(a, 1, err, sizeof err);
        c = transform_flip(m, 0, err, sizeof err);
        {
            static const int fh[6] = { 3, 2, 1, 6, 5, 4 };
            static const int fv[6] = { 4, 5, 6, 1, 2, 3 };
            record("geometry", "Horizontal/vertical flip; flip twice = identity", "[1 2 3; 4 5 6]",
                   "h: [3 2 1; 6 5 4], v: [4 5 6; 1 2 3], hh = original",
                   pixels_match(a, fh, 6) && pixels_match(c, fv, 6) && image_equal(b, m),
                   "h ok=%d v ok=%d hh ok=%d", pixels_match(a, fh, 6), pixels_match(c, fv, 6),
                   image_equal(b, m));
        }
        image_free(a); image_free(b); image_free(c);
        a = transform_enlarge(m, 3, err, sizeof err);
        record("geometry", "Enlarge x3 (nearest neighbour)", "3x2 image", "9x6, block copies",
               a && a->width == 9 && a->height == 6 && IMG_AT(a, 8, 5) == 6 && IMG_AT(a, 3, 0) == 2 &&
               IMG_AT(a, 2, 2) == 1, "%dx%d", a ? a->width : 0, a ? a->height : 0);
        image_free(a);
        a = transform_enlarge(m, 0, err, sizeof err);
        record("geometry", "Invalid enlargement factor 0 rejected", "factor 0", "error",
               a == NULL, "%s", err);
        image_free(a);
        image_free(m);
    }
    {
        int v[16], i;
        static const int expect[4] = { 3, 5, 11, 13 };
        Image *m;
        for (i = 0; i < 16; i++) v[i] = i;
        m = make_image(4, 4, 255, v);
        a = transform_reduce(m, 2, REDUCE_DISCARD, err, sizeof err);
        format_pixels(a, buf, sizeof buf);
        /* (0+1+4+5)/4 = 2.5 -> 3, (2+3+6+7)/4 = 4.5 -> 5, ... (round half up) */
        record("geometry", "Reduce /2 by block averaging (hand computed)", "4x4 values 0..15",
               "2x2: 3,5,11,13", pixels_match(a, expect, 4), "%s", buf);
        image_free(a);
        image_free(m);
        m = sample_smooth(5, 3);
        a = transform_reduce(m, 2, REDUCE_DISCARD, err, sizeof err);
        b = transform_reduce(m, 4, REDUCE_DISCARD, err, sizeof err);
        record("geometry", "Reduce non-divisible size discards edge blocks; too-large divisor rejected",
               "5x3 by 2, then by 4", "2x1; divisor 4 > height 3 -> error",
               a && a->width == 2 && a->height == 1 && b == NULL, "%dx%d, d=4: %s",
               a ? a->width : 0, a ? a->height : 0, b == NULL ? err : "accepted");
        image_free(a); image_free(b); image_free(m);
    }
    {
        Image *m = sample_texture(20, 10);
        Image *r1 = transform_crop(m, -1, 0, 5, 5, err, sizeof err);
        char e1[ERR_LEN];
        Image *r2, *r3, *ok;
        snprintf(e1, sizeof e1, "%s", err);
        r2 = transform_crop(m, 18, 0, 5, 5, err, sizeof err);
        r3 = transform_crop(m, 0, 0, 0, 5, err, sizeof err);
        ok = transform_crop(m, 2, 3, 4, 5, err, sizeof err);
        record("geometry", "Invalid crop coordinates rejected", "x=-1; x=18,w=5 on width 20; w=0",
               "all three rejected", r1 == NULL && r2 == NULL && r3 == NULL, "%s", e1);
        record("geometry", "Valid crop extracts the right pixels", "x=2 y=3 w=4 h=5", "4x5, pixel(0,0)=src(2,3)",
               ok && ok->width == 4 && ok->height == 5 && IMG_AT(ok, 0, 0) == IMG_AT(m, 2, 3) &&
               IMG_AT(ok, 3, 4) == IMG_AT(m, 5, 7), "%dx%d", ok ? ok->width : 0, ok ? ok->height : 0);
        image_free(r1); image_free(r2); image_free(r3); image_free(ok); image_free(m);
    }
    {
        Image *m = sample_scene(40, 30);
        a = transform_resize_bilinear(m, 40, 30, err, sizeof err);
        b = transform_rotate_any(m, 90.0, 1, 0, err, sizeof err);
        c = transform_rotate(m, 90, err, sizeof err);
        record("geometry", "[ext] Bilinear resize to same size and rotate_any(90) are exact",
               "40x30 scene", "identical images", image_equal(a, m) && image_equal(b, c),
               "resize=%d rotate=%d", image_equal(a, m), image_equal(b, c));
        image_free(a); image_free(b); image_free(c); image_free(m);
    }
    image_free(src);
}

/* ------------------------------------------------------------------ */
/* Intensity                                                           */
/* ------------------------------------------------------------------ */

static void test_intensity(void)
{
    char err[ERR_LEN] = "", buf[256];
    Image *src = sample_scene(50, 40), *a, *b;
    ImageStats st;
    Histogram h;

    a = intensity_negative(src, err, sizeof err);
    b = intensity_negative(a, err, sizeof err);
    record("intensity", "Negative applied twice restores the original", "50x40 scene", "identical",
           image_equal(src, b) && IMG_AT(a, 0, 0) == 255 - IMG_AT(src, 0, 0), "equal=%d", image_equal(src, b));
    image_free(a); image_free(b);

    {
        static const int v[4] = { 250, 5, 100, 0 };
        static const int up[4] = { 255, 15, 110, 10 };
        static const int down[4] = { 240, 0, 90, 0 };
        Image *m = make_image(2, 2, 255, v);
        a = intensity_brightness(m, 10, err, sizeof err);
        b = intensity_brightness(m, -10, err, sizeof err);
        record("intensity", "Brightness offset clamps to 0..maxval", "[250 5 100 0] +10 / -10",
               "+10: 255,15,110,10  -10: 240,0,90,0", pixels_match(a, up, 4) && pixels_match(b, down, 4),
               "ok+=%d ok-=%d", pixels_match(a, up, 4), pixels_match(b, down, 4));
        image_free(a); image_free(b); image_free(m);
    }
    {
        static const int v[4] = { 50, 75, 100, 60 };
        static const int ex[4] = { 0, 128, 255, 51 };
        Image *m = make_image(2, 2, 255, v);
        a = intensity_contrast_stretch(m, 0.0, 100.0, err, sizeof err);
        format_pixels(a, buf, sizeof buf);
        record("intensity", "Contrast stretch maps [min,max] to [0,maxval]", "[50 75 100 60]",
               "0,128,255,51  ((v-50)*255/50)", pixels_match(a, ex, 4), "%s", buf);
        image_free(a); image_free(m);
    }
    {
        Image *k = make_constant(8, 8, 77);
        Image *c1 = intensity_contrast_stretch(k, 0, 100, err, sizeof err);
        Image *c2 = intensity_equalize(k, err, sizeof err);
        image_stats(k, &st);
        record("intensity", "Constant image: stretch/equalize unchanged, std 0, no division by zero",
               "8x8 all 77", "unchanged images, min=max=77, std=0",
               image_equal(c1, k) && image_equal(c2, k) && st.min == 77 && st.max == 77 && st.stddev == 0.0,
               "stretch=%d equalize=%d std=%g", image_equal(c1, k), image_equal(c2, k), st.stddev);
        image_free(c1); image_free(c2); image_free(k);
    }
    {
        static const int v[4] = { 10, 127, 128, 200 };
        static const int ex[4] = { 0, 0, 255, 255 };
        Image *m = make_image(2, 2, 255, v);
        a = intensity_threshold(m, 128, err, sizeof err);
        b = intensity_threshold(m, 300, err, sizeof err);
        record("intensity", "Binary threshold v >= T; out-of-range T rejected", "[10 127 128 200], T=128; T=300",
               "0,0,255,255; T=300 error", pixels_match(a, ex, 4) && b == NULL, "ok=%d, T=300: %s",
               pixels_match(a, ex, 4), b == NULL ? err : "accepted");
        image_free(a); image_free(b); image_free(m);
    }
    {
        static const int v[4] = { 0, 255, 255, 255 };
        Image *m = make_image(1, 4, 255, v);
        Image *lo;
        static const int lv[4] = { 0, 5, 10, 15 };
        image_stats(m, &st);
        histogram_compute(m, &h);
        lo = make_image(4, 1, 15, lv);
        {
            Histogram h2;
            histogram_compute(lo, &h2);
            record("intensity", "Statistics and 256-bin histogram (incl. maxval-15 normalisation)",
                   "[0 255 255 255]; maxval-15 image [0 5 10 15]",
                   "mean 191.25, std 255*sqrt(3)/4 = 110.418, bins 0/255; v=15 -> bin 255, v=5 -> bin 85",
                   fabs(st.mean - 191.25) < 1e-9 && fabs(st.stddev - 255.0 * sqrt(3.0) / 4.0) < 1e-9 &&
                   h.counts[0] == 1 && h.counts[255] == 3 && h.total == 4 &&
                   h2.counts[255] == 1 && h2.counts[85] == 1 && h2.counts[170] == 1,
                   "mean %.4f std %.4f bins0=%lu bin255=%lu", st.mean, st.stddev, h.counts[0], h.counts[255]);
        }
        image_free(m);
        image_free(lo);
    }
    {
        Image *eq = intensity_equalize(src, err, sizeof err);
        ImageStats se;
        image_stats(eq, &se);
        record("intensity", "Histogram equalization spreads values over the full range", "50x40 scene",
               "min 0, max 255", se.min == 0 && se.max == 255, "min %d max %d", se.min, se.max);
        image_free(eq);
    }
    {
        static const int v[6] = { 20, 22, 25, 200, 210, 220 };
        Image *m = make_image(3, 2, 255, v);
        int t = intensity_otsu_value(m);
        record("intensity", "[ext] Otsu threshold separates two clusters", "[20 22 25 200 210 220]",
               "26 <= T <= 200", t >= 26 && t <= 200, "T = %d", t);
        image_free(m);
    }
    image_free(src);
}

/* ------------------------------------------------------------------ */
/* Filters                                                             */
/* ------------------------------------------------------------------ */

static void test_filters(void)
{
    char err[ERR_LEN] = "", buf[256];
    Image *m = pgm_load(DATA "hand_filter_3x3.pgm", NULL, err, sizeof err), *a;
    static const int mean_expect[9] = { 23, 30, 37, 43, 50, 57, 63, 70, 77 };
    static const int median_expect[9] = { 20, 30, 30, 40, 50, 60, 70, 70, 80 };

    a = m ? filter_mean(m, 3, err, sizeof err) : NULL;
    format_pixels(a, buf, sizeof buf);
    record("filter", "Hand-calculated 3x3 mean filter (replicate border)", "[10 20 30;40 50 60;70 80 90]",
           "23,30,37,43,50,57,63,70,77", pixels_match(a, mean_expect, 9), "%s", buf);
    image_free(a);
    a = m ? filter_median(m, 3, err, sizeof err) : NULL;
    format_pixels(a, buf, sizeof buf);
    record("filter", "Hand-calculated 3x3 median filter (replicate border)", "[10 20 30;40 50 60;70 80 90]",
           "20,30,30,40,50,60,70,70,80", pixels_match(a, median_expect, 9), "%s", buf);
    image_free(a);
    image_free(m);

    {
        /* impulse: a correct (non in-place) filter gives a symmetric 3x3 block of 10 */
        Image *imp = make_constant(5, 5, 0);
        int x, y, ok = 1;
        IMG_AT(imp, 2, 2) = 90;
        a = filter_mean(imp, 3, err, sizeof err);
        for (y = 0; y < 5; y++) {
            for (x = 0; x < 5; x++) {
                int inside = x >= 1 && x <= 3 && y >= 1 && y <= 3;
                if (IMG_AT(a, x, y) != (inside ? 10 : 0)) ok = 0;
            }
        }
        record("filter", "Filter reads unchanged source (impulse response symmetric)", "5x5 zeros, centre 90",
               "3x3 block of 10, zeros elsewhere", ok, "block ok=%d", ok);
        image_free(a);
        a = filter_median(imp, 3, err, sizeof err);
        record("filter", "Median removes an isolated impulse", "5x5 zeros, centre 90", "all zero",
               IMG_AT(a, 2, 2) == 0, "centre=%d", IMG_AT(a, 2, 2));
        image_free(a);
        image_free(imp);
    }
    {
        double kernel[25], sum = 0.0;
        int i, ok = filter_gaussian_kernel(5, 1.0, kernel);
        for (i = 0; i < 25; i++) sum += kernel[i];
        record("filter", "Gaussian kernel normalised and symmetric", "5x5, sigma 1.0",
               "sum = 1, k(0,0)=k(4,4), centre largest",
               ok && fabs(sum - 1.0) < 1e-12 && fabs(kernel[0] - kernel[24]) < 1e-15 && kernel[12] > kernel[11],
               "sum=%.15f centre=%.5f", sum, kernel[12]);
    }
    {
        Image *k = make_constant(9, 7, 123);
        Image *g = filter_gaussian(k, 5, 2.0, err, sizeof err);
        record("filter", "Gaussian of a constant image is unchanged", "9x7 all 123, 5x5 sigma 2",
               "identical", image_equal(g, k), "equal=%d", image_equal(g, k));
        image_free(g); image_free(k);
    }
    {
        Image *s = pgm_load(DATA "small_2x2.pgm", NULL, err, sizeof err);
        Image *f1 = s ? filter_mean(s, 5, err, sizeof err) : NULL;
        Image *f2 = s ? filter_median(s, 5, err, sizeof err) : NULL;
        Image *f3 = s ? filter_gaussian(s, 5, 1.0, err, sizeof err) : NULL;
        /* replicate border on a 2x2 image: 5x5 window of the top-left pixel
           contains 9x10 + 6x200 + 6x60 + 4x120 = 2130 -> /25 = 85.2 */
        record("filter", "Image smaller than the 5x5 neighbourhood", "2x2 [10 200; 60 120]",
               "2x2 outputs, mean(0,0) = 85", f1 && f2 && f3 && f1->width == 2 && f1->height == 2 &&
               IMG_AT(f1, 0, 0) == 85, "mean(0,0)=%d median(0,0)=%d", f1 ? IMG_AT(f1, 0, 0) : -1,
               f2 ? IMG_AT(f2, 0, 0) : -1);
        image_free(f1); image_free(f2); image_free(f3); image_free(s);
    }
    {
        Image *k = make_constant(5, 5, 10);
        Image *bad1 = filter_mean(k, 4, err, sizeof err);
        Image *bad2 = filter_gaussian(k, 3, 0.0, err, sizeof err);
        record("filter", "Even size and sigma = 0 rejected", "K=4; sigma=0", "both rejected",
               bad1 == NULL && bad2 == NULL, "%s", err);
        image_free(bad1); image_free(bad2); image_free(k);
    }
}

/* ------------------------------------------------------------------ */
/* Edges                                                               */
/* ------------------------------------------------------------------ */

static void test_edges(void)
{
    char err[ERR_LEN] = "";
    Image *step = image_create(8, 6, 255), *a;
    int x, y, ok;
    for (y = 0; y < 6; y++) for (x = 4; x < 8; x++) IMG_AT(step, x, y) = 255;

    a = edge_detect(step, EDGE_SOBEL, -1.0, err, sizeof err);
    record("edge", "Sobel on a vertical step: strength 255 at the boundary, 0 elsewhere",
           "8x6, columns 0-3 = 0, 4-7 = 255", "x=3,4 -> 255; x=0,7 -> 0",
           IMG_AT(a, 3, 2) == 255 && IMG_AT(a, 4, 2) == 255 && IMG_AT(a, 0, 2) == 0 && IMG_AT(a, 7, 2) == 0,
           "x3=%d x4=%d x0=%d", IMG_AT(a, 3, 2), IMG_AT(a, 4, 2), IMG_AT(a, 0, 2));
    image_free(a);
    {
        Image *k = make_constant(6, 6, 90);
        Image *s1 = edge_detect(k, EDGE_SOBEL, -1, err, sizeof err);
        Image *s2 = edge_detect(k, EDGE_PREWITT, 10, err, sizeof err);
        Image *c = edge_canny(k, 1.0, 10, 30, NULL, err, sizeof err);
        ImageStats a1, a2, a3;
        image_stats(s1, &a1); image_stats(s2, &a2); image_stats(c, &a3);
        record("edge", "Constant image has no edges (Sobel, Prewitt, Canny)", "6x6 all 90", "all outputs 0",
               a1.max == 0 && a2.max == 0 && a3.max == 0, "max %d %d %d", a1.max, a2.max, a3.max);
        image_free(s1); image_free(s2); image_free(c); image_free(k);
    }
    a = edge_detect(step, EDGE_PREWITT, 100.0, err, sizeof err);
    record("edge", "Prewitt with threshold gives a binary edge map", "step, T=100", "only 0/255; x=3,4 edges",
           IMG_AT(a, 3, 1) == 255 && IMG_AT(a, 4, 1) == 255 && IMG_AT(a, 1, 1) == 0, "x3=%d x1=%d",
           IMG_AT(a, 3, 1), IMG_AT(a, 1, 1));
    image_free(a);

    a = edge_canny(step, 1.0, 40.0, 20.0, NULL, err, sizeof err);
    record("edge", "Canny rejects low >= high threshold", "low 40, high 20", "error", a == NULL, "%s", err);
    image_free(a);

    {
        Image *big = image_create(32, 16, 255);
        int thin = 1;
        for (y = 0; y < 16; y++) for (x = 16; x < 32; x++) IMG_AT(big, x, y) = 200;
        a = edge_canny(big, 1.0, 10.0, 30.0, NULL, err, sizeof err);
        for (y = 2; y < 14 && a; y++) {
            int cnt = 0;
            for (x = 0; x < 32; x++) cnt += IMG_AT(a, x, y) != 0;
            if (cnt != 1) thin = 0;
        }
        record("edge", "Canny on a step: one-pixel-thin vertical edge", "32x16 step 0|200",
               "exactly one edge pixel per row", a != NULL && thin, "thin=%d", thin);
        image_free(a);
        image_free(big);
    }

    /* hysteresis: weak chain connected to a strong pixel through other weak pixels */
    {
        int w = 10, h = 5;
        double nms[50];
        unsigned char edges[50];
        const int chain[6][2] = { {2, 2}, {3, 2}, {4, 3}, {5, 3}, {6, 2}, {7, 2} };
        int i, chain_ok = 1, total = 0;
        memset(nms, 0, sizeof nms);
        nms[2 * w + 1] = 60.0;                       /* strong (>= 50) */
        for (i = 0; i < 6; i++) nms[chain[i][1] * w + chain[i][0]] = 30.0;  /* weak (>= 20) */
        nms[4 * w + 9] = 30.0;                       /* isolated weak pair */
        nms[4 * w + 8] = 30.0;
        nms[2 * w + 8] = 10.0;                       /* below low */
        ok = canny_hysteresis(nms, w, h, 20.0, 50.0, edges, NULL);
        for (i = 0; i < 6; i++) if (!edges[chain[i][1] * w + chain[i][0]]) chain_ok = 0;
        for (i = 0; i < 50; i++) total += edges[i];
        record("edge", "Canny hysteresis keeps a weak chain linked to a strong edge",
               "strong (1,2) + 6 weak pixels in a chain, isolated weak pair",
               "7 edge pixels incl. far end (7,2); isolated pair dropped",
               ok && chain_ok && total == 7 && edges[2 * w + 7] && !edges[4 * w + 9],
               "chain kept=%d total=%d far-end=%d isolated=%d", chain_ok, total, edges[2 * w + 7],
               edges[4 * w + 9]);
    }
    image_free(step);
}

/* ------------------------------------------------------------------ */
/* LBP                                                                 */
/* ------------------------------------------------------------------ */

static void test_lbp(void)
{
    char err[ERR_LEN] = "";
    Image *m = pgm_load(DATA "hand_lbp_3x3.pgm", NULL, err, sizeof err);
    double h1[256], h2[256];
    unsigned char code = m ? lbp_code_at(m, 1, 1) : 0;
    Image *li = m ? lbp_image(m, LBP_BASIC, err, sizeof err) : NULL;
    size_t used = m ? lbp_histogram(m, LBP_BASIC, h1, err, sizeof err) : 0;

    record("LBP", "Hand-calculated LBP code", "[90 20 60; 10 50 80; 30 70 40]",
           "bits 1,0,1,1,0,1,0,0 (TL..L) = 180", code == 180, "code = %d", code);
    record("LBP", "LBP image border = 0, histogram excludes border", "same 3x3",
           "centre 180, borders 0, 1 pixel counted, hist[180]=1",
           li && IMG_AT(li, 1, 1) == 180 && IMG_AT(li, 0, 0) == 0 && used == 1 && h1[180] == 1.0,
           "centre=%d used=%lu", li ? IMG_AT(li, 1, 1) : -1, (unsigned long)used);
    record("LBP", "[ext] Rotation-invariant and uniform mapping", "code 180 = 10110100",
           "ri = 45 (00101101), 6 transitions -> uniform code 9",
           lbp_rotation_min(180) == 45 && lbp_transitions(180) == 6 && lbp_map_code(180, LBP_UNIFORM) == 9,
           "ri=%d transitions=%d uniform=%d", lbp_rotation_min(180), lbp_transitions(180),
           lbp_map_code(180, LBP_UNIFORM));
    image_free(li);
    image_free(m);

    {
        Image *t = sample_texture(64, 64), *s = sample_smooth(64, 64), *r;
        double sum = 0.0, d_same, d_diff;
        int i;
        lbp_histogram(t, LBP_BASIC, h1, err, sizeof err);
        for (i = 0; i < 256; i++) sum += h1[i];
        lbp_histogram(s, LBP_BASIC, h2, err, sizeof err);
        d_same = lbp_distance(h1, h1, LBP_DIST_L1);
        d_diff = lbp_distance(h1, h2, LBP_DIST_L1);
        record("LBP", "Normalised histogram sums to 1; L1 distance 0 for itself, > 0 otherwise",
               "texture vs smooth (64x64)", "sum 1, d(self)=0, d(other)>0, d<=2",
               fabs(sum - 1.0) < 1e-9 && d_same == 0.0 && d_diff > 0.0 && d_diff <= 2.0,
               "sum=%.9f d(self)=%g d(other)=%.4f", sum, d_same, d_diff);
        r = transform_rotate(t, 90, err, sizeof err);
        lbp_histogram(t, LBP_RI, h1, err, sizeof err);
        lbp_histogram(r, LBP_RI, h2, err, sizeof err);
        record("LBP", "[ext] Rotation-invariant LBP histogram unchanged by a 90-degree rotation",
               "texture 64x64 and its rotation", "distance 0", lbp_distance(h1, h2, LBP_DIST_L1) < 1e-12,
               "d=%g", lbp_distance(h1, h2, LBP_DIST_L1));
        image_free(r); image_free(t); image_free(s);
    }
    {
        Image *s = pgm_load(DATA "small_2x2.pgm", NULL, err, sizeof err);
        Image *li2 = s ? lbp_image(s, LBP_BASIC, err, sizeof err) : NULL;
        record("LBP", "LBP rejects images smaller than 3x3", "2x2 image", "error", s && li2 == NULL, "%s", err);
        image_free(li2); image_free(s);
    }
}

/* ------------------------------------------------------------------ */
/* Noise and metrics                                                   */
/* ------------------------------------------------------------------ */

static void test_noise_metrics(void)
{
    char err[ERR_LEN] = "", ptxt[64];
    Image *clean = make_constant(256, 256, 100), *copy = image_clone(clean), *n1, *n2, *n3;
    size_t i, changed = 0, salt = 0;
    QualityMetrics qm;

    n1 = noise_salt_pepper(clean, 0.05, 42, err, sizeof err);
    n2 = noise_salt_pepper(clean, 0.05, 42, err, sizeof err);
    n3 = noise_salt_pepper(clean, 0.05, 43, err, sizeof err);
    for (i = 0; i < image_pixel_count(clean); i++) {
        if (n1->pixels[i] != 100) changed++;
        if (n1->pixels[i] == 255) salt++;
    }
    record("noise", "Salt-and-pepper density is exact", "256x256 constant, density 0.05",
           "round(0.05*65536) = 3277 pixels changed, ~half salt", changed == 3277 && salt == 3277 - 3277 / 2,
           "changed=%lu salt=%lu", (unsigned long)changed, (unsigned long)salt);
    record("noise", "Same seed reproduces the noise; other seed differs; clean image untouched",
           "seed 42 twice, seed 43", "n(42)==n(42), n(42)!=n(43), clean unchanged",
           image_equal(n1, n2) && !image_equal(n1, n3) && image_equal(clean, copy),
           "same=%d different=%d clean-intact=%d", image_equal(n1, n2), !image_equal(n1, n3),
           image_equal(clean, copy));
    image_free(n2); image_free(n3);
    n2 = noise_salt_pepper(clean, 1.5, 1, err, sizeof err);
    record("noise", "Invalid density rejected", "density 1.5", "error", n2 == NULL, "%s", err);

    metrics_compare(clean, copy, &qm, err, sizeof err);
    metrics_format_psnr(qm.psnr, ptxt, sizeof ptxt);
    record("metrics", "Identical images: MSE 0, PSNR infinite (no division by zero)", "image vs copy",
           "MSE 0, PSNR 'inf (perfect reconstruction)', SSIM 1",
           qm.mse == 0.0 && qm.perfect && strstr(ptxt, "inf") != NULL && fabs(qm.ssim - 1.0) < 1e-12,
           "MSE %g, PSNR %s, SSIM %.4f", qm.mse, ptxt, qm.ssim);
    {
        Image *shift = make_constant(256, 256, 110);
        metrics_compare(clean, shift, &qm, err, sizeof err);
        record("metrics", "Known MSE/PSNR", "constant 100 vs constant 110",
               "MSE 100, PSNR 10*log10(255^2/100) = 28.1308 dB",
               fabs(qm.mse - 100.0) < 1e-9 && fabs(qm.psnr - 28.1308) < 1e-3, "MSE %.4f PSNR %.4f",
               qm.mse, qm.psnr);
        image_free(shift);
    }
    image_free(n1); image_free(clean); image_free(copy);
}

/* ------------------------------------------------------------------ */
/* Session, history, scripts                                           */
/* ------------------------------------------------------------------ */

static int apply_text(Session *s, const char *text)
{
    Op op;
    char err[ERR_LEN];
    return op_parse_line(text, &op, err, sizeof err) && session_apply(s, &op, err, sizeof err);
}

static void test_session(void)
{
    char err[ERR_LEN] = "", label[128];
    Session s;
    Image *after2 = NULL, *before;
    int ok;
    Op op;

    session_init(&s);
    ok = session_load(&s, DATA "does_not_exist.pgm", err, sizeof err);
    record("session", "Failed load keeps the session empty", "missing file", "load fails, no image",
           !ok && !session_has_image(&s), "%s", err);

    {
        Image *scene = sample_scene(60, 40);
        pgm_save(scene, OUT "session_input.pgm", PGM_FORMAT_P2, err, sizeof err);
        image_free(scene);
    }
    session_load(&s, OUT "session_input.pgm", err, sizeof err);
    apply_text(&s, "median 3");
    apply_text(&s, "contrast");
    after2 = image_clone(s.current);
    apply_text(&s, "sobel");
    session_undo(&s, label, sizeof label, err, sizeof err);
    record("session", "Undo restores the previous image and history", "median 3, contrast, sobel, undo",
           "image = after 2 ops, pipeline 'median 3, contrast', log records undo",
           image_equal(s.current, after2) && s.history.pipeline.count == 2 &&
           strcmp(sl_last(&s.history.pipeline), "contrast") == 0 && strstr(sl_last(&s.history.log), "undo") != NULL,
           "pipeline=%lu last=%s", (unsigned long)s.history.pipeline.count, sl_last(&s.history.pipeline) ? sl_last(&s.history.pipeline) : "-");
    session_redo(&s, label, sizeof label, err, sizeof err);
    record("session", "[ext] Redo re-applies the undone operation", "redo", "pipeline 3, last 'sobel'",
           s.history.pipeline.count == 3 && strcmp(sl_last(&s.history.pipeline), "sobel") == 0,
           "pipeline=%lu", (unsigned long)s.history.pipeline.count);

    before = image_clone(s.current);
    op_parse_line("crop 50 30 20 20", &op, err, sizeof err);
    ok = session_apply(&s, &op, err, sizeof err);
    record("session", "Failed operation leaves image and history unchanged", "crop 50 30 20 20 on 60x40",
           "error; image and pipeline unchanged",
           !ok && image_equal(before, s.current) && s.history.pipeline.count == 3, "%s", err);
    image_free(before);

    session_reset(&s, err, sizeof err);
    ok = image_equal(s.current, s.original) && s.history.pipeline.count == 0;
    session_undo(&s, label, sizeof label, err, sizeof err);
    record("session", "Reset restores the original; reset itself can be undone", "reset, undo",
           "after reset: original, empty pipeline; after undo: 3 ops again",
           ok && s.history.pipeline.count == 3, "reset ok=%d pipeline after undo=%lu", ok,
           (unsigned long)s.history.pipeline.count);

    /* export history and replay it as a script: identical result */
    {
        Session r;
        ScriptContext ctx;
        Image *expected = image_clone(s.current);
        int replay_ok;
        history_export(&s.history, OUT "history.txt", NULL, err, sizeof err);
        session_init(&r);
        script_context_init(&ctx);
        ctx.verbose = 0;
        replay_ok = script_run_file(&r, OUT "history.txt", &ctx, err, sizeof err);
        record("session", "Exported history replays to the identical image", "history.txt via script",
               "replay succeeds, image identical", replay_ok && image_equal(r.current, expected),
               "identical=%d %s", replay_ok ? image_equal(r.current, expected) : 0, replay_ok ? "" : err);
        session_free(&r);
        image_free(expected);
    }
    image_free(after2);
    session_free(&s);

    {
        Op o;
        char e1[ERR_LEN], e2[ERR_LEN], e3[ERR_LEN];
        int a = op_parse_line("blur 3", &o, e1, sizeof e1);
        int b = op_parse_line("gaussian 5", &o, e2, sizeof e2);
        int c = op_parse_line("median three", &o, e3, sizeof e3);
        record("session", "Invalid commands rejected by the parser", "'blur 3', 'gaussian 5', 'median three'",
               "unknown op; wrong parameter count; not an integer", !a && !b && !c, "%s | %s", e1, e2);
    }
}

/* ------------------------------------------------------------------ */
/* Robustness                                                          */
/* ------------------------------------------------------------------ */

/* 1 if img is a structurally valid image */
static int image_valid(const Image *img)
{
    size_t i, n;
    if (img == NULL || img->pixels == NULL || !image_size_ok(img->width, img->height) ||
        img->maxval < 1 || img->maxval > 255) {
        return 0;
    }
    n = image_pixel_count(img);
    for (i = 0; i < n; i++) {
        if (img->pixels[i] > img->maxval) {
            return 0;
        }
    }
    return 1;
}

static int write_bytes(const char *path, const unsigned char *data, size_t len)
{
    FILE *f = fopen(path, "wb");
    int ok;
    if (f == NULL) {
        return 0;
    }
    ok = fwrite(data, 1, len, f) == len;
    return fclose(f) == 0 && ok;
}

static void test_robustness(void)
{
    char err[ERR_LEN] = "";
    Image *img;

    /* Windows line endings */
    {
        static const int expect[6] = { 1, 2, 3, 4, 5, 255 };
        char buf[64];
        img = pgm_load(DATA "crlf_windows.pgm", NULL, err, sizeof err);
        format_pixels(img, buf, sizeof buf);
        record("robustness", "P2 file with Windows CRLF line endings and a comment", "crlf_windows.pgm",
               "3x2, pixels 1,2,3,4,5,255", img && img->width == 3 && img->height == 2 && pixels_match(img, expect, 6),
               "%s", img ? buf : err);
        image_free(img);
    }

    /* Loader fuzzing: mutated valid files and random garbage must never
       crash; each result is either a valid image or an error message. */
    {
        static const char p2_text[] = "P2\n# fuzz base\n5 4\n200\n0 10 20 30 40\n50 60 70 80 90\n"
                                      "100 110 120 130 140\n150 160 170 180 200\n";
        unsigned char base_p5[11 + 20], buf[256];
        Rng rng;
        int iter, accepted = 0, rejected = 0, bad = 0;
        const int iterations = 3000;
        memcpy(base_p5, "P5\n5 4\n200\n", 11);
        for (iter = 0; iter < 20; iter++) base_p5[11 + iter] = (unsigned char)(iter * 10);
        rng_seed(&rng, 2026);
        for (iter = 0; iter < iterations; iter++) {
            size_t len;
            int m, mutations = 1 + (int)rng_range(&rng, 4);
            if (iter % 10 == 9) {
                /* random garbage, sometimes with a valid magic number */
                len = rng_range(&rng, 120);
                for (m = 0; m < (int)len; m++) buf[m] = (unsigned char)rng_range(&rng, 256);
                if (len >= 2 && (iter % 20 == 9)) { buf[0] = 'P'; buf[1] = (unsigned char)(iter % 40 == 9 ? '2' : '5'); }
            } else {
                if (iter % 2 == 0) {
                    len = sizeof p2_text - 1;
                    memcpy(buf, p2_text, len);
                } else {
                    len = sizeof base_p5;
                    memcpy(buf, base_p5, len);
                }
                for (m = 0; m < mutations; m++) {
                    unsigned long kind = rng_range(&rng, 4), pos = len ? rng_range(&rng, (unsigned long)len) : 0;
                    if (kind == 0 && len > 0) {                       /* replace a byte */
                        static const char pick[] = "0123456789 -#\n\r\tPx9";
                        buf[pos] = rng_range(&rng, 2) ? (unsigned char)pick[rng_range(&rng, (unsigned long)(sizeof pick - 1))]
                                                      : (unsigned char)rng_range(&rng, 256);
                    } else if (kind == 1 && len > 0) {                /* delete a byte */
                        memmove(buf + pos, buf + pos + 1, len - pos - 1);
                        len--;
                    } else if (kind == 2 && len + 1 < sizeof buf) {   /* insert a byte */
                        memmove(buf + pos + 1, buf + pos, len - pos);
                        buf[pos] = (unsigned char)"9 #\n"[rng_range(&rng, 4)];
                        len++;
                    } else {                                          /* truncate */
                        len = pos;
                    }
                }
            }
            if (!write_bytes(OUT "fuzz.pgm", buf, len)) {
                bad++;
                continue;
            }
            err[0] = '\0';
            img = pgm_load(OUT "fuzz.pgm", NULL, err, sizeof err);
            if (img != NULL) {
                if (image_valid(img)) accepted++; else bad++;
                image_free(img);
            } else {
                if (err[0] != '\0') rejected++; else bad++;
            }
        }
        record("robustness", "Loader fuzz test: 3000 corrupted / random files", "mutated P2/P5 files, random bytes",
               "no crash; every file gives a valid image or an error message", bad == 0 && accepted + rejected == iterations,
               "%d accepted as valid, %d rejected with a message, %d invalid outcomes", accepted, rejected, bad);
    }

    /* Random command sequences: thousands of operations with random (often
       invalid) parameters, undo, redo and reset. The image must always stay
       valid, and replaying the recorded pipeline must reproduce it. */
    {
        static const char *params[] = { "-5", "0", "1", "2", "3", "5", "7", "15", "16", "90", "180", "270",
                                        "h", "v", "0.5", "1.4", "40", "255", "300", "abc", "1e9", "-1e9",
                                        "basic", "ri", "uniform", "0.1", "25%" };
        const int nparams = (int)(sizeof params / sizeof params[0]);
        Session s;
        Rng rng;
        int step, ok_ops = 0, failed_ops = 0, invalid = 0, replay_checks = 0, replay_bad = 0;
        const int steps = 4000;
        Image *start = sample_scene(24, 18);
        session_init(&s);
        rng_seed(&rng, 77);
        session_set_image(&s, start, "fuzz-start", err, sizeof err);
        for (step = 0; step < steps; step++) {
            unsigned long r = rng_range(&rng, 100);
            char line[128], label[128];
            if (r < 8) {
                session_undo(&s, label, sizeof label, err, sizeof err);
            } else if (r < 12) {
                session_redo(&s, label, sizeof label, err, sizeof err);
            } else if (r < 14 || image_pixel_count(s.current) > 20000) {
                session_reset(&s, err, sizeof err);
            } else {
                Op op;
                int k, np = (int)rng_range(&rng, 5);
                snprintf(line, sizeof line, "%s", op_info((OpType)rng_range(&rng, OP_COUNT))->name);
                for (k = 0; k < np; k++) {
                    strcat(line, " ");
                    strcat(line, params[rng_range(&rng, (unsigned long)nparams)]);
                }
                if (op_parse_line(line, &op, err, sizeof err) && session_apply(&s, &op, err, sizeof err)) {
                    ok_ops++;
                } else {
                    failed_ops++;
                }
            }
            if (!image_valid(s.current)) {
                invalid++;
            }
            if (step % 50 == 49) {
                /* replay the effective pipeline on the original image */
                Image *cur = image_clone(s.original);
                size_t i;
                replay_checks++;
                for (i = 0; cur != NULL && i < s.history.pipeline.count; i++) {
                    Op op;
                    Image *next = NULL;
                    if (op_parse_line(s.history.pipeline.items[i], &op, err, sizeof err)) {
                        next = op_apply(cur, &op, err, sizeof err);
                    }
                    image_free(cur);
                    cur = next;
                }
                if (!image_equal(cur, s.current)) {
                    replay_bad++;
                }
                image_free(cur);
            }
        }
        record("robustness", "4000 random commands (often invalid), undo, redo, reset",
               "random op names and parameters on a 24x18 image",
               "no crash, image always valid, history replay always reproduces the image",
               invalid == 0 && replay_bad == 0 && ok_ops > 0 && failed_ops > 0,
               "%d applied, %d rejected, %d invalid states, %d/%d replays identical", ok_ops, failed_ops,
               invalid, replay_checks - replay_bad, replay_checks);
        session_free(&s);
    }
}

/* ------------------------------------------------------------------ */
/* End-to-end: drive the real interactive program through its menu     */
/* ------------------------------------------------------------------ */

static const char *g_imgproc = NULL;
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* Launch the real executable. On Windows redirect explicit handles and
   collect its exit code directly without an intermediate command shell. */
static int launch_app(const char *args, const char *input, const char *output)
{
    char cmd[PATH_LEN*2];
#ifdef _WIN32
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    SECURITY_ATTRIBUTES sa = {sizeof sa,NULL,TRUE};
    DWORD code = 1;
    memset(&si,0,sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    if (snprintf(cmd,sizeof cmd,"\"%s\" %s",g_imgproc,args) >= (int)sizeof cmd) return -1;
    si.hStdInput = CreateFileA(input ? input : "NUL",GENERIC_READ,FILE_SHARE_READ,&sa,OPEN_EXISTING,0,NULL);
    si.hStdError = si.hStdOutput = CreateFileA(output,GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_ALWAYS,0,NULL);
    if (si.hStdInput != INVALID_HANDLE_VALUE && si.hStdOutput != INVALID_HANDLE_VALUE &&
        CreateProcessA(g_imgproc,cmd,NULL,NULL,TRUE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi)) {
        if (WaitForSingleObject(pi.hProcess,60000) == WAIT_OBJECT_0)
            GetExitCodeProcess(pi.hProcess,&code);
        else {
            TerminateProcess(pi.hProcess,1);
            WaitForSingleObject(pi.hProcess,5000);
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    if (si.hStdInput != INVALID_HANDLE_VALUE) CloseHandle(si.hStdInput);
    if (si.hStdOutput != INVALID_HANDLE_VALUE) CloseHandle(si.hStdOutput);
    return (int)code;
#else
    if (snprintf(cmd,sizeof cmd,"\"%s\" %s < %s > %s 2>&1",g_imgproc,args,
                 input ? input : "/dev/null",output) >= (int)sizeof cmd) return -1;
    return system(cmd);
#endif
}

static int write_text(const char *path, const char *text)
{
    return write_bytes(path, (const unsigned char *)text, strlen(text));
}

static int file_contains(const char *path, const char *needle)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long len;
    int found = 0;
    if (f == NULL) return 0;
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = (char *)malloc((size_t)len + 1);
    if (buf != NULL) {
        size_t got = fread(buf, 1, (size_t)len, f);
        buf[got] = '\0';
        found = strstr(buf, needle) != NULL;
        free(buf);
    }
    fclose(f);
    return found;
}

static void test_end_to_end(void)
{
    char err[ERR_LEN] = "";
    Image *src, *expected = NULL, *got;
    int rc;

    if (g_imgproc == NULL || !util_file_exists(g_imgproc)) {
        /* three entries, so the numbering of later tests stays the same */
        static const char *names[3] = { "Completion standard via the real menu (invalid input mixed in)",
                                        "History exported from the menu replays to the saved image",
                                        "Input ends in the middle of a menu dialog (EOF)" };
        int k;
        for (k = 0; k < 3; k++) {
            record("end-to-end", names[k], "-", "program available", 0, "%s not found (build imgproc first)",
                   g_imgproc ? g_imgproc : "imgproc");
        }
        return;
    }
    /* an image the program has never seen: generated here, saved as P5 */
    src = sample_texture(70, 50);
    pgm_save(src, OUT "unfamiliar.pgm", PGM_FORMAT_P5, err, sizeof err);
    remove(OUT "e2e_result.pgm");
    remove(OUT "e2e_history.txt");
    /* the completion-standard scenario, with invalid inputs mixed in:
       load, median 3, contrast, Sobel, threshold, undo, failed crop, save,
       export history, exit */
    write_text(OUT "menu_input.txt",
               "abc\n"                              /* invalid menu choice     */
               "99\n"                               /* out-of-range choice     */
               "1\n" OUT "unfamiliar.pgm\n"         /* load                    */
               "6\n3\n3\n"                          /* median 3x3              */
               "5\n3\n"                             /* contrast stretch        */
               "7\n1\n1\n"                          /* Sobel, grayscale        */
               "5\n5\n60\n"                         /* threshold 60            */
               "10\n"                               /* undo threshold          */
               "4\n8\n500\n0\n10\n10\n"             /* invalid crop -> fails   */
               "2\n" OUT "e2e_result.pgm\n1\n"      /* save as P2              */
               "13\ny\n" OUT "e2e_history.txt\n"    /* export history          */
               "0\n");                              /* exit                    */
    rc = launch_app("", OUT "menu_input.txt", OUT "menu_output.txt");

    /* expected result computed directly with the library */
    if (src != NULL) {
        Image *a = filter_median(src, 3, err, sizeof err);
        Image *b = a ? intensity_contrast_stretch(a, 0, 100, err, sizeof err) : NULL;
        expected = b ? edge_detect(b, EDGE_SOBEL, -1.0, err, sizeof err) : NULL;
        image_free(a);
        image_free(b);
    }
    got = pgm_load(OUT "e2e_result.pgm", NULL, err, sizeof err);
    record("end-to-end", "Completion standard via the real menu (invalid input mixed in)",
           "load unfamiliar P5 -> median 3 -> contrast -> Sobel -> threshold -> undo -> bad crop -> save -> exit",
           "exit code 0; saved image = median+contrast+Sobel computed directly; errors reported",
           rc == 0 && got != NULL && image_equal(got, expected) &&
           file_contains(OUT "menu_output.txt", "Invalid input") &&
           file_contains(OUT "menu_output.txt", "FAILED: crop") &&
           file_contains(OUT "menu_output.txt", "Undone: threshold 60"),
           "exit=%d, saved=%s, identical=%d", rc, got ? "yes" : "no", image_equal(got, expected));
    image_free(got);

    /* the exported history replays to the same image */
    {
        Session r;
        ScriptContext ctx;
        int ok;
        session_init(&r);
        script_context_init(&ctx);
        ctx.verbose = 0;
        ok = script_run_file(&r, OUT "e2e_history.txt", &ctx, err, sizeof err);
        record("end-to-end", "History exported from the menu replays to the saved image", "e2e_history.txt",
               "script runs; image identical", ok && image_equal(r.current, expected),
               "identical=%d %s", ok ? image_equal(r.current, expected) : 0, ok ? "" : err);
        session_free(&r);
    }

    /* input ends in the middle of a dialog: the program must exit cleanly */
    write_text(OUT "menu_input_eof.txt", "1\n" OUT "unfamiliar.pgm\n6\n");
    rc = launch_app("", OUT "menu_input_eof.txt", OUT "menu_output_eof.txt");
    record("end-to-end", "Input ends in the middle of a menu dialog (EOF)", "load, open filter menu, then EOF",
           "program exits cleanly with code 0, no endless loop", rc == 0, "exit=%d", rc);

    image_free(expected);
    image_free(src);
}

/* ------------------------------------------------------------------ */
/* Tests added after mutation testing (tools/mutation_test.py) showed   */
/* that these deliberate bugs were not detected by any earlier test.   */
/* ------------------------------------------------------------------ */

static void test_mutation_gaps(void)
{
    char err[ERR_LEN] = "", label[128];

    /* crop exactly up to the right/bottom border is valid, one more is not */
    {
        Image *m = sample_texture(20, 10);
        Image *edge = transform_crop(m, 16, 6, 4, 4, err, sizeof err);
        Image *over = transform_crop(m, 17, 6, 4, 4, err, sizeof err);
        record("geometry", "Crop touching the right/bottom border is accepted, one pixel more is not",
               "20x10: x=16 w=4 (ends at 20); x=17 w=4 (ends at 21)", "first 4x4 with last pixel = src(19,9); second rejected",
               edge != NULL && IMG_AT(edge, 3, 3) == IMG_AT(m, 19, 9) && over == NULL,
               "edge crop %s, overflowing crop %s", edge ? "accepted" : "rejected", over ? "accepted" : "rejected");
        image_free(edge);
        image_free(over);
        image_free(m);
    }
    /* LBP: a neighbour EQUAL to the centre sets its bit (s(x) = 1 for x >= 0) */
    {
        static const int v[9] = { 50, 50, 50, 50, 50, 50, 50, 50, 50 };
        static const int w2[9] = { 50, 49, 50, 50, 50, 51, 50, 49, 50 };
        Image *flat = make_image(3, 3, 255, v), *mixed = make_image(3, 3, 255, w2);
        unsigned char c1 = lbp_code_at(flat, 1, 1), c2 = lbp_code_at(mixed, 1, 1);
        /* mixed: TL=50 T=49 TR=50 R=51 BR=50 B=49 BL=50 L=50 -> 1,0,1,1,1,0,1,1 = 187 */
        record("LBP", "Ties: neighbour equal to the centre gives bit 1", "3x3 all 50; [50 49 50; 50 50 51; 50 49 50]",
               "codes 255 and 187 (10111011)", c1 == 255 && c2 == 187, "codes %d and %d", c1, c2);
        image_free(flat);
        image_free(mixed);
    }
    /* a new operation after undo must discard the redo stack */
    {
        Session s;
        Op op;
        int redo_ok;
        session_init(&s);
        session_set_image(&s, sample_scene(16, 12), "redo-test", err, sizeof err);
        op_parse_line("negative", &op, err, sizeof err);
        session_apply(&s, &op, err, sizeof err);
        session_undo(&s, label, sizeof label, err, sizeof err);
        op_parse_line("flip h", &op, err, sizeof err);
        session_apply(&s, &op, err, sizeof err);
        redo_ok = session_redo(&s, label, sizeof label, err, sizeof err);
        record("session", "A new operation after undo clears the redo stack", "negative, undo, flip h, redo",
               "redo refused ('nothing to redo'); pipeline = [flip h]",
               !redo_ok && s.redo_count == 0 && s.history.pipeline.count == 1 &&
               strcmp(sl_last(&s.history.pipeline), "flip h") == 0,
               "redo %s, pipeline length %lu", redo_ok ? "accepted" : err, (unsigned long)s.history.pipeline.count);
        session_free(&s);
    }
    /* hand-calculated histogram equalization */
    {
        /* values 10,10,20,30: cdf 2,3,4, cdf_min = 2, N = 4
           out = round((cdf - 2) / (4 - 2) * 255) -> 0, 0, 128 (127.5), 255 */
        static const int v[4] = { 10, 10, 20, 30 };
        static const int ex[4] = { 0, 0, 128, 255 };
        char buf[64];
        Image *m = make_image(2, 2, 255, v);
        Image *eq = intensity_equalize(m, err, sizeof err);
        format_pixels(eq, buf, sizeof buf);
        record("intensity", "Hand-calculated histogram equalization", "[10 10; 20 30]",
               "0,0,128,255 (cdf_min = 2, N = 4)", pixels_match(eq, ex, 4), "%s", buf);
        image_free(eq);
        image_free(m);
    }
    /* negative of an image whose maxval is below 255 */
    {
        static const int v[3] = { 0, 5, 15 };
        static const int ex[3] = { 15, 10, 0 };
        char buf[64];
        Image *m = make_image(3, 1, 15, v);
        Image *neg = intensity_negative(m, err, sizeof err);
        format_pixels(neg, buf, sizeof buf);
        record("intensity", "Negative uses the image's own maxval (15)", "[0 5 15], maxval 15",
               "15,10,0 and maxval 15", pixels_match(neg, ex, 3) && neg->maxval == 15, "%s", buf);
        image_free(neg);
        image_free(m);
    }
}

/* Unsaved changes must also be protected when "load" or a script with a
 * "load" line is typed in the command prompt (menu 16). */
static void test_command_prompt_unsaved(void)
{
    char err[ERR_LEN] = "";
    Image *src, *expected, *got;
    int rc;
    if (g_imgproc == NULL || !util_file_exists(g_imgproc)) {
        record("end-to-end", "Command-prompt load/run asks before discarding unsaved changes", "-",
               "program available", 0, "%s not found (build imgproc first)", g_imgproc ? g_imgproc : "imgproc");
        return;
    }
    src = sample_scene(40, 30);
    pgm_save(src, OUT "unsaved_src.pgm", PGM_FORMAT_P2, err, sizeof err);
    remove(OUT "e2e_cancel.pgm");
    write_text(OUT "menu_input_cancel.txt",
               "1\n" OUT "unsaved_src.pgm\n"          /* load                          */
               "5\n1\n"                               /* negative -> unsaved change     */
               "16\n"                                 /* command prompt                 */
               "load " DATA "small_2x2.pgm\nc\n"      /* load -> cancel                 */
               "run " DATA "failing_script.txt\nc\n"  /* script with a load -> cancel   */
               "\n"                                   /* back to the main menu          */
               "2\n" OUT "e2e_cancel.pgm\n1\n"        /* save                           */
               "0\n");
    rc = launch_app("", OUT "menu_input_cancel.txt", OUT "menu_output_cancel.txt");
    expected = src ? intensity_negative(src, err, sizeof err) : NULL;
    got = pgm_load(OUT "e2e_cancel.pgm", NULL, err, sizeof err);
    record("end-to-end", "Command-prompt load/run asks before discarding unsaved changes",
           "load, negative, menu 16: 'load other.pgm' -> c, 'run script-with-load' -> c, save",
           "both cancelled with a message; saved image = negative of the first image",
           rc == 0 && image_equal(got, expected) &&
           file_contains(OUT "menu_output_cancel.txt", "Load cancelled; current image kept.") &&
           file_contains(OUT "menu_output_cancel.txt", "Script not run; current image kept."),
           "exit=%d, saved image %s", rc, image_equal(got, expected) ? "is the edited image" : "differs");
    image_free(got);
    image_free(expected);
    image_free(src);
}

/* ------------------------------------------------------------------ */
/* Optional extensions: hand-calculated checks, batch mode, size check */
/* ------------------------------------------------------------------ */

static void test_extensions(void)
{
    char err[ERR_LEN] = "", buf[128];

    /* bilinear interpolation, worked out by hand: source sample positions
       sx = (x + 0.5) * 2/3 - 0.5 -> -0.17 (clamped to 0), 0.5, 1.17 (clamped to 1) */
    {
        static const int v[4] = { 0, 100, 100, 200 };
        static const int ex[9] = { 0, 50, 100, 50, 100, 150, 100, 150, 200 };
        Image *m = make_image(2, 2, 255, v);
        Image *r = transform_resize_bilinear(m, 3, 3, err, sizeof err);
        format_pixels(r, buf, sizeof buf);
        record("extension", "[ext] Bilinear resize, hand-calculated", "[0 100; 100 200] resized to 3x3",
               "[0 50 100; 50 100 150; 100 150 200]", pixels_match(r, ex, 9), "%s", buf);
        image_free(r);
        image_free(m);
    }

    /* adaptive threshold: out = M if v > mean_3x3 - C (replicate border) */
    {
        static const int v[9] = { 10, 10, 10, 10, 50, 10, 10, 10, 10 };
        static const int ex0[9] = { 0, 0, 0, 0, 255, 0, 0, 0, 0 };
        static const int flat[9] = { 10, 10, 10, 10, 10, 10, 10, 10, 10 };
        Image *m = make_image(3, 3, 255, v), *k = make_image(3, 3, 255, flat);
        Image *a0 = intensity_adaptive_threshold(m, 3, 0, err, sizeof err);   /* every mean = 130/9 = 14.4 */
        Image *a5 = intensity_adaptive_threshold(m, 3, 5, err, sizeof err);   /* 10 > 14.4 - 5 = 9.4 */
        Image *tie = intensity_adaptive_threshold(k, 3, 0, err, sizeof err);  /* 10 > 10 is false */
        Image *bad = intensity_adaptive_threshold(m, 4, 0, err, sizeof err);
        ImageStats s5, st;
        memset(&s5, 0, sizeof s5);
        memset(&st, 0, sizeof st);
        if (a5) image_stats(a5, &s5);
        if (tie) image_stats(tie, &st);
        format_pixels(a0, buf, sizeof buf);
        record("extension", "[ext] Adaptive threshold, hand-calculated",
               "[10 10 10; 10 50 10; 10 10 10], K=3 with C=0 and C=5; flat image C=0; K=4",
               "C=0: only the centre is 255; C=5: all 255; tie v = mean -> 0; even K rejected",
               pixels_match(a0, ex0, 9) && a5 && s5.min == 255 && tie && st.max == 0 && bad == NULL,
               "C=0: %s; C=5 min %d; tie max %d; K=4 %s", buf, a5 ? s5.min : -1, tie ? st.max : -1,
               bad == NULL ? "rejected" : "accepted");
        image_free(a0); image_free(a5); image_free(tie); image_free(bad);
        image_free(m); image_free(k);
    }

    /* the size every result must have (used by session_apply at run time) */
    {
        static const char *ops[] = { "enlarge 3", "reduce 2", "resize 4 9", "rotate 90", "rotate 180",
                                     "rotate 270", "rotate -90", "flip h", "flip v", "crop 1 1 3 2",
                                     "rotate_any 30 0", "median 3", "sobel", "canny 1 10 30", "lbp ri",
                                     "normalize", "equalize", "saltpepper 0.1 1" };
        const int nops = (int)(sizeof ops / sizeof ops[0]);
        Image *src = sample_scene(7, 5);
        int i, checked = 0, wrong = 0, expand_unknown;
        Op op;
        for (i = 0; i < nops; i++) {
            Image *out;
            int ew, eh;
            if (!op_parse_line(ops[i], &op, err, sizeof err)) {
                wrong++;
                continue;
            }
            out = op_apply(src, &op, err, sizeof err);
            if (out == NULL || !op_expected_size(&op, src, &ew, &eh) ||
                out->width != ew || out->height != eh) {
                wrong++;
            }
            checked++;
            image_free(out);
        }
        op_parse_line("rotate_any 30", &op, err, sizeof err);
        expand_unknown = !op_expected_size(&op, src, &i, &i);
        record("extension", "Run-time size check: expected size matches every operation's result",
               "18 operations on a 7x5 image (enlarge 3 -> 21x15, reduce 2 -> 3x2, rotate 90 -> 5x7, ...)",
               "all sizes as expected; rotate_any with an expanding canvas has no fixed size",
               wrong == 0 && checked == nops && expand_unknown,
               "%d checked, %d wrong, expanding rotation %s", checked, wrong,
               expand_unknown ? "not predicted" : "predicted");
        image_free(src);
    }

    /* batch processing through the real program: two images and a missing one */
    {
        Image *a = sample_scene(30, 20), *b = sample_texture(24, 24), *ea = NULL, *eb = NULL;
        Image *got_a, *got_b, *copy_a;
        int rc, ok = 1;
        Session r;
        ScriptContext ctx;
        if (g_imgproc == NULL || !util_file_exists(g_imgproc)) {
            record("extension", "[ext] Batch processing of several images with one script", "-",
                   "program available", 0, "%s not found (build imgproc first)", g_imgproc ? g_imgproc : "imgproc");
            image_free(a);
            image_free(b);
            return;
        }
        util_mkdir(OUT "batch");
        pgm_save(a, OUT "batch_a.pgm", PGM_FORMAT_P2, err, sizeof err);
        pgm_save(b, OUT "batch_b.pgm", PGM_FORMAT_P2, err, sizeof err);
        remove(OUT "batch/batch_a_out.pgm");
        remove(OUT "batch/batch_b_out.pgm");
        remove(OUT "batch/batch_a_copy.pgm");
        write_text(OUT "batch_script.txt", "median 3\nnegative\nsave $OUT/$NAME_copy.pgm p5\n");
        rc = launch_app("--batch " OUT "batch_script.txt " OUT "batch " OUT "batch_a.pgm "
                        OUT "batch_b.pgm " OUT "batch_missing.pgm", NULL, OUT "batch_output.txt");
        {
            Image *t = filter_median(a, 3, err, sizeof err);
            ea = t ? intensity_negative(t, err, sizeof err) : NULL;
            image_free(t);
            t = filter_median(b, 3, err, sizeof err);
            eb = t ? intensity_negative(t, err, sizeof err) : NULL;
            image_free(t);
        }
        got_a = pgm_load(OUT "batch/batch_a_out.pgm", NULL, err, sizeof err);
        got_b = pgm_load(OUT "batch/batch_b_out.pgm", NULL, err, sizeof err);
        copy_a = pgm_load(OUT "batch/batch_a_copy.pgm", NULL, err, sizeof err);
        session_init(&r);
        script_context_init(&ctx);
        ctx.verbose = 0;
        ok = script_run_file(&r, OUT "batch/batch_a_history.txt", &ctx, err, sizeof err) &&
             image_equal(r.current, ea);
        session_free(&r);
        record("extension", "[ext] Batch processing of several images with one script",
               "--batch 'median 3, negative, save $OUT/$NAME_copy.pgm p5' on 2 images + 1 missing file",
               "exit code not 0 (one file failed); both results correct; $NAME/$OUT expanded; histories replay",
               rc != 0 && image_equal(got_a, ea) && image_equal(got_b, eb) && image_equal(copy_a, ea) && ok &&
               file_contains(OUT "batch_output.txt", "2 of 3 file(s) processed"),
               "exit=%d, a %s, b %s, copy %s, history replay %s", rc, image_equal(got_a, ea) ? "ok" : "wrong",
               image_equal(got_b, eb) ? "ok" : "wrong", copy_a ? "ok" : "missing", ok ? "ok" : "failed");
        image_free(got_a); image_free(got_b); image_free(copy_a);
        image_free(ea); image_free(eb); image_free(a); image_free(b);
    }
}

/* ------------------------------------------------------------------ */
/* Fixes from the code review: folders, extra data, overwrite, stats  */
/* after loading, readable history, CSV export, experiment statistics  */
/* ------------------------------------------------------------------ */

static void test_review_fixes(void)
{
    char err[ERR_LEN] = "", buf[128];
    Image *img;

    /* output folders with several missing parents ("mkdir -p") */
    {
        FILE *f;
        int made = util_mkdir(OUT "deep/a/b/c");
        int again = util_mkdir(OUT "deep/a/b/c");
        int slash = util_mkdir(OUT "deep2/x/y/");
        int writable = 0;
        f = fopen(OUT "deep/a/b/c/probe.txt", "w");
        if (f != NULL) {
            writable = 1;
            fclose(f);
        }
        record("file I/O", "Output folders are created together with missing parents",
               "tests/out/deep/a/b/c (twice), tests/out/deep2/x/y/", "all succeed; file can be written inside",
               made && again && slash && writable, "created=%d again=%d trailing-slash=%d writable=%d",
               made, again, slash, writable);
    }

    /* P2 data that does not match the header */
    {
        static const int ex[4] = { 1, 2, 3, 4 };
        Image *ok;
        img = pgm_load(DATA "extra_pixels.pgm", NULL, err, sizeof err);
        snprintf(buf, sizeof buf, "%s", err);
        ok = pgm_load(DATA "trailing_comment.pgm", NULL, err, sizeof err);
        record("file I/O", "More pixel values than the header declares is rejected",
               "2x2 header with 7 values; 2x2 file ending in a comment",
               "first rejected ('first extra value 5'); second loads as 1,2,3,4",
               img == NULL && strstr(buf, "first extra value '5'") != NULL && pixels_match(ok, ex, 4),
               "%s | trailing comment %s", buf, ok ? "accepted" : err);
        image_free(img);
        image_free(ok);
    }

    /* menu: overwrite question, statistics after loading */
    if (g_imgproc == NULL || !util_file_exists(g_imgproc)) {
        record("end-to-end", "Menu asks before overwriting an existing file", "-", "program available", 0,
               "%s not found (build imgproc first)", g_imgproc ? g_imgproc : "imgproc");
        record("end-to-end", "Size and basic statistics are shown right after loading", "-",
               "program available", 0, "%s not found (build imgproc first)", g_imgproc ? g_imgproc : "imgproc");
    } else {
        Image *src = sample_scene(30, 20), *other = sample_edges(12, 8), *neg, *keep, *repl;
        int rc;
        pgm_save(src, OUT "ow_src.pgm", PGM_FORMAT_P2, err, sizeof err);
        pgm_save(other, OUT "ow_keep.pgm", PGM_FORMAT_P2, err, sizeof err);
        pgm_save(other, OUT "ow_replace.pgm", PGM_FORMAT_P2, err, sizeof err);
        write_text(OUT "menu_input_overwrite.txt",
                   "1\n" OUT "ow_src.pgm\n"              /* load (statistics are printed)  */
                   "5\n1\n"                              /* negative                       */
                   "2\n" OUT "ow_keep.pgm\nn\n"          /* existing file -> keep it       */
                   "2\n" OUT "ow_replace.pgm\ny\n1\n"    /* existing file -> replace it    */
                   "0\n");
        rc = launch_app("", OUT "menu_input_overwrite.txt", OUT "menu_output_overwrite.txt");
        neg = intensity_negative(src, err, sizeof err);
        keep = pgm_load(OUT "ow_keep.pgm", NULL, err, sizeof err);
        repl = pgm_load(OUT "ow_replace.pgm", NULL, err, sizeof err);
        record("end-to-end", "Menu asks before overwriting an existing file",
               "save onto an existing file and answer n, then onto another and answer y",
               "first file unchanged with a message; second file replaced by the result",
               rc == 0 && image_equal(keep, other) && image_equal(repl, neg) &&
               file_contains(OUT "menu_output_overwrite.txt", "Not written; the existing file was kept."),
               "exit=%d, kept file %s, replaced file %s", rc, image_equal(keep, other) ? "unchanged" : "CHANGED",
               image_equal(repl, neg) ? "replaced" : "not replaced");
        record("end-to-end", "Size and basic statistics are shown right after loading",
               "load in the menu", "'Dimensions and basic statistics' with min, max, mean and std. dev.",
               file_contains(OUT "menu_output_overwrite.txt", "Dimensions and basic statistics:") &&
               file_contains(OUT "menu_output_overwrite.txt", "size 30x20") &&
               file_contains(OUT "menu_output_overwrite.txt", "std.dev"),
               "statistics block %s", file_contains(OUT "menu_output_overwrite.txt",
                                                    "Dimensions and basic statistics:") ? "printed" : "missing");
        image_free(src); image_free(other); image_free(neg); image_free(keep); image_free(repl);
    }

    /* readable history in the style of the specification */
    {
        Session s;
        Session r;
        ScriptContext ctx;
        int replay;
        session_init(&s);
        session_set_image(&s, sample_scene(40, 30), "readable-test", err, sizeof err);
        apply_text(&s, "median 3");
        apply_text(&s, "contrast");
        apply_text(&s, "sobel");
        apply_text(&s, "threshold 60");
        history_export(&s.history, OUT "readable_history.txt", NULL, err, sizeof err);
        session_init(&r);
        script_context_init(&ctx);
        ctx.verbose = 0;
        /* the source "readable-test" is not a file: replay from the same image instead */
        session_set_image(&r, sample_scene(40, 30), "readable-test", err, sizeof err);
        replay = apply_text(&r, "median 3") && apply_text(&r, "contrast") && apply_text(&r, "sobel") &&
                 apply_text(&r, "threshold 60") && image_equal(r.current, s.current);
        record("history", "History export has a readable line like the specification's example",
               "median 3, contrast, sobel, threshold 60",
               "'Load image -> median filter, 3x3 -> contrast stretching -> Sobel ... -> threshold 60'",
               file_contains(OUT "readable_history.txt", "Load image -> median filter, 3x3 -> contrast stretching -> Sobel") &&
               file_contains(OUT "readable_history.txt", "-> threshold 60") &&
               file_contains(OUT "readable_history.txt", "\nmedian 3") && replay,
               "readable line %s, commands %s",
               file_contains(OUT "readable_history.txt", "median filter, 3x3") ? "present" : "missing",
               replay ? "replay to the same image" : "do not replay");
        session_free(&s);
        session_free(&r);
    }

    /* histogram CSV export (required by the specification) */
    {
        static const int v[4] = { 0, 0, 128, 255 };
        Image *m = make_image(2, 2, 255, v);
        Histogram h;
        double lh[256];
        int ok1, ok2, rows = 0;
        FILE *f;
        char line[128];
        histogram_compute(m, &h);
        ok1 = histogram_save_csv(h.counts, OUT "hist.csv", "test histogram", err, sizeof err);
        f = fopen(OUT "hist.csv", "r");
        while (f != NULL && fgets(line, sizeof line, f) != NULL) {
            if (line[0] >= '0' && line[0] <= '9') rows++;
        }
        if (f != NULL) fclose(f);
        memset(lh, 0, sizeof lh);
        lh[180] = 1.0;
        ok2 = normhist_save_csv(lh, OUT "lbp_hist.csv", "LBP", err, sizeof err);
        record("file I/O", "Histogram and LBP histogram CSV export",
               "[0 0 128 255]; LBP histogram with all weight in bin 180",
               "header + 256 rows; 0: 2 / 0.5 / 0.5; 128: 1 / 0.25 / 0.75; 255: cumulative 1; LBP 180: 1.0",
               ok1 && ok2 && rows == 256 &&
               file_contains(OUT "hist.csv", "bin,count,normalized,cumulative") &&
               file_contains(OUT "hist.csv", "\n0,2,0.50000000,0.50000000") &&
               file_contains(OUT "hist.csv", "\n128,1,0.25000000,0.75000000") &&
               file_contains(OUT "hist.csv", "\n255,1,0.25000000,1.00000000") &&
               file_contains(OUT "lbp_hist.csv", "\n180,1.00000000"),
               "saved=%d/%d, %d data rows", ok1, ok2, rows);
        image_free(m);
    }

    /* statistics used for the hypothesis verdicts, checked by hand */
    {
        static const double v[8] = { 2, 4, 4, 4, 5, 5, 7, 9 };
        static const double w[3] = { 1, -1, 3 };
        Stat a = stats_describe(v, 8, 0), b = stats_describe(w, 3, 1);
        record("stats", "Mean and sample standard deviation (hand-calculated)",
               "{2,4,4,4,5,5,7,9}; {1,-1,3} with negatives = not available",
               "mean 5, sd sqrt(32/7) = 2.13809; second: n 2, mean 2",
               a.n == 8 && fabs(a.mean - 5.0) < 1e-12 && fabs(a.sd - sqrt(32.0 / 7.0)) < 1e-12 &&
               b.n == 2 && fabs(b.mean - 2.0) < 1e-12,
               "mean %.5f sd %.5f; n %d mean %.3f", a.mean, a.sd, b.n, b.mean);
    }
    {
        static const double v[4] = { 1, 2, 3, 4 };
        Stat s = stats_describe(v, 4, 0);
        double lo, hi;
        stats_ci95(s, &lo, &hi);
        /* 2.5 -+ 3.182 * 1.29099 / 2 = 2.5 -+ 2.05397 */
        record("stats", "95% confidence interval and hypothesis verdicts",
               "{1,2,3,4}; t table; verdicts for intervals [0.45,4.55], [-1,2], [-3,-1]",
               "t(1)=12.706 t(9)=2.262 t(100)=1.96; CI [0.44603, 4.55397]; supported / contradicted / "
               "inconclusive / no prediction",
               fabs(stats_t_critical95(1) - 12.706) < 1e-9 && fabs(stats_t_critical95(9) - 2.262) < 1e-9 &&
               fabs(stats_t_critical95(100) - 1.96) < 1e-9 && fabs(lo - 0.44603) < 1e-4 &&
               fabs(hi - 4.55397) < 1e-4 &&
               strcmp(stats_verdict(4, lo, hi, 1), "supported") == 0 &&
               strcmp(stats_verdict(4, lo, hi, -1), "contradicted") == 0 &&
               strcmp(stats_verdict(4, -1.0, 2.0, 1), "inconclusive") == 0 &&
               strcmp(stats_verdict(4, -3.0, -1.0, -1), "supported") == 0 &&
               strcmp(stats_verdict(4, lo, hi, 0), "no prediction (A > B)") == 0 &&
               strcmp(stats_verdict(0, 0.0, 0.0, 1), "no data") == 0,
               "CI [%.5f, %.5f], verdict(+1) = %s", lo, hi, stats_verdict(4, lo, hi, 1));
    }
}

/* ------------------------------------------------------------------ */
/* Extras beyond the specification, each checked by hand              */
/* ------------------------------------------------------------------ */

static void test_extras(void)
{
    char err[ERR_LEN] = "", buf[128];

    {   /* gamma: 255 * (64/255)^2 = 16.06 -> 16; 255 * (64/255)^0.5 = 127.75 -> 128 */
        static const int v[3] = { 0, 64, 255 };
        static const int e2[3] = { 0, 16, 255 }, e05[3] = { 0, 128, 255 };
        Image *m = make_image(3, 1, 255, v);
        Image *g2 = intensity_gamma(m, 2.0, err, sizeof err), *g05 = intensity_gamma(m, 0.5, err, sizeof err);
        Image *bad = intensity_gamma(m, 0.0, err, sizeof err);
        record("extra", "[ext] Gamma correction, hand-calculated", "[0 64 255], gamma 2 and 0.5; gamma 0",
               "0,16,255 and 0,128,255; gamma 0 rejected",
               pixels_match(g2, e2, 3) && pixels_match(g05, e05, 3) && bad == NULL,
               "gamma 2: %d, gamma 0.5: %d", g2 ? g2->pixels[1] : -1, g05 ? g05->pixels[1] : -1);
        image_free(g2); image_free(g05); image_free(bad); image_free(m);
    }
    {   /* normalise maxval 15 to 0..255 */
        static const int v[3] = { 0, 5, 15 }, ex[3] = { 0, 85, 255 };
        Image *m = make_image(3, 1, 15, v), *n = intensity_normalize(m, err, sizeof err);
        record("extra", "[ext] Normalisation of a maxval-15 image to 0..255", "[0 5 15], maxval 15",
               "0,85,255 with maxval 255", pixels_match(n, ex, 3) && n->maxval == 255,
               "maxval %d", n ? n->maxval : -1);
        image_free(n); image_free(m);
    }
    {   /* dilation spreads an impulse to 3x3, erosion of that gives the impulse back */
        Image *imp = make_constant(5, 5, 0), *d, *e, *e0;
        int x, y, block = 1;
        IMG_AT(imp, 2, 2) = 90;
        d = filter_max(imp, 3, err, sizeof err);
        e = d ? filter_min(d, 3, err, sizeof err) : NULL;
        e0 = filter_min(imp, 3, err, sizeof err);
        for (y = 0; y < 5 && d; y++) {
            for (x = 0; x < 5; x++) {
                int inside = x >= 1 && x <= 3 && y >= 1 && y <= 3;
                if (IMG_AT(d, x, y) != (inside ? 90 : 0)) block = 0;
            }
        }
        record("extra", "[ext] Dilation and erosion (3x3)", "5x5 zeros with centre 90",
               "dilation: 3x3 block of 90; erosion of that: the single impulse; erosion of the impulse: all 0",
               d && block && image_equal(e, imp) && e0 && IMG_AT(e0, 2, 2) == 0,
               "block=%d closing=%d", block, image_equal(e, imp));
        image_free(d); image_free(e); image_free(e0); image_free(imp);
    }
    {   /* unsharp masking overshoots on both sides of an edge:
           blur(x=3) = 0.274*50 + 0.452*50 + 0.274*150 = 77.4 -> 77, out = 50 + (50-77) = 23
           blur(x=4) = 0.274*50 + 0.452*150 + 0.274*150 = 122.6 -> 123, out = 150 + 27 = 177 */
        Image *m = image_create(8, 3, 255), *u, *k = make_constant(6, 6, 90), *uk;
        int x, y;
        for (y = 0; y < 3; y++) for (x = 0; x < 8; x++) IMG_AT(m, x, y) = (unsigned char)(x < 4 ? 50 : 150);
        u = filter_unsharp(m, 3, 1.0, 1.0, err, sizeof err);
        uk = filter_unsharp(k, 3, 1.0, 1.0, err, sizeof err);
        record("extra", "[ext] Unsharp masking, hand-calculated", "8x3 step 50|150, K=3, sigma 1, amount 1",
               "x=3: 23, x=4: 177, far pixels unchanged; constant image unchanged",
               u && IMG_AT(u, 3, 1) == 23 && IMG_AT(u, 4, 1) == 177 && IMG_AT(u, 0, 1) == 50 &&
               IMG_AT(u, 7, 1) == 150 && image_equal(uk, k),
               "x=3: %d, x=4: %d", u ? IMG_AT(u, 3, 1) : -1, u ? IMG_AT(u, 4, 1) : -1);
        image_free(u); image_free(uk); image_free(m); image_free(k);
    }
    {   /* Gaussian noise: zero-mean, requested spread, reproducible, clean image untouched */
        Image *c = make_constant(64, 64, 128), *copy = image_clone(c);
        Image *n1 = noise_gaussian(c, 20.0, 5, err, sizeof err), *n2 = noise_gaussian(c, 20.0, 5, err, sizeof err);
        Image *n0 = noise_gaussian(c, 0.0, 5, err, sizeof err);
        double diff[64 * 64];
        Stat st;
        size_t i;
        for (i = 0; i < 64 * 64 && n1; i++) diff[i] = (double)n1->pixels[i] - 128.0;
        st = stats_describe(diff, 64 * 64, 0);
        record("extra", "[ext] Gaussian noise", "64x64 constant 128, sigma 20, seed 5 (twice); sigma 0",
               "mean difference ~0 (|m| < 1.5), sd ~20 (18.5..21.5), same seed same noise, sigma 0 = no change",
               n1 && fabs(st.mean) < 1.5 && st.sd > 18.5 && st.sd < 21.5 && image_equal(n1, n2) &&
               image_equal(n0, c) && image_equal(c, copy),
               "mean %.3f, sd %.3f", st.mean, st.sd);
        image_free(n1); image_free(n2); image_free(n0); image_free(c); image_free(copy);
    }
    {   /* SSIM of two constant images: ((2*100*110 + C1) / (100^2 + 110^2 + C1)), C1 = (0.01*255)^2 */
        Image *a = make_constant(16, 16, 100), *b = make_constant(16, 16, 110);
        double c1 = (0.01 * 255) * (0.01 * 255), expect = (22000.0 + c1) / (22100.0 + c1);
        double got = metrics_ssim(a, b);
        record("extra", "[ext] SSIM, hand-calculated", "16x16 constant 100 vs constant 110",
               "(22000 + 6.5025) / (22100 + 6.5025) = 0.9954764", fabs(got - expect) < 1e-9,
               "SSIM %.7f", got);
        image_free(a); image_free(b);
    }
    {   /* BMP layout: header fields, palette, bottom-up rows padded to 4 bytes */
        static const int v[6] = { 10, 20, 30, 40, 50, 60 };
        Image *m = make_image(3, 2, 255, v);
        unsigned char b[1100];
        size_t got = 0;
        FILE *f;
        int ok;
        ok = bmp_save(m, OUT "layout.bmp", err, sizeof err);
        f = fopen(OUT "layout.bmp", "rb");
        if (f != NULL) {
            got = fread(b, 1, sizeof b, f);
            fclose(f);
        }
#define U32(o) ((unsigned long)b[o] | ((unsigned long)b[(o) + 1] << 8) | ((unsigned long)b[(o) + 2] << 16) | \
                ((unsigned long)b[(o) + 3] << 24))
        record("extra", "[ext] BMP export file layout", "3x2 [10 20 30; 40 50 60]",
               "BM, size 1086, offset 1078, 3x2, 8 bits; rows stored bottom-up and padded: 40 50 60 0 10 20 30 0",
               ok && got == 1086 && b[0] == 'B' && b[1] == 'M' && U32(2) == 1086 && U32(10) == 1078 &&
               U32(18) == 3 && U32(22) == 2 && b[28] == 8 && b[54 + 40] == 10 &&
               b[1078] == 40 && b[1080] == 60 && b[1081] == 0 && b[1082] == 10 && b[1084] == 30,
               "%lu bytes, first stored row %d %d %d", (unsigned long)got, got > 1080 ? b[1078] : -1,
               got > 1080 ? b[1079] : -1, got > 1080 ? b[1080] : -1);
#undef U32
        image_free(m);
    }
    {   /* LBP distances and the uniform (riu2) LBP image */
        double a[256], b[256];
        static const int flat[9] = { 50, 50, 50, 50, 50, 50, 50, 50, 50 };
        Image *hand = pgm_load(DATA "hand_lbp_3x3.pgm", NULL, err, sizeof err);
        Image *f = make_image(3, 3, 255, flat);
        Image *u1 = hand ? lbp_image(hand, LBP_UNIFORM, err, sizeof err) : NULL;
        Image *u2 = lbp_image(f, LBP_UNIFORM, err, sizeof err);
        memset(a, 0, sizeof a);
        memset(b, 0, sizeof b);
        a[0] = 1.0;
        b[1] = 1.0;
        record("extra", "[ext] LBP chi-square / intersection distances and uniform LBP image",
               "histograms all in bin 0 vs bin 1; hand 3x3 (code 180) and flat 3x3 (code 255)",
               "L1 2, chi-square 2, 1-intersection 1, self 0; uniform: 180 -> 9 (shown 252), 255 -> 8 (224)",
               lbp_distance(a, b, LBP_DIST_L1) == 2.0 && lbp_distance(a, b, LBP_DIST_CHI2) == 2.0 &&
               lbp_distance(a, b, LBP_DIST_INTERSECTION) == 1.0 && lbp_distance(a, a, LBP_DIST_CHI2) == 0.0 &&
               u1 && IMG_AT(u1, 1, 1) == 252 && u2 && IMG_AT(u2, 1, 1) == 224,
               "chi2 %.3f, uniform codes %d and %d", lbp_distance(a, b, LBP_DIST_CHI2),
               u1 ? IMG_AT(u1, 1, 1) : -1, u2 ? IMG_AT(u2, 1, 1) : -1);
        image_free(hand); image_free(f); image_free(u1); image_free(u2);
    }
    {   /* absolute difference and percentile contrast stretch */
        static const int a[2] = { 10, 200 }, b[2] = { 20, 100 }, e1[2] = { 10, 100 }, e2[2] = { 20, 200 };
        Image *ia = make_image(2, 1, 255, a), *ib = make_image(2, 1, 255, b), *small = make_constant(1, 1, 0);
        Image *d1 = intensity_abs_diff(ia, ib, 1, err, sizeof err), *d2 = intensity_abs_diff(ia, ib, 2, err, sizeof err);
        Image *dbad = intensity_abs_diff(ia, small, 1, err, sizeof err);
        Image *ramp = image_create(10, 10, 255), *cs;
        int i;
        for (i = 0; i < 100; i++) ramp->pixels[i] = (unsigned char)i;
        cs = intensity_contrast_stretch(ramp, 10.0, 90.0, err, sizeof err);   /* lo = 9, hi = 89 */
        record("extra", "[ext] Difference image and percentile contrast stretch",
               "|[10 200] - [20 100]| x1 and x2; values 0..99 stretched between the 10% and 90% percentiles",
               "10,100 and 20,200; size mismatch rejected; 0->0, 9->0, 49->128, 89->255, 99->255",
               pixels_match(d1, e1, 2) && pixels_match(d2, e2, 2) && dbad == NULL && cs &&
               cs->pixels[0] == 0 && cs->pixels[9] == 0 && cs->pixels[49] == 128 && cs->pixels[89] == 255 &&
               cs->pixels[99] == 255,
               "49 -> %d, 89 -> %d", cs ? cs->pixels[49] : -1, cs ? cs->pixels[89] : -1);
        image_free(d1); image_free(d2); image_free(dbad); image_free(ia); image_free(ib);
        image_free(small); image_free(ramp); image_free(cs);
    }
    {   /* arbitrary rotation: canvas size */
        Image *m = sample_scene(10, 10);
        Image *r1 = transform_rotate_any(m, 45.0, 1, 0, err, sizeof err);
        Image *r0 = transform_rotate_any(m, 45.0, 0, 0, err, sizeof err);
        snprintf(buf, sizeof buf, "%dx%d and %dx%d", r1 ? r1->width : 0, r1 ? r1->height : 0,
                 r0 ? r0->width : 0, r0 ? r0->height : 0);
        record("extra", "[ext] Rotation by 45 degrees: canvas size", "10x10, expand 1 and expand 0",
               "ceil(10 cos45 + 10 sin45) = 15 -> 15x15; without expanding 10x10",
               r1 && r1->width == 15 && r1->height == 15 && r0 && r0->width == 10 && r0->height == 10, "%s", buf);
        image_free(r1); image_free(r0); image_free(m);
    }
}

/* ------------------------------------------------------------------ */
/* Reduction policy for sizes that are not divisible ("reduce D reject") */
/* ------------------------------------------------------------------ */

static void test_reduce_policy(void)
{
    char err[ERR_LEN] = "", e53[ERR_LEN] = "", buf[128];
    {   /* the library function: same result when divisible, error otherwise */
        int v[16], i;
        static const int expect[4] = { 3, 5, 11, 13 };
        Image *m, *odd = sample_smooth(5, 3), *ok, *rej, *dis, *rej_w;
        Image *w6 = sample_smooth(6, 3);   /* width divisible by 2, height not */
        for (i = 0; i < 16; i++) v[i] = i;
        m = make_image(4, 4, 255, v);
        ok = transform_reduce(m, 2, REDUCE_REJECT, err, sizeof err);
        rej = transform_reduce(odd, 2, REDUCE_REJECT, e53, sizeof e53);
        dis = transform_reduce(odd, 2, REDUCE_DISCARD, err, sizeof err);
        rej_w = transform_reduce(w6, 2, REDUCE_REJECT, err, sizeof err);
        format_pixels(ok, buf, sizeof buf);
        record("geometry", "Reduce with policy 'reject' (hand computed)",
               "4x4 values 0..15 by 2; 5x3 by 2; 6x3 by 2 (only the height is not divisible)",
               "4x4: 3,5,11,13 as with discard; 5x3 and 6x3 rejected; default still gives 2x1",
               pixels_match(ok, expect, 4) && rej == NULL && strstr(e53, "not divisible") != NULL &&
               rej_w == NULL && dis != NULL && dis->width == 2 && dis->height == 1,
               "4x4: %s; 5x3: %s; 6x3 %s", buf, rej == NULL ? e53 : "accepted",
               rej_w == NULL ? "rejected" : "accepted");
        image_free(ok); image_free(rej); image_free(dis); image_free(rej_w);
        image_free(m); image_free(odd); image_free(w6);
    }
    {   /* the command language, the history and the session's failure rule */
        Op op;
        Session s;
        char text[64] = "", desc[128] = "", e1[ERR_LEN] = "";
        int parsed, bad, failed_kept, applied;
        Image *before;
        parsed = op_parse_line("reduce 2 REJECT", &op, err, sizeof err);
        if (parsed) {
            op_format(&op, text, sizeof text);
            op_describe(&op, desc, sizeof desc);
        }
        bad = !op_parse_line("reduce 2 sometimes", &op, e1, sizeof e1);
        session_init(&s);
        session_set_image(&s, sample_smooth(5, 3), "5x3", err, sizeof err);
        before = image_clone(s.current);
        failed_kept = !apply_text(&s, "reduce 2 reject") && image_equal(s.current, before) &&
                      s.history.pipeline.count == 0 && s.undo_count == 0;
        applied = apply_text(&s, "reduce 2") && s.current->width == 2 && s.current->height == 1 &&
                  apply_text(&s, "enlarge 2") && apply_text(&s, "reduce 2 reject") &&
                  s.history.pipeline.count == 3 &&
                  strcmp(s.history.pipeline.items[2], "reduce 2 reject") == 0;
        record("geometry", "'reduce D reject' in scripts and the history",
               "parse 'reduce 2 REJECT' and 'reduce 2 sometimes'; on 5x3: reduce 2 reject, "
               "reduce 2, enlarge 2, reduce 2 reject",
               "canonical 'reduce 2 reject'; bad policy rejected; failure keeps the image; "
               "4x2 accepted",
               parsed && strcmp(text, "reduce 2 reject") == 0 && strstr(desc, "divisible") != NULL &&
               bad && strstr(e1, "discard") != NULL && failed_kept && applied,
               "'%s' = %s; bad: %s; failure kept image: %s; then %s", text, desc, e1,
               failed_kept ? "yes" : "no", applied ? "applied" : "not applied");
        image_free(before);
        session_free(&s);
    }
}

/* ------------------------------------------------------------------ */
/* Graphical interface: the operation form (portable part of gui.c)     */
/* ------------------------------------------------------------------ */

static void test_gui_form(void)
{
    char err[ERR_LEN] = "", buf[160] = "";
    {   /* every operation: one box per parameter, and its example values work */
        char labels[GUI_MAX_PARAMS][GUI_LABEL_LEN], rot[GUI_MAX_PARAMS][GUI_LABEL_LEN];
        Image *src = sample_scene(96, 80);
        int i, wrong_count = 0, wrong_default = 0, nrot;
        for (i = 0; i < OP_COUNT; i++) {
            const OpInfo *info = op_info((OpType)i);
            char defaults[64], *tok[GUI_MAX_PARAMS + 1], text[128], want[128];
            const char *texts[GUI_MAX_PARAMS + 1];
            int n = gui_param_labels((OpType)i, labels, GUI_MAX_PARAMS), k, ntok;
            Op op;
            Image *out = NULL;
            if (n != info->max_params || n > GUI_MAX_PARAMS) {
                wrong_count++;
            }
            snprintf(defaults, sizeof defaults, "%s", gui_default_params((OpType)i));
            snprintf(want, sizeof want, "%s%s%s", info->name, defaults[0] ? " " : "", defaults);
            ntok = util_tokenize(defaults, tok, GUI_MAX_PARAMS + 1);
            for (k = 0; k < ntok; k++) texts[k] = tok[k];
            if (gui_build_op((OpType)i, texts, ntok, &op, err, sizeof err)) {
                op_format(&op, text, sizeof text);
                out = op_apply(src, &op, err, sizeof err);
                if (out == NULL || strcmp(text, want) != 0) wrong_default++;
            } else {
                wrong_default++;
            }
            if (out == NULL && strlen(buf) + strlen(info->name) + 2 < sizeof buf) {
                strcat(buf, info->name);
                strcat(buf, " ");
            }
            image_free(out);
        }
        nrot = gui_param_labels(OP_ROTATE_ANY, rot, GUI_MAX_PARAMS);
        gui_param_labels(OP_CONTRAST, labels, GUI_MAX_PARAMS);
        record("gui", "GUI form: parameter boxes and example values of every operation",
               "all 28 operations; usages 'DEG [EXPAND 0|1] [FILL]' and '[LOW% HIGH%]'; examples on 96x80",
               "boxes = max parameters; DEG / EXPAND 0|1 / FILL; LOW% / HIGH%; every example applies",
               wrong_count == 0 && wrong_default == 0 && nrot == 3 && strcmp(rot[0], "DEG") == 0 &&
               strcmp(rot[1], "EXPAND 0|1") == 0 && strcmp(rot[2], "FILL") == 0 &&
               strcmp(labels[0], "LOW%") == 0 && strcmp(labels[1], "HIGH%") == 0,
               "%d box-count errors, %d example errors %s; rotate_any: %s / %s / %s", wrong_count,
               wrong_default, buf, nrot > 0 ? rot[0] : "-", nrot > 1 ? rot[1] : "-", nrot > 2 ? rot[2] : "-");
        image_free(src);
    }
    {   /* the boxes become exactly the Op a script line gives */
        static const char *const med[1] = { " 5 " }, *const none[2] = { "", "" }, *const gap[2] = { "", "98" };
        static const char *const crop[4] = { "1", "2", "", "" }, *const bad[1] = { "abc" };
        static const char *const red[2] = { "2", "reject" };
        Op a, b;
        char e_gap[ERR_LEN] = "", e_crop[ERR_LEN] = "", e_bad[ERR_LEN] = "", red_text[64] = "";
        int same, empty_ok, gap_err, crop_err, bad_err, red_ok, platform;
        same = gui_build_op(OP_MEDIAN, med, 1, &a, err, sizeof err) && op_parse_line("median 5", &b, err, sizeof err) &&
               a.type == b.type && a.nparams == b.nparams && a.p[0] == b.p[0];
        empty_ok = gui_build_op(OP_CONTRAST, none, 2, &a, err, sizeof err) && a.nparams == 0;
        gap_err = !gui_build_op(OP_CONTRAST, gap, 2, &a, e_gap, sizeof e_gap) &&
                  strstr(e_gap, "parameter 1 (LOW%) is empty") != NULL;
        crop_err = !gui_build_op(OP_CROP, crop, 4, &a, e_crop, sizeof e_crop) &&
                   strstr(e_crop, "usage: crop X Y W H") != NULL;
        bad_err = !gui_build_op(OP_MEDIAN, bad, 1, &a, e_bad, sizeof e_bad) && strstr(e_bad, "integer") != NULL;
        red_ok = gui_build_op(OP_REDUCE, red, 2, &a, err, sizeof err);
        if (red_ok) op_format(&a, red_text, sizeof red_text);
#ifdef _WIN32
        platform = gui_available() == 1;
#else
        platform = gui_available() == 0 && gui_run(NULL) == 2;   /* no window outside Windows */
#endif
        record("gui", "GUI form: boxes give the same operation as a script line",
               "median ' 5 '; contrast with both boxes empty; contrast '' '98'; crop 1 2 '' ''; median abc; "
               "reduce 2 reject",
               "= 'median 5'; no parameters; gap reported; usage shown; integer error; 'reduce 2 reject'",
               same && empty_ok && gap_err && crop_err && bad_err && strcmp(red_text, "reduce 2 reject") == 0 && platform,
               "gap: %s | crop: %s | abc: %s | %s | GUI on this platform: %s", e_gap, e_crop, e_bad, red_text,
               gui_available() ? "yes" : "no");
    }
}

/* ------------------------------------------------------------------ */

static void test_regressions(void)
{
    char err[ERR_LEN] = "", line[128];
    Session s, replay;
    ScriptContext ctx;
    Op a, b;
    QualityMetrics qm = {0};
    Image *src, *dst;
    int ok;
    session_init(&s);
    session_init(&replay);
    script_context_init(&ctx);
    ctx.verbose = 0;
    write_text(OUT "replay #1.pgm", "P2\n# new input\n4\t 2\n15\n0 1 3 5\n8 9 11 15\n");
    ok = session_load(&s, OUT "replay #1.pgm", err, sizeof err) &&
         op_parse_line("canny 1.4 10 10.000000001", &a, err, sizeof err) &&
         session_apply(&s, &a, err, sizeof err) &&
         history_export(&s.history, OUT "near.txt", NULL, err, sizeof err) &&
         script_run_file(&replay, OUT "near.txt", &ctx, err, sizeof err) &&
         op_parse_line(sl_last(&replay.history.pipeline), &b, err, sizeof err) &&
         a.p[2] == b.p[2] && image_equal(s.current, replay.current);
    record("regression", "Close Canny thresholds survive export and replay", "P2 maxval 15, # in path, 10 and 10.000000001",
           "same parameters and pixels", ok, "identical=%d %s", ok, err);
    session_free(&replay);
    ok = session_undo(&s, NULL, 0, err, sizeof err) && op_parse_line("normalize", &a, err, sizeof err) &&
         session_apply(&s, &a, err, sizeof err) && metrics_compare(s.original, s.current, &qm, err, sizeof err);
    dst = ok ? intensity_abs_diff(s.original, s.current, 1, err, sizeof err) : NULL;
    record("regression", "Mixed ranges use a common intensity scale", "maxval 15 vs normalized copy",
           "MSE=MAE=0, perfect, SSIM=1, black diff",
           ok && dst && qm.perfect && qm.mae == 0 && qm.ssim == 1 && dst->pixels[7] == 0,
           "MSE %.2f MAE %.2f SSIM %.3f", qm.mse, qm.mae, qm.ssim);
    image_free(dst);
    session_free(&s);
    src = sample_texture(24, 20);
    ok = op_parse_line("saltpepper 5% 20261128", &a, err, sizeof err);
    op_format(&a, line, sizeof line);
    dst = ok ? op_apply(src, &a, err, sizeof err) : NULL;
    {
        Image *ref = noise_salt_pepper(src, 0.05, 20261128ULL, err, sizeof err);
        ok = ok && image_equal(dst, ref) && op_parse_line(line, &b, err, sizeof err) &&
             b.p[1] == 20261128 && !op_parse_line("gnoise 2 2147483648", &b, err, sizeof err);
        record("regression", "Experiment seeds can be entered and replayed", "5%, seed 20261128 and overflow",
               "exact noise and seed, overflow rejected", ok, "%s checks=%d", line, ok);
        image_free(ref);
    }
    image_free(dst);
    ok = op_parse_line("contrast 2% 98%", &a, err, sizeof err) && a.p[0] == 2 && a.p[1] == 98 &&
         !op_parse_line("gamma 30%", &b, err, sizeof err);
    record("regression", "Parameter-specific percentage units", "contrast 2% 98%, gamma 30%",
           "2 and 98, gamma rejected", ok, "%.2f %.2f checks=%d", a.p[0], a.p[1], ok);
    dst = filter_gaussian(src, 3, 1e-200, err, sizeof err);
    record("regression", "Tiny positive sigma is a unit impulse", "3x3 sigma 1e-200",
           "unchanged", image_equal(src, dst), "equal=%d", image_equal(src, dst));
    image_free(dst);
    image_free(src);
}

static void test_analysis(void)
{
    char err[ERR_LEN] = "";
    Image *img = sample_texture(31, 17), *rot, *a, *b;
    int i, k, cases = 0, ok = 1;
    FilterLab lab;
    EdgeLab edges;
    TextureLab tex;
    Session s, replay;
    ScriptContext ctx;
    Op ops[2];
    const int pixels[] = {1,2,3,4,255,6,7,8,9};
    Image *small = make_image(3,3,255,pixels);
    for (i = 0; i < 3; i++) {
        Image *src = i == 0 ? img : i == 1 ? small : make_constant(1,1,82);
        for (k = 3; k <= FILTER_MAX_K; k += 2) {
            a = filter_median(src,k,err,sizeof err);
            b = filter_median_fast(src,k,err,sizeof err);
            if (image_equal(a,b)) cases++;
            image_free(a);
            image_free(b);
        }
        if (i == 2) image_free(src);
    }
    record("lab","Sliding histogram equals sorting", "31x17, 3x3, 1x1, odd K=3..15",
           "21 identical image pairs", cases==21, "%d identical",cases);
    a = filter_median_adaptive(small,7,err,sizeof err);
    small->pixels[4] = 8;
    b = filter_median_adaptive(small,7,err,sizeof err);
    record("lab","Adaptive median replaces impulses and keeps valid centre",
           "[1 2 3 / 4 X 6 / 7 8 9], X=255 then 8", "centre=6 then 8",
           a && b && a->pixels[4]==6 && b->pixels[4]==8, "%d then %d", a?a->pixels[4]:-1,b?b->pixels[4]:-1);
    image_free(a); image_free(b); image_free(small);
    small = make_constant(5,5,80);
    for (i=0; i<5; i++) small->pixels[6+i%3+(i/3)*5] = 0;
    small->pixels[24] = 255;
    a = filter_median_adaptive(small,3,err,sizeof err);
    b = filter_median_adaptive(small,5,err,sizeof err);
    record("lab","Adaptive window expands if the median is an extreme", "5 black samples in central 3x3, background 80",
           "median 0 at limit 3, 80 at limit 5", a && b && a->pixels[12]==0 && b->pixels[12]==80,
           "%d then %d", a?a->pixels[12]:-1,b?b->pixels[12]:-1);
    image_free(a); image_free(b); image_free(small);
    a = filter_median_adaptive(img,4,err,sizeof err);
    b = filter_median_fast(img,17,err,sizeof err);
    record("lab","Invalid median sizes", "amedian 4, median_fast 17", "both rejected",!a && !b,
           "rejected=%d %d",!a,!b);
    image_free(a); image_free(b);
    ok = lab_filters(&lab,img,20,20261128,err,sizeof err);
    a = noise_salt_pepper(img,0.2,20261128,err,sizeof err);
    ok = ok && image_equal(lab.noisy,a);
    for (i=0; ok && i<LAB_FILTERS; i++) {
        b = op_apply(a,&lab.filter[i],err,sizeof err);
        ok = image_equal(b,lab.output[i]) && metrics_mse(img,b)==lab.quality[i].mse;
        image_free(b);
    }
    record("lab","All results share the same noisy input","20% seed 20261128","six exact images and MSEs",ok,
           "matched=%d",i);
    image_free(a);
    ok = ok && lab_csv(&lab,OUT "study.csv",err,sizeof err) &&
         file_contains(OUT "study.csv","amedian 7") && file_contains(OUT "study.csv","median_fast 5") &&
         !lab_csv(&lab,OUT "study.csv/impossible",err,sizeof err);
    record("lab","CSV comparison handles write errors","valid file then impossible path",
           "contains both new filters, error returned",ok,"checks=%d",ok);
    session_init(&s);
    session_init(&replay);
    script_context_init(&ctx);
    ctx.verbose = 0;
    ops[0] = lab.noise; ops[1] = lab.filter[4];
    ok = ok && pgm_save(img,OUT "preview.pgm",PGM_FORMAT_P2,err,sizeof err) &&
         session_load(&s,OUT "preview.pgm",err,sizeof err) &&
         session_append(&s,ops,2,err,sizeof err) && s.undo_count==1 && s.history.pipeline.count==2 &&
         image_equal(lab.output[4],s.current) && session_undo(&s,NULL,0,err,sizeof err) && image_equal(s.current,img) &&
         session_redo(&s,NULL,0,err,sizeof err) && image_equal(s.current,lab.output[4]);
    record("lab","Lab Apply is a single undo action","noise + amedian 7, undo, redo",
           "two replay lines, identical preview",ok,"checks=%d",ok);
    lab_filters_free(&lab);
#define RUN_LINE(str) command_execute(&s,str,&ctx,err,sizeof err)
    ok = ok && RUN_LINE("step 2 edit median_fast 5") && RUN_LINE("step 2 up") &&
         RUN_LINE("step 1 down") && RUN_LINE("step 2 toggle") &&
         history_export(&s.history,OUT "edited.txt",NULL,err,sizeof err) &&
         script_run_file(&replay,OUT "edited.txt",&ctx,err,sizeof err) && image_equal(s.current,replay.current) &&
         RUN_LINE("step 2 toggle") && RUN_LINE("step 1 delete") && s.history.pipeline.count==1;
    a = filter_median(img,5,err,sizeof err);
    if (ok) {
        /* A future command at the buffer limit must survive a toggle, or fail atomically. */
        char long_step[155];
        int saved_undo = s.undo_count;
        memset(long_step, ' ', sizeof long_step);
        memcpy(long_step, "negative", 8);
        long_step[154] = '\0';
        ok = sl_push(&s.history.pipeline, long_step) && !RUN_LINE("step 2 toggle") &&
             s.undo_count == saved_undo && s.history.pipeline.count == 2 &&
             !strcmp(sl_last(&s.history.pipeline), long_step) && sl_pop(&s.history.pipeline);
        long_step[153] = '\0';
        ok = ok && sl_push(&s.history.pipeline, long_step) && RUN_LINE("step 2 toggle") &&
             strlen(sl_last(&s.history.pipeline)) == 159 &&
             !strcmp(sl_last(&s.history.pipeline) + 6, long_step) && RUN_LINE("step 2 delete");
    }
    record("lab","Pipeline changes and disabled step export", "edit, move, toggle, delete, 153/154-byte steps",
           "exact replay, reject truncation",ok && image_equal(a,s.current), "checks=%d equal=%d",ok,image_equal(a,s.current));
    image_free(a);
    ok = ok && RUN_LINE("crop 10 0 20 10") && RUN_LINE("negative") && RUN_LINE("undo");
    a = image_clone(s.current);
    i = s.undo_count;
    ok = ok && !RUN_LINE("step 1 edit reduce 3") && !RUN_LINE("step 1 up") &&
         !RUN_LINE("step 0 delete") && !RUN_LINE("step 2 edit") &&
         image_equal(a,s.current) && i==s.undo_count && s.redo_count==1 && RUN_LINE("redo");
    record("lab","Invalid downstream crop rolls back edit","replace filter by reduction before crop",
           "current, undo and redo intact",ok,"checks=%d",ok);
    image_free(a);
    ok = 1;
    for (i=0; i<40; i++) if (!RUN_LINE("negative")) ok=0;
    for (i=0; i<UNDO_LEVELS; i++) if (!RUN_LINE("undo")) ok=0;
    for (i=0; i<UNDO_LEVELS; i++) if (!RUN_LINE("redo")) ok=0;
    record("lab","Full history ownership transfer","40 negatives, undo/redo 32 times","32 undo, zero redo",
           ok && s.undo_count==UNDO_LEVELS && !s.redo_count,"undo=%d redo=%d",s.undo_count,s.redo_count);
#undef RUN_LINE
    session_free(&s); session_free(&replay);
    a = edge_canny(img,1.4,10,25,NULL,err,sizeof err);
    ok = lab_edges(&edges,img,1.4,10,25,err,sizeof err) && image_equal(a,edges.stage[4]);
    for (i=0; ok && i<5; i++) ok = edges.stage[i] && edges.stage[i]->width==img->width;
    record("lab","Canny stage previews match final detector","sigma 1.4, low 10 high 25","five stages and equal final",
           ok,"checks=%d, edges=%lu",ok,(unsigned long)edges.edge_count);
    lab_edges_free(&edges); image_free(a);
    rot = transform_rotate(img,90,err,sizeof err);
    ok = lab_texture(&tex,img,rot,LBP_RI,err,sizeof err);
    record("lab","Rotation-invariant LBP comparison","31x17 rotated 90","L1 and chi-square zero",
           ok && tex.l1==0 && tex.chi2==0,"%.6f %.6f",tex.l1,tex.chi2);
    lab_texture_free(&tex);
    small = make_constant(1,1,24);
    ok = !lab_edges(&edges,img,1,40,40,err,sizeof err) &&
         !lab_texture(&tex,img,small,LBP_BASIC,err,sizeof err) && !tex.map[0] &&
         !lab_filters(&lab,img,101,1,err,sizeof err);
    record("lab","Invalid previews return no partial data","equal thresholds, 1x1 B, 101% noise",
           "all rejected",ok,"checks=%d",ok);
    lab_edges_free(&edges); lab_texture_free(&tex); lab_filters_free(&lab);
    image_free(img); image_free(rot); image_free(small);
}

static void test_release(void)
{
    const int vals[]={0,1,2,3,4,5,6,7,8};
    static const char bad[]="P2\n1 1\n255\n12\0x7\n";
    const char *paths[]={OUT "one/image.pgm",OUT "two/image.pgm"};
    char err[ERR_LEN]="";
    Image *img=make_image(3,3,255,vals), *v, *q;
    Session s,replay;
    ScriptContext ctx;
    Op op;
    int ok,i;
    FILE *f=fopen(OUT "nul.pgm","wb");
    PixelDetail detail;
    Region r;
    EdgeWalk walk={0};
    EdgeLab lab={0};
    FilterLab trial={0};
    ExperimentConfig cfg;
    ok=f && fwrite(bad,1,sizeof bad-1,f)==sizeof bad-1;
    if (f) fclose(f);
    v=pgm_load(OUT "nul.pgm",NULL,err,sizeof err);
    record("file I/O","Embedded NUL does not terminate a pixel early","P2 pixel 12 NUL x7",
           "reject as malformed",ok && !v && strstr(err,"malformed"),"%s",err);
    image_free(v);
    session_init(&s); session_init(&replay); script_context_init(&ctx); ctx.verbose=0;
    ok=pgm_save(img,OUT "over #1.pgm",PGM_FORMAT_P2,err,sizeof err) &&
       session_load(&s,OUT "over #1.pgm",err,sizeof err) &&
       op_parse_line("negative",&op,err,sizeof err) && session_apply(&s,&op,err,sizeof err) &&
       session_save(&s,OUT "over #1.pgm",PGM_FORMAT_P2,err,sizeof err) &&
       history_export(&s.history,OUT "over #1.txt",s.last_saved,err,sizeof err) &&
       script_run_file(&replay,OUT "over #1.txt",&ctx,err,sizeof err) &&
       image_equal(replay.current,s.current) && image_equal(replay.original,img) &&
       script_run_file(&replay,OUT "over #1.txt",&ctx,err,sizeof err) && image_equal(replay.current,s.current);
    record("session","Replay after saving over the source","negative, overwrite input, export, replay twice",
           "both replays reproduce the negative",ok,"equal=%d",ok);
    session_free(&s); session_free(&replay);
    ok=lab_pixel(img,1,1,1,&detail) && detail.sum==36 && detail.sorted[4]==4 &&
       fabs(detail.smooth-4)<1e-9 && detail.gx==2 && detail.gy==6 &&
       fabs(detail.magnitude-sqrt(40.0))<1e-9;
    record("lab","Pixel explanation","3x3, row-major 0 to 8, centre, sigma 1",
           "sum 36, median and Gaussian 4, Gx 2 Gy 6",ok,"sum %d median %d Gaussian %.4f Gx %.1f Gy %.1f",
           detail.sum,detail.sorted[4],detail.smooth,detail.gx,detail.gy);
    ok=lab_pixel(img,0,0,1,&detail) && detail.sum==12 && detail.sorted[4]==1 &&
       !lab_pixel(img,3,0,1,&detail);
    record("lab","Pixel borders","0..8 at upper left and x=3","replicated sum 12, median 1, reject x=3",ok,"checks=%d",ok);
    ok=lab_region(img,img,1,1,2,2,&r,err,sizeof err) && r.comparable && r.quality.perfect &&
       r.stats.min==4 && r.stats.max==8 && r.stats.mean==6 && r.hist.total==4 && r.hist.counts[7]==1 &&
       r.edge_percent==0;
    record("lab","Region statistics and comparison","[4 5,7 8] vs same crop",
           "mean 6, four pixels, no edges, perfect match",ok,"mean %.1f, count %lu, edges %.1f%%, perfect %d",
           r.stats.mean,r.hist.total,r.edge_percent,r.quality.perfect);
    v=make_constant(2,2,50);
    ok=lab_region(img,v,0,0,1,1,&r,err,sizeof err) && !r.comparable && r.stats.count==1 &&
       !lab_region(img,v,2,2,2,2,&r,err,sizeof err);
    record("lab","Region boundaries","single pixel with mismatched reference, then invalid crop",
           "no comparison, invalid crop rejected",ok,"checks=%d",ok);
    image_free(v);
    {
        const int codes[]={255,110,110,110,0,110};
        v=make_image(6,1,255,codes);
        ok=walk_start(&walk,v) && walk.tail==1 && walk_step(&walk) && walk.tail==2 &&
           walk.map->pixels[2]==1 && walk_step(&walk) && walk_step(&walk) &&
           !walk_step(&walk) && walk.tail==4 && walk.map->pixels[3]==3 && walk.map->pixels[5]==1;
        record("lab","Hysteresis advances one layer at a time","strong, three weak, gap, isolated weak",
               "first layer reaches 2, final 4, isolated excluded",ok,"final count %lu",(unsigned long)walk.tail);
        walk_free(&walk); image_free(v);
    }
    v=pgm_load("data/scene.pgm",NULL,err,sizeof err);
    ok=v && lab_edges(&lab,v,1.4,10,25,err,sizeof err) && walk_start(&walk,lab.stage[3]);
    if (ok) {
        while (walk_step(&walk)) { /* traverse to completion */ }
        for (i=0;i<(int)image_pixel_count(v);i++)
            if ((walk.map->pixels[i]>=2)!=(lab.stage[4]->pixels[i]>0)) ok=0;
    }
    record("lab","Tracking matches production Canny","scene, sigma 1.4, 10/25",
           "identical edge mask",ok,"equal=%d, reached %lu",ok,(unsigned long)walk.tail);
    walk_free(&walk); lab_edges_free(&lab); image_free(v);
    ok=lab_trial(&trial,img,20,13,err,sizeof err);
    v=noise_salt_pepper(img,0.20,13,err,sizeof err);
    q=v ? filter_gaussian(v,5,1,err,sizeof err) : NULL;
    ok=ok && image_equal(v,trial.noisy) && image_equal(q,trial.output[5]);
    record("lab","Trial uses selected seed and Gaussian","20%, seed 13, 5x5 sigma 1",
           "matches direct noise and filtering",ok,"equal=%d",ok);
    lab_filters_free(&trial); image_free(v); image_free(q);
    util_mkdir(OUT "one"); util_mkdir(OUT "two");
    write_text(paths[0],"P2\n1 1\n255\n100\n");
    write_text(paths[1],"P2\n1 1\n255\n180\n");
    experiment_default_config(&cfg);
    cfg.nseeds=2; cfg.repetitions=1; cfg.ndensities=1;
    ok=experiment_run(&cfg,OUT "collision",paths,2,err,sizeof err);
    v=pgm_load(OUT "collision/images/001_image_clean.pgm",NULL,err,sizeof err);
    q=pgm_load(OUT "collision/images/002_image_clean.pgm",NULL,err,sizeof err);
    ok=ok && v && q && v->pixels[0]==100 && q->pixels[0]==180 &&
       file_contains(OUT "collision/experiment_results.csv","001_image,") &&
       file_contains(OUT "collision/experiment_results.csv","002_image,");
    record("experiment","Same filename in two folders","one/image.pgm and two/image.pgm",
           "separate labels and files",ok,"checks=%d",ok);
    image_free(v); image_free(q);
    ok=ok && file_contains(OUT "collision/experiment_summary.csv","001_image,0.05,median,3,2,inf,NA,") &&
       file_contains(OUT "collision/experiment_summary.md","inf (2 perfect)") &&
       file_contains(OUT "collision/experiment_hypotheses.csv","insufficient pairs");
    record("experiment","Perfect PSNR statistics","two perfect trials","inf, no finite SD or paired verdict",ok,"checks=%d",ok);
    image_free(img);
}

static void test_allocation_failures(void)
{
    Session s;
    Op op;
    char err[ERR_LEN]="";
    int i, ok, failures=0;
    Image *before, *copy;
    session_init(&s);
    ok=session_load(&s,DATA "hand_filter_3x3.pgm",err,sizeof err) &&
       op_parse_line("negative",&op,err,sizeof err) && session_apply(&s,&op,err,sizeof err) &&
       session_apply(&s,&op,err,sizeof err) && session_undo(&s,NULL,0,err,sizeof err);
    before=s.current;
    copy=before ? image_clone(before) : NULL;
    ok=ok && copy && op_parse_line("canny 1.4 10 25",&op,err,sizeof err);
    for (i=0;ok && i<64;i++) {
        int applied;
        size_t logged=s.history.log.count;
        err[0]=0;
        mem_fail_after(i);
        applied=session_apply(&s,&op,err,sizeof err);
        mem_fail_after(-1);
        if (applied) break;
        failures++;
        ok=err[0] && before==s.current && image_equal(s.current,copy) && s.undo_count==1 && s.redo_count==1 &&
           s.history.pipeline.count==1 && logged==s.history.log.count && !strcmp(sl_last(&s.history.pipeline),"negative");
    }
    ok=ok && failures>=15 && i<64 && s.redo_count==0 && s.undo_count==2 &&
       session_undo(&s,NULL,0,err,sizeof err) && image_equal(s.current,copy);
    record("memory","Sequential allocation failures in Canny and history","fail each allocation in turn with undo and redo pending",
           "each failure reports an error and leaves session intact, then succeeds",ok,"%d failures, checks=%d",failures,ok);
    image_free(copy); session_free(&s);
    session_init(&s);
    ok=session_load(&s,DATA "hand_filter_3x3.pgm",err,sizeof err);
    before=s.current;
    for (i=0;ok && i<6;i++) {
        int loaded;
        err[0]=0;
        mem_fail_after(i);
        loaded=session_load(&s,DATA "small_2x2.pgm",err,sizeof err);
        mem_fail_after(-1);
        ok=!loaded && err[0] && s.current==before && s.current->width==3;
    }
    record("memory","Load failures preserve current image","fail image, clone and log allocations",
           "all six errors preserve the previous session",ok,"checks=%d",ok);
    session_free(&s);
}

static void write_markdown(const char *path, int passed)
{
    FILE *f = fopen(path, "w");
    int i;
    if (f == NULL) {
        fprintf(stderr, "cannot write %s\n", path);
        return;
    }
    fprintf(f, "# Test results\n\n");
    fprintf(f, "Generated automatically by `test_runner --md %s`. ", path);
    fprintf(f, "Every row is an actual result produced by running the implementation.\n\n");
    fprintf(f, "**%d of %d tests passed.**\n\n", passed, g_count);
    fprintf(f, "| ID | Category | Test | Input | Expected | Actual | Result |\n");
    fprintf(f, "|---|---|---|---|---|---|---|\n");
    for (i = 0; i < g_count; i++) {
        TestResult *r = &g_results[i];
        char *cells[4];
        size_t j;
        int c;
        cells[0] = r->name;
        cells[1] = r->input;
        cells[2] = r->expected;
        cells[3] = r->actual;
        for (c = 0; c < 4; c++) {          /* '|' would end a Markdown table cell */
            for (j = 0; cells[c][j]; j++) {
                if (cells[c][j] == '|') cells[c][j] = '/';
            }
        }
        fprintf(f, "| T%02d | %s | %s | %s | %s | %s | %s |\n", i + 1, r->category, r->name, r->input,
                r->expected, r->actual, r->pass ? "PASS" : "**FAIL**");
    }
    fclose(f);
    printf("Markdown report written to %s\n", path);
}

int main(int argc, char **argv)
{
    int i, passed = 0;
    const char *md = NULL;
    memcheck_begin("test_runner");
    /* unbuffered: if a test ever crashes, the output shows the last finished test */
    setvbuf(stdout, NULL, _IONBF, 0);
#ifdef _WIN32
    /* explicit ".\": cmd.exe skips the current folder when the environment
       variable NoDefaultCurrentDirectoryInExePath is set */
    g_imgproc = ".\\imgproc.exe";
#else
    g_imgproc = "./imgproc";
#endif
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--md") == 0 && i + 1 < argc) {
            md = argv[++i];
        } else if (strcmp(argv[i], "--imgproc") == 0 && i + 1 < argc) {
            g_imgproc = argv[++i];
        }
    }
    if (!util_file_exists(DATA "valid_comments.pgm")) {
        fprintf(stderr, "error: run test_runner from the project root (tests/data not found)\n");
        return 2;
    }
    util_mkdir("tests/out");
    printf("imgproc test suite\n==================\n");
    test_file_io();
    test_geometry();
    test_intensity();
    test_filters();
    test_edges();
    test_lbp();
    test_noise_metrics();
    test_session();
    test_robustness();
    test_end_to_end();
    test_mutation_gaps();
    test_command_prompt_unsaved();
    test_extensions();
    test_review_fixes();
    test_extras();
    test_reduce_policy();
    test_gui_form();
    test_regressions();
    test_analysis();
    test_release();
    test_allocation_failures();
    for (i = 0; i < g_count; i++) {
        passed += g_results[i].pass;
    }
    printf("==================\n%d of %d tests passed.\n", passed, g_count);
    if (md != NULL) {
        write_markdown(md, passed);
    }
    return passed == g_count ? 0 : 1;
}
