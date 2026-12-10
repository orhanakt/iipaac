/*
 * ui.c - Interactive menus.
 */
#include "ui.h"
#include "edge.h"
#include "experiment.h"
#include "filter.h"
#include "image_io.h"
#include "intensity.h"
#include "lbp.h"
#include "metrics.h"
#include "samples.h"
#include "script.h"
#include "util.h"
#include "viewer.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_eof = 0;   /* set once standard input is exhausted */

/* ---------------------------------------------------------------------- */
/* Input helpers                                                           */
/* ---------------------------------------------------------------------- */

int ui_read_line(const char *prompt, char *buf, size_t n)
{
    size_t len;
    if (g_eof) {
        return 0;
    }
    if (prompt != NULL) {
        printf("%s", prompt);
        fflush(stdout);
    }
    if (fgets(buf, (int)n, stdin) == NULL) {
        g_eof = 1;
        buf[0] = '\0';
        printf("\n");
        return 0;
    }
    len = strlen(buf);
    if (len > 0 && buf[len - 1] != '\n' && !feof(stdin)) {
        /* line longer than the buffer: discard the rest */
        int c;
        while ((c = getchar()) != '\n' && c != EOF) {
        }
    }
    util_trim(buf);
    return 1;
}

int ui_read_int(const char *prompt, long min, long max, long *out)
{
    char buf[128];
    long v;
    for (;;) {
        if (!ui_read_line(prompt, buf, sizeof buf)) {
            return 0;
        }
        if (util_parse_int(buf, &v) && v >= min && v <= max) {
            *out = v;
            return 1;
        }
        printf("  Invalid input: please enter a whole number between %ld and %ld.\n", min, max);
    }
}

int ui_read_int_default(const char *prompt, long min, long max, long def, long *out)
{
    char buf[128];
    long v;
    for (;;) {
        if (!ui_read_line(prompt, buf, sizeof buf)) {
            return 0;
        }
        if (buf[0] == '\0') {
            *out = def;
            return 1;
        }
        if (util_parse_int(buf, &v) && v >= min && v <= max) {
            *out = v;
            return 1;
        }
        printf("  Invalid input: enter a whole number between %ld and %ld (Enter = %ld).\n",
               min, max, def);
    }
}

int ui_read_double(const char *prompt, double min, double max, double *out)
{
    char buf[128];
    double v;
    for (;;) {
        if (!ui_read_line(prompt, buf, sizeof buf)) {
            return 0;
        }
        if (util_parse_double(buf, &v) && v >= min && v <= max) {
            *out = v;
            return 1;
        }
        printf("  Invalid input: please enter a number between %g and %g.\n", min, max);
    }
}

int ui_read_double_default(const char *prompt, double min, double max, double def, double *out)
{
    char buf[128];
    double v;
    for (;;) {
        if (!ui_read_line(prompt, buf, sizeof buf)) {
            return 0;
        }
        if (buf[0] == '\0') {
            *out = def;
            return 1;
        }
        if (util_parse_double(buf, &v) && v >= min && v <= max) {
            *out = v;
            return 1;
        }
        printf("  Invalid input: enter a number between %g and %g (Enter = %g).\n", min, max, def);
    }
}

int ui_confirm(const char *prompt)
{
    char buf[32];
    for (;;) {
        if (!ui_read_line(prompt, buf, sizeof buf)) {
            return 0;
        }
        if (util_streq_nocase(buf, "y") || util_streq_nocase(buf, "yes")) return 1;
        if (util_streq_nocase(buf, "n") || util_streq_nocase(buf, "no")) return 0;
        printf("  Please answer y or n.\n");
    }
}

static void pause_enter(void)
{
    char buf[8];
    ui_read_line("  (press Enter to continue)", buf, sizeof buf);
}

/* ---------------------------------------------------------------------- */
/* Session helpers                                                         */
/* ---------------------------------------------------------------------- */

static Op make_op(OpType type, int n, double a, double b, double c, double d)
{
    Op op;
    memset(&op, 0, sizeof op);
    op.type = type;
    op.nparams = n;
    op.p[0] = a;
    op.p[1] = b;
    op.p[2] = c;
    op.p[3] = d;
    return op;
}

static int require_image(const Session *s)
{
    if (!session_has_image(s)) {
        printf("  No image loaded. Choose 1 (Load image) or 18 (Generate sample images) first.\n");
        return 0;
    }
    return 1;
}

static void apply_op(Session *s, const Op *op)
{
    char err[ERR_LEN], text[128];
    int ow, oh;
    if (!require_image(s)) {
        return;
    }
    ow = s->current->width;
    oh = s->current->height;
    op_format(op, text, sizeof text);
    if (session_apply(s, op, err, sizeof err)) {
        printf("  OK: %s  (%dx%d -> %dx%d, %.2f ms)\n", text, ow, oh, s->current->width,
               s->current->height, s->last_op_seconds * 1000.0);
    } else {
        printf("  FAILED: %s\n  Error: %s\n  The current image was not changed.\n", text, err);
    }
}

static int save_dialog(Session *s)
{
    char path[PATH_LEN], err[ERR_LEN];
    long fmt;
    if (!require_image(s)) {
        return 0;
    }
    if (!ui_read_line("  Output file name (e.g. result.pgm, empty = cancel): ", path, sizeof path) ||
        path[0] == '\0') {
        printf("  Save cancelled.\n");
        return 0;
    }
    if (!ui_read_int_default("  Format: 1 = P2 ASCII (default), 2 = P5 binary, 3 = BMP export: ",
                             1, 3, 1, &fmt)) {
        return 0;
    }
    if (fmt == 3) {
        if (bmp_save(s->current, path, err, sizeof err)) {
            history_log(&s->history, "export_bmp %s", path);
            printf("  Exported %s (BMP; the image is still marked %s).\n", path,
                   s->dirty ? "unsaved as PGM" : "saved");
            return 1;
        }
        printf("  Error: %s\n", err);
        return 0;
    }
    if (session_save(s, path, fmt == 2 ? PGM_FORMAT_P5 : PGM_FORMAT_P2, err, sizeof err)) {
        printf("  Saved %s (%s, %dx%d, maxval %d).\n", path, fmt == 2 ? "P5" : "P2",
               s->current->width, s->current->height, s->current->maxval);
        return 1;
    }
    printf("  Error: %s\n", err);
    return 0;
}

/* Returns 1 if it is OK to discard the current image. */
static int confirm_discard(Session *s)
{
    char buf[16];
    if (!session_has_image(s) || !s->dirty) {
        return 1;
    }
    for (;;) {
        if (!ui_read_line("  The current image has UNSAVED changes. [s]ave, [d]iscard, [c]ancel? ",
                          buf, sizeof buf)) {
            return 1;   /* input ended: nothing more can be asked */
        }
        if (util_streq_nocase(buf, "s")) {
            if (save_dialog(s) && !s->dirty) {
                return 1;
            }
            continue;
        }
        if (util_streq_nocase(buf, "d")) return 1;
        if (util_streq_nocase(buf, "c")) return 0;
        printf("  Please type s, d or c.\n");
    }
}

static void load_dialog(Session *s)
{
    char path[PATH_LEN], err[ERR_LEN];
    if (!confirm_discard(s)) {
        printf("  Load cancelled; current image kept.\n");
        return;
    }
    if (!ui_read_line("  PGM file to load (e.g. data/edges.pgm, empty = cancel): ", path, sizeof path) ||
        path[0] == '\0') {
        printf("  Load cancelled.\n");
        return;
    }
    if (path[0] == '"' && strlen(path) > 1 && path[strlen(path) - 1] == '"') {
        memmove(path, path + 1, strlen(path));
        path[strlen(path) - 1] = '\0';
    }
    if (session_load(s, path, err, sizeof err)) {
        printf("  Loaded %s: %dx%d, maxval %d, format %s.\n", path, s->current->width,
               s->current->height, s->current->maxval, s->format == PGM_FORMAT_P5 ? "P5" : "P2");
        if (s->current->maxval < 255) {
            printf("  Note: maxval %d is preserved; operations keep values in 0..%d "
                   "(use 'normalize' to rescale to 0..255).\n", s->current->maxval, s->current->maxval);
        }
    } else {
        printf("  Could not load the image.\n  Error: %s\n", err);
        if (session_has_image(s)) {
            printf("  The previous image is still loaded.\n");
        }
    }
}

static void print_stats_block(const char *title, const Image *img)
{
    ImageStats st;
    image_stats(img, &st);
    printf("  %s\n", title);
    printf("    size %dx%d (%lu pixels), maxval %d\n", img->width, img->height,
           (unsigned long)st.count, img->maxval);
    printf("    min %d   max %d   mean %.3f   std.dev %.3f\n", st.min, st.max, st.mean, st.stddev);
    printf("    median %.1f   distinct values %d   entropy %.3f bits\n", st.median, st.distinct, st.entropy);
}

static void info_menu(Session *s)
{
    Histogram h;
    char path[PATH_LEN], err[ERR_LEN];
    if (!require_image(s)) return;
    printf("\n");
    printf("  File: %s%s\n", s->filename, s->dirty ? "   [unsaved changes]" : "");
    print_stats_block("Current image:", s->current);
    if (!image_equal(s->current, s->original)) {
        print_stats_block("Original image:", s->original);
    }
    histogram_compute(s->current, &h);
    printf("\n  Histogram of the current image (256 bins over 0..255):\n");
    viewer_histogram(&h, 64, 10);
    if (ui_confirm("  Export the histogram to a CSV file? (y/n): ")) {
        if (ui_read_line("  CSV file name (e.g. histogram.csv): ", path, sizeof path) && path[0] != '\0') {
            if (histogram_save_csv(h.counts, path, "imgproc histogram (256 bins, normalised 0..255 range)",
                                   err, sizeof err)) {
                history_log(&s->history, "histogram exported to %s", path);
                printf("  Histogram written to %s\n", path);
            } else {
                printf("  Error: %s\n", err);
            }
        }
    }
}

/* ---------------------------------------------------------------------- */
/* Sub-menus                                                               */
/* ---------------------------------------------------------------------- */

static void geometry_menu(Session *s)
{
    long choice, a, b, c, d;
    double angle;
    if (!require_image(s)) return;
    printf("\n  --- Geometric transformations (current %dx%d) ---\n", s->current->width, s->current->height);
    printf("   1. Enlarge (nearest neighbour, integer factor)\n");
    printf("   2. Reduce (block averaging, integer divisor)\n");
    printf("   3. Resize to any size (bilinear)            [ext]\n");
    printf("   4. Rotate 90 / 180 / 270 degrees clockwise\n");
    printf("   5. Rotate by any angle (bilinear)           [ext]\n");
    printf("   6. Flip horizontally (mirror)\n");
    printf("   7. Flip vertically (upside down)\n");
    printf("   8. Crop rectangle\n");
    printf("   0. Back\n");
    if (!ui_read_int("  Choice: ", 0, 8, &choice) || choice == 0) return;
    switch (choice) {
    case 1:
        if (!ui_read_int("  Enlargement factor (1..16): ", 1, 16, &a)) return;
        { Op op = make_op(OP_ENLARGE, 1, (double)a, 0, 0, 0); apply_op(s, &op); }
        break;
    case 2:
        printf("  Policy: incomplete edge blocks are discarded (result = floor(w/d) x floor(h/d)).\n");
        if (!ui_read_int("  Reduction divisor (1..image size): ", 1, 65535, &a)) return;
        { Op op = make_op(OP_REDUCE, 1, (double)a, 0, 0, 0); apply_op(s, &op); }
        break;
    case 3:
        if (!ui_read_int("  New width: ", 1, IMAGE_MAX_DIM, &a) ||
            !ui_read_int("  New height: ", 1, IMAGE_MAX_DIM, &b)) return;
        { Op op = make_op(OP_RESIZE, 2, (double)a, (double)b, 0, 0); apply_op(s, &op); }
        break;
    case 4:
        if (!ui_read_int("  Angle (90, 180 or 270): ", 90, 270, &a)) return;
        if (a != 90 && a != 180 && a != 270) {
            printf("  Invalid angle: only 90, 180 or 270 are allowed. Image unchanged.\n");
            return;
        }
        { Op op = make_op(OP_ROTATE, 1, (double)a, 0, 0, 0); apply_op(s, &op); }
        break;
    case 5:
        if (!ui_read_double("  Angle in degrees (clockwise, -360..360): ", -360, 360, &angle) ||
            !ui_read_int_default("  Expand canvas to fit? 1 = yes (default), 0 = no: ", 0, 1, 1, &a) ||
            !ui_read_int_default("  Fill value for uncovered pixels (Enter = 0): ", 0, s->current->maxval, 0, &b)) return;
        { Op op = make_op(OP_ROTATE_ANY, 3, angle, (double)a, (double)b, 0); apply_op(s, &op); }
        break;
    case 6:
    case 7:
        { Op op = make_op(OP_FLIP, 1, choice == 6 ? 1.0 : 0.0, 0, 0, 0); apply_op(s, &op); }
        break;
    case 8:
        printf("  Image is %dx%d. Coordinates start at (0,0) in the top-left corner.\n",
               s->current->width, s->current->height);
        if (!ui_read_int("  X (left column): ", -100000, 100000, &a) ||
            !ui_read_int("  Y (top row): ", -100000, 100000, &b) ||
            !ui_read_int("  Width: ", -100000, 100000, &c) ||
            !ui_read_int("  Height: ", -100000, 100000, &d)) return;
        { Op op = make_op(OP_CROP, 4, (double)a, (double)b, (double)c, (double)d); apply_op(s, &op); }
        break;
    default:
        break;
    }
}

static void intensity_menu(Session *s)
{
    long choice, a, b;
    double x, y;
    int M;
    if (!require_image(s)) return;
    M = s->current->maxval;
    printf("\n  --- Intensity processing & histogram (maxval %d) ---\n", M);
    printf("   1. Negative                    out = %d - v\n", M);
    printf("   2. Brightness                  out = clamp(v + offset)\n");
    printf("   3. Contrast stretch (min-max)  out = (v-min)*%d/(max-min)\n", M);
    printf("   4. Contrast stretch (percentile clipping)          [ext]\n");
    printf("   5. Binary threshold            out = v >= T ? %d : 0\n", M);
    printf("   6. Otsu automatic threshold                        [ext]\n");
    printf("   7. Adaptive (local mean) threshold                 [ext]\n");
    printf("   8. Histogram equalization\n");
    printf("   9. Gamma correction                                [ext]\n");
    printf("  10. Normalize range to 0..255                       [ext]\n");
    printf("  11. Show histogram / export CSV\n");
    printf("   0. Back\n");
    if (!ui_read_int("  Choice: ", 0, 11, &choice) || choice == 0) return;
    switch (choice) {
    case 1: { Op op = make_op(OP_NEGATIVE, 0, 0, 0, 0, 0); apply_op(s, &op); } break;
    case 2:
        if (!ui_read_int("  Offset (-255..255): ", -255, 255, &a)) return;
        { Op op = make_op(OP_BRIGHTNESS, 1, (double)a, 0, 0, 0); apply_op(s, &op); }
        break;
    case 3: { Op op = make_op(OP_CONTRAST, 0, 0, 0, 0, 0); apply_op(s, &op); } break;
    case 4:
        if (!ui_read_double_default("  Low percentile (Enter = 1): ", 0, 49.99, 1.0, &x) ||
            !ui_read_double_default("  High percentile (Enter = 99): ", 50, 100, 99.0, &y)) return;
        { Op op = make_op(OP_CONTRAST, 2, x, y, 0, 0); apply_op(s, &op); }
        break;
    case 5:
        printf("  (Otsu would suggest T = %d for this image.)\n", intensity_otsu_value(s->current));
        if (!ui_read_int("  Threshold T: ", 0, M, &a)) return;
        { Op op = make_op(OP_THRESHOLD, 1, (double)a, 0, 0, 0); apply_op(s, &op); }
        break;
    case 6:
        printf("  Otsu threshold: T = %d\n", intensity_otsu_value(s->current));
        { Op op = make_op(OP_OTSU, 0, 0, 0, 0, 0); apply_op(s, &op); }
        break;
    case 7:
        if (!ui_read_int_default("  Window size K (odd 3..51, Enter = 15): ", 3, 51, 15, &a) ||
            !ui_read_int_default("  Constant C (Enter = 5): ", -255, 255, 5, &b)) return;
        { Op op = make_op(OP_ADAPTIVE, 2, (double)a, (double)b, 0, 0); apply_op(s, &op); }
        break;
    case 8: { Op op = make_op(OP_EQUALIZE, 0, 0, 0, 0, 0); apply_op(s, &op); } break;
    case 9:
        if (!ui_read_double("  Gamma (0.05..10; <1 brightens, >1 darkens): ", 0.05, 10.0, &x)) return;
        { Op op = make_op(OP_GAMMA, 1, x, 0, 0, 0); apply_op(s, &op); }
        break;
    case 10: { Op op = make_op(OP_NORMALIZE, 0, 0, 0, 0, 0); apply_op(s, &op); } break;
    case 11: info_menu(s); break;
    default: break;
    }
}

static void filter_menu(Session *s)
{
    long choice, k;
    double sigma, amount;
    if (!require_image(s)) return;
    printf("\n  --- Spatial filtering (boundary policy: replication) ---\n");
    printf("   1. Mean filter\n");
    printf("   2. Gaussian filter\n");
    printf("   3. Median filter\n");
    printf("   4. Erosion  (minimum filter)      [ext]\n");
    printf("   5. Dilation (maximum filter)      [ext]\n");
    printf("   6. Unsharp-mask sharpening        [ext]\n");
    printf("   0. Back\n");
    if (!ui_read_int("  Choice: ", 0, 6, &choice) || choice == 0) return;
    for (;;) {
        if (!ui_read_int_default("  Neighbourhood size K (3, 5, ... 15; Enter = 3): ", 3, 15, 3, &k)) return;
        if (k % 2 == 1) break;
        printf("  The size must be odd (3, 5, 7, ...).\n");
    }
    if (s->current->width < k || s->current->height < k) {
        printf("  Note: image (%dx%d) is smaller than %ldx%ld; border replication handles this.\n",
               s->current->width, s->current->height, k, k);
    }
    switch (choice) {
    case 1: { Op op = make_op(OP_MEAN, 1, (double)k, 0, 0, 0); apply_op(s, &op); } break;
    case 2: {
        double kernel[FILTER_MAX_K * FILTER_MAX_K], sum = 0.0;
        int i, j;
        if (!ui_read_double("  Standard deviation sigma (> 0, e.g. 1.0): ", 0.01, 100.0, &sigma)) return;
        if (filter_gaussian_kernel((int)k, sigma, kernel)) {
            printf("  Normalised kernel:\n");
            for (j = 0; j < k; j++) {
                printf("   ");
                for (i = 0; i < k; i++) {
                    printf(" %.4f", kernel[j * k + i]);
                    sum += kernel[j * k + i];
                }
                printf("\n");
            }
            printf("    (sum of weights = %.6f)\n", sum);
        }
        { Op op = make_op(OP_GAUSSIAN, 2, (double)k, sigma, 0, 0); apply_op(s, &op); }
        break;
    }
    case 3: { Op op = make_op(OP_MEDIAN, 1, (double)k, 0, 0, 0); apply_op(s, &op); } break;
    case 4: { Op op = make_op(OP_ERODE, 1, (double)k, 0, 0, 0); apply_op(s, &op); } break;
    case 5: { Op op = make_op(OP_DILATE, 1, (double)k, 0, 0, 0); apply_op(s, &op); } break;
    case 6:
        if (!ui_read_double_default("  Sigma (Enter = 1.0): ", 0.01, 100.0, 1.0, &sigma) ||
            !ui_read_double_default("  Amount (Enter = 1.0): ", 0.01, 10.0, 1.0, &amount)) return;
        { Op op = make_op(OP_UNSHARP, 3, (double)k, sigma, amount, 0); apply_op(s, &op); }
        break;
    default: break;
    }
}

static void edge_menu(Session *s)
{
    long choice, binary;
    double t, sigma, low, high;
    char prefix[PATH_LEN];
    if (!require_image(s)) return;
    printf("\n  --- Edge detection (gradient magnitude in gray levels per pixel, 0..255 scale) ---\n");
    printf("   1. Sobel\n");
    printf("   2. Prewitt\n");
    printf("   3. Canny (smoothing, gradient, NMS, double threshold, hysteresis)\n");
    printf("   4. Canny and save all intermediate stages\n");
    printf("   0. Back\n");
    if (!ui_read_int("  Choice: ", 0, 4, &choice) || choice == 0) return;
    if (choice == 1 || choice == 2) {
        OpType type = choice == 1 ? OP_SOBEL : OP_PREWITT;
        if (!ui_read_int_default("  Output: 1 = grayscale edge strength (default), 2 = binary edge map: ",
                                 1, 2, 1, &binary)) return;
        if (binary == 2) {
            if (!ui_read_double("  Threshold on magnitude (0..1000, e.g. 40): ", 0, 1000, &t)) return;
            { Op op = make_op(type, 1, t, 0, 0, 0); apply_op(s, &op); }
        } else {
            Op op = make_op(type, 0, 0, 0, 0, 0);
            apply_op(s, &op);
        }
        return;
    }
    if (!ui_read_double_default("  Gaussian sigma (Enter = 1.4): ", 0.1, 10.0, 1.4, &sigma)) return;
    for (;;) {
        if (!ui_read_double_default("  Low threshold (Enter = 10): ", 0, 1000, 10, &low) ||
            !ui_read_double_default("  High threshold (Enter = 25): ", 0, 1000, 25, &high)) return;
        if (low < high) break;
        printf("  The low threshold must be below the high threshold. Please try again.\n");
    }
    if (choice == 4) {
        char cmd[LINE_LEN], err[ERR_LEN];
        if (!ui_read_line("  Prefix for stage files (e.g. out/canny): ", prefix, sizeof prefix) ||
            prefix[0] == '\0') return;
        if (snprintf(cmd, sizeof cmd, "canny_stages %g %g %g \"%s\"", sigma, low, high, prefix) >=
            (int)sizeof cmd) {
            printf("  Error: the prefix is too long.\n");
        } else if (!command_execute(s, cmd, NULL, err, sizeof err)) {
            printf("  Error: %s\n", err);
        }
    }
    {
        Op op = make_op(OP_CANNY, 3, sigma, low, high, 0);
        apply_op(s, &op);
    }
}

static int ask_lbp_mode(LbpMode *mode)
{
    long m;
    if (!ui_read_int_default("  LBP variant: 1 = basic (default), 2 = rotation-invariant, 3 = uniform riu2: ",
                             1, 3, 1, &m)) return 0;
    *mode = m == 2 ? LBP_RI : (m == 3 ? LBP_UNIFORM : LBP_BASIC);
    return 1;
}

static void lbp_menu(Session *s)
{
    long choice;
    LbpMode mode;
    char path[PATH_LEN], err[ERR_LEN];
    double h1[256], h2[256];
    if (!require_image(s)) return;
    printf("\n  --- Local Binary Patterns ---\n");
    printf("  Neighbours visited clockwise from top-left; top-left = bit 7 (MSB) ... left = bit 0.\n");
    printf("  Bit = 1 if neighbour >= centre. Border pixels are excluded from the histogram.\n");
    printf("   1. Replace current image by its LBP image\n");
    printf("   2. Export normalised LBP histogram (CSV)\n");
    printf("   3. Compare texture with another image (LBP histogram distance)\n");
    printf("   4. Compare texture with the ORIGINAL image\n");
    printf("   0. Back\n");
    if (!ui_read_int("  Choice: ", 0, 4, &choice) || choice == 0) return;
    if (!ask_lbp_mode(&mode)) return;
    if (choice == 1) {
        Op op = make_op(OP_LBP, 1, (double)mode, 0, 0, 0);
        apply_op(s, &op);
        return;
    }
    if (choice == 2) {
        size_t used;
        if (!ui_read_line("  CSV file name: ", path, sizeof path) || path[0] == '\0') return;
        used = lbp_histogram(s->current, mode, h1, err, sizeof err);
        if (used == 0 || !normhist_save_csv(h1, path, "normalised LBP histogram (border pixels excluded)",
                                            err, sizeof err)) {
            printf("  Error: %s\n", err);
            return;
        }
        history_log(&s->history, "lbp_hist %s (%s)", path, lbp_mode_name(mode));
        printf("  Written %s (%lu interior pixels).\n", path, (unsigned long)used);
        return;
    }
    {
        Image *other = NULL;
        const Image *ref;
        if (choice == 3) {
            if (!ui_read_line("  Other PGM file: ", path, sizeof path) || path[0] == '\0') return;
            other = pgm_load(path, NULL, err, sizeof err);
            if (other == NULL) {
                printf("  Error: %s\n", err);
                return;
            }
            ref = other;
        } else {
            ref = s->original;
            if (snprintf(path, sizeof path, "original (%s)", s->filename) >= (int)sizeof path) {
                snprintf(path, sizeof path, "the original image");   /* name too long to show */
            }
        }
        if (lbp_histogram(s->current, mode, h1, err, sizeof err) == 0 ||
            lbp_histogram(ref, mode, h2, err, sizeof err) == 0) {
            printf("  Error: %s\n", err);
            image_free(other);
            return;
        }
        printf("  LBP (%s) distances between the current image and %s:\n", lbp_mode_name(mode), path);
        printf("    L1 / sum of absolute differences (0..2): %.6f\n", lbp_distance(h1, h2, LBP_DIST_L1));
        printf("    chi-square                             : %.6f\n", lbp_distance(h1, h2, LBP_DIST_CHI2));
        printf("    1 - histogram intersection (0..1)      : %.6f\n", lbp_distance(h1, h2, LBP_DIST_INTERSECTION));
        printf("  Smaller distances mean more similar texture descriptors under that measure;\n"
               "  they do NOT prove that the two images show the same object.\n");
        history_log(&s->history, "lbp_compare %s (%s) L1 = %.6f", path, lbp_mode_name(mode),
                    lbp_distance(h1, h2, LBP_DIST_L1));
        image_free(other);
    }
}

static void print_metrics(const char *label, const Image *ref, const Image *test)
{
    QualityMetrics m;
    char err[ERR_LEN], ptxt[64];
    if (!metrics_compare(ref, test, &m, err, sizeof err)) {
        printf("  Cannot compare with %s: %s\n", label, err);
        return;
    }
    metrics_format_psnr(m.psnr, ptxt, sizeof ptxt);
    printf("  Current image vs %s:\n", label);
    printf("    MSE  %.4f\n    MAE  %.4f\n    PSNR %s\n    SSIM %.4f\n", m.mse, m.mae, ptxt, m.ssim);
}

static void noise_menu(Session *s)
{
    long choice, seed, amp;
    double density, sigma;
    char path[PATH_LEN], err[ERR_LEN];
    if (!require_image(s)) return;
    printf("\n  --- Noise & quality metrics ---\n");
    printf("   1. Add salt-and-pepper noise (density, seed)\n");
    printf("   2. Add Gaussian noise                          [ext]\n");
    printf("   3. Quality metrics: current vs original (MSE, PSNR, SSIM)\n");
    printf("   4. Quality metrics: current vs a reference file\n");
    printf("   5. Save difference image |current - original|  [ext]\n");
    printf("   0. Back\n");
    if (!ui_read_int("  Choice: ", 0, 5, &choice) || choice == 0) return;
    switch (choice) {
    case 1:
        if (!ui_read_double("  Noise density (0..1, e.g. 0.05 = 5%): ", 0.0, 1.0, &density) ||
            !ui_read_int_default("  Random seed (Enter = 1): ", 0, 1000000, 1, &seed)) return;
        { Op op = make_op(OP_SALTPEPPER, 2, density, (double)seed, 0, 0); apply_op(s, &op); }
        break;
    case 2:
        if (!ui_read_double("  Noise standard deviation (0..255): ", 0.0, 255.0, &sigma) ||
            !ui_read_int_default("  Random seed (Enter = 1): ", 0, 1000000, 1, &seed)) return;
        { Op op = make_op(OP_GNOISE, 2, sigma, (double)seed, 0, 0); apply_op(s, &op); }
        break;
    case 3:
        print_metrics("original", s->original, s->current);
        break;
    case 4: {
        Image *ref;
        if (!ui_read_line("  Reference PGM file: ", path, sizeof path) || path[0] == '\0') return;
        ref = pgm_load(path, NULL, err, sizeof err);
        if (ref == NULL) {
            printf("  Error: %s\n", err);
            return;
        }
        print_metrics(path, ref, s->current);
        image_free(ref);
        break;
    }
    case 5: {
        Image *d;
        if (!ui_read_line("  Output file (PGM): ", path, sizeof path) || path[0] == '\0') return;
        if (!ui_read_int_default("  Amplification factor (1..100, Enter = 4): ", 1, 100, 4, &amp)) return;
        d = intensity_abs_diff(s->original, s->current, (int)amp, err, sizeof err);
        if (d == NULL || !pgm_save(d, path, PGM_FORMAT_P2, err, sizeof err)) {
            printf("  Error: %s\n", err);
        } else {
            printf("  Written %s\n", path);
            history_log(&s->history, "diff image saved to %s", path);
        }
        image_free(d);
        break;
    }
    default: break;
    }
}

static void history_menu(Session *s)
{
    char path[PATH_LEN], err[ERR_LEN];
    if (!require_image(s)) return;
    printf("\n");
    viewer_history(&s->history);
    if (ui_confirm("\n  Export the history to a text file (replayable script)? (y/n): ")) {
        if (ui_read_line("  File name (e.g. history.txt): ", path, sizeof path) && path[0] != '\0') {
            if (history_export(&s->history, path, s->dirty ? NULL : s->last_saved, err, sizeof err)) {
                printf("  History written to %s (replay with: imgproc --script %s)\n", path, path);
            } else {
                printf("  Error: %s\n", err);
            }
        }
    }
}

static void compare_menu(Session *s)
{
    if (!require_image(s)) return;
    printf("\n");
    print_stats_block("Original:", s->original);
    print_stats_block("Current:", s->current);
    if (s->original->width == s->current->width && s->original->height == s->current->height) {
        print_metrics("original", s->original, s->current);
    } else {
        printf("  (sizes differ, so pixel-wise metrics are not defined)\n");
    }
    if (viewer_window_available() && ui_confirm("  Show both images side by side in a window? (y/n): ")) {
        printf("  Close the window (or press Esc) to return.\n");
        viewer_window(s->original, "Original", s->current, "Current", "imgproc - original vs current");
    }
}

static void view_menu(Session *s)
{
    long choice, cols;
    if (!require_image(s)) return;
    printf("\n  --- View ---\n");
    printf("   1. ASCII preview of the current image\n");
    printf("   2. ASCII preview of the original image\n");
    if (viewer_window_available()) {
        printf("   3. Graphical window: current image          [ext]\n");
        printf("   4. Graphical window: original vs current    [ext]\n");
    }
    printf("   0. Back\n");
    if (!ui_read_int("  Choice: ", 0, viewer_window_available() ? 4 : 2, &choice) || choice == 0) return;
    if (choice <= 2) {
        if (!ui_read_int_default("  Width in characters (16..200, Enter = 72): ", 16, 200, 72, &cols)) return;
        viewer_ascii(choice == 1 ? s->current : s->original, (int)cols);
        return;
    }
    printf("  Close the window (or press Esc) to return.\n");
    if (choice == 3) {
        viewer_window(s->current, "Current", NULL, NULL, "imgproc - current image");
    } else {
        viewer_window(s->original, "Original", s->current, "Current", "imgproc - original vs current");
    }
}

static void command_prompt(Session *s)
{
    char line[LINE_LEN], err[ERR_LEN];
    ScriptContext ctx;
    script_context_init(&ctx);
    printf("\n  Command prompt. Type operations like 'median 3', 'canny 1.4 15 40',\n"
           "  'run FILE' to execute a script, 'help' for all commands, empty line to return.\n");
    for (;;) {
        if (!ui_read_line("imgproc> ", line, sizeof line) || line[0] == '\0') {
            return;
        }
        if (strncmp(line, "run ", 4) == 0) {
            char *path = util_trim(line + 4);
            /* a script that loads an image would replace unsaved work */
            if (script_file_loads_image(path) && !confirm_discard(s)) {
                printf("  Script not run; current image kept.\n");
                continue;
            }
            if (!script_run_file(s, path, &ctx, err, sizeof err)) {
                printf("  Script stopped: %s\n", err);
            } else {
                printf("  Script finished.\n");
            }
            continue;
        }
        if (util_streq_nocase(line, "exit") || util_streq_nocase(line, "back")) {
            return;
        }
        if (script_line_is_load(line) && !confirm_discard(s)) {
            printf("  Load cancelled; current image kept.\n");
            continue;
        }
        if (!command_execute(s, line, &ctx, err, sizeof err)) {
            printf("  Error: %s\n", err);
        }
    }
}

static void experiment_menu(void)
{
    long choice;
    char outdir[PATH_LEN], err[ERR_LEN], line[LINE_LEN];
    ExperimentConfig cfg;
    printf("\n  --- Experiments ---\n");
    printf("   1. Noise-removal experiment on the sample images (data/smooth, edges, texture)\n");
    printf("   2. Noise-removal experiment on images of your choice\n");
    printf("   3. Canny threshold study (data/scene.pgm or another image)\n");
    printf("   0. Back\n");
    if (!ui_read_int("  Choice: ", 0, 3, &choice) || choice == 0) return;
    if (!ui_read_line("  Output directory (Enter = results): ", outdir, sizeof outdir)) return;
    if (outdir[0] == '\0') snprintf(outdir, sizeof outdir, "results");
    experiment_default_config(&cfg);
    if (choice == 1 || choice == 2) {
        const char *defaults[3] = { "data/smooth.pgm", "data/edges.pgm", "data/texture.pgm" };
        const char *list[16];
        char *tokens[16];
        int n = 0;
        long reps, seeds;
        if (choice == 1) {
            int i;
            for (i = 0; i < 3; i++) {
                if (!util_file_exists(defaults[i])) {
                    printf("  %s not found - generating sample images in data/ ...\n", defaults[i]);
                    util_mkdir("data");
                    samples_generate("data", err, sizeof err);
                    break;
                }
            }
            for (i = 0; i < 3; i++) list[n++] = defaults[i];
        } else {
            if (!ui_read_line("  Image files separated by spaces (use quotes for paths with spaces):\n  > ",
                              line, sizeof line)) return;
            n = script_tokenize(line, tokens, 16);
            {
                int i;
                for (i = 0; i < n; i++) list[i] = tokens[i];
            }
            if (n == 0) {
                printf("  No images given.\n");
                return;
            }
        }
        if (!ui_read_int_default("  Noise seeds per condition (1..100, Enter = 10): ", 1, 100, 10, &seeds)) return;
        if (!ui_read_int_default("  Timing repetitions per measurement (1..50, Enter = 3): ", 1, 50, 3, &reps)) return;
        cfg.nseeds = (int)seeds;
        cfg.repetitions = (int)reps;
        if (!experiment_run(&cfg, outdir, list, n, err, sizeof err)) {
            printf("  Experiment failed: %s\n", err);
        }
    } else {
        char img[PATH_LEN];
        if (!ui_read_line("  Image (Enter = data/scene.pgm): ", img, sizeof img)) return;
        if (img[0] == '\0') snprintf(img, sizeof img, "data/scene.pgm");
        if (!experiment_canny(img, outdir, err, sizeof err)) {
            printf("  Canny study failed: %s\n", err);
        }
    }
}

static void batch_menu(void)
{
    char script[PATH_LEN], outdir[PATH_LEN], line[LINE_LEN];
    char *files[32];
    int n;
    if (!ui_read_line("  Operation script (e.g. scripts/batch_denoise.txt): ", script, sizeof script) ||
        script[0] == '\0') return;
    if (!ui_read_line("  Output directory: ", outdir, sizeof outdir) || outdir[0] == '\0') return;
    if (!ui_read_line("  Input images separated by spaces:\n  > ", line, sizeof line)) return;
    n = script_tokenize(line, files, 32);
    if (n == 0) {
        printf("  No input images given.\n");
        return;
    }
    batch_run(script, outdir, files, n);
}

/* ---------------------------------------------------------------------- */
/* Main menu                                                               */
/* ---------------------------------------------------------------------- */

static void print_header(const Session *s)
{
    printf("\n==================================================================\n");
    printf("  Interactive Image Processing & Analysis  (CS3005 Project 1)\n");
    if (session_has_image(s)) {
        const char *last = sl_last(&s->history.pipeline);
        printf("  Image: %s  [%dx%d, maxval %d]%s\n", s->filename, s->current->width,
               s->current->height, s->current->maxval, s->dirty ? "  *UNSAVED*" : "");
        printf("  Operations applied: %lu   undo: %d   redo: %d   last: %s\n",
               (unsigned long)s->history.pipeline.count, s->undo_count, s->redo_count,
               last != NULL ? last : "-");
    } else {
        printf("  No image loaded.\n");
    }
    printf("==================================================================\n");
    printf("   1. Load image               2. Save current image\n");
    printf("   3. Info, statistics & histogram\n");
    printf("   4. Geometric transforms >   5. Intensity & histogram >\n");
    printf("   6. Spatial filters >        7. Edge detection >\n");
    printf("   8. Texture (LBP) >          9. Noise & quality metrics >\n");
    printf("  10. Undo                    11. Redo\n");
    printf("  12. Restore original        13. Operation history (show/export)\n");
    printf("  14. Compare with original   15. View image (ASCII / window)\n");
    printf("  16. Command prompt / run script\n");
    printf("  17. Experiments >           18. Generate sample images\n");
    printf("  19. Batch processing        20. Help (all operations)\n");
    printf("   0. Exit\n");
}

int ui_run(const char *initial_file)
{
    Session s;
    long choice;
    char err[ERR_LEN], label[128];
    session_init(&s);
    if (initial_file != NULL) {
        if (session_load(&s, initial_file, err, sizeof err)) {
            printf("Loaded %s (%dx%d, maxval %d)\n", initial_file, s.current->width,
                   s.current->height, s.current->maxval);
        } else {
            printf("Could not load %s: %s\n", initial_file, err);
        }
    }
    for (;;) {
        print_header(&s);
        if (!ui_read_int("  Choice: ", 0, 20, &choice)) {
            break;  /* end of input */
        }
        switch (choice) {
        case 0:
            if (confirm_discard(&s)) {
                session_free(&s);
                printf("Goodbye.\n");
                return 0;
            }
            break;
        case 1: load_dialog(&s); break;
        case 2: save_dialog(&s); break;
        case 3: info_menu(&s); break;
        case 4: geometry_menu(&s); break;
        case 5: intensity_menu(&s); break;
        case 6: filter_menu(&s); break;
        case 7: edge_menu(&s); break;
        case 8: lbp_menu(&s); break;
        case 9: noise_menu(&s); break;
        case 10:
            if (session_undo(&s, label, sizeof label, err, sizeof err)) {
                printf("  Undone: %s\n", label);
            } else {
                printf("  %s\n", err);
            }
            break;
        case 11:
            if (session_redo(&s, label, sizeof label, err, sizeof err)) {
                printf("  Redone: %s\n", label);
            } else {
                printf("  %s\n", err);
            }
            break;
        case 12:
            if (session_reset(&s, err, sizeof err)) {
                printf("  Original image restored (this can be undone).\n");
            } else {
                printf("  %s\n", err);
            }
            break;
        case 13: history_menu(&s); break;
        case 14: compare_menu(&s); break;
        case 15: view_menu(&s); break;
        case 16: command_prompt(&s); break;
        case 17: experiment_menu(); break;
        case 18:
            {
                int n;
                char dir[PATH_LEN];
                if (!ui_read_line("  Directory (Enter = data): ", dir, sizeof dir)) break;
                if (dir[0] == '\0') snprintf(dir, sizeof dir, "data");
                n = samples_generate(dir, err, sizeof err);
                printf("  %d sample image(s) written to %s/%s%s\n", n, dir, n < 8 ? " - error: " : "",
                       n < 8 ? err : "");
            }
            break;
        case 19: batch_menu(); break;
        case 20: command_print_help(); pause_enter(); break;
        default: break;
        }
        if (g_eof) {
            break;
        }
    }
    session_free(&s);
    return 0;
}
