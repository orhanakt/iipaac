/*
 * script.c - Command interpreter, script runner and batch processing.
 */
#include "script.h"
#include "edge.h"
#include "image_io.h"
#include "intensity.h"
#include "lbp.h"
#include "metrics.h"
#include "util.h"
#include "viewer.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TOKENS 16

void script_context_init(ScriptContext *ctx)
{
    memset(ctx, 0, sizeof *ctx);
    ctx->verbose = 1;
}

int script_tokenize(char *line, char **tokens, int maxtok)
{
    int count = 0;
    char *p = line;
    while (*p != '\0' && count < maxtok) {
        while (*p != '\0' && isspace((unsigned char)*p)) {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        if (*p == '"') {
            p++;
            tokens[count++] = p;
            while (*p != '\0' && *p != '"') {
                p++;
            }
        } else {
            tokens[count++] = p;
            while (*p != '\0' && !isspace((unsigned char)*p)) {
                p++;
            }
        }
        if (*p != '\0') {
            *p = '\0';
            p++;
        }
    }
    return count;
}

int script_line_is_load(const char *line)
{
    char buf[LINE_LEN];
    char *tok[2];
    snprintf(buf, sizeof buf, "%s", line);
    return script_tokenize(buf, tok, 2) > 0 && util_streq_nocase(tok[0], "load");
}

int script_file_loads_image(const char *path)
{
    char line[LINE_LEN];
    int found = 0;
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return 0;   /* script_run_file reports the missing file */
    }
    while (!found && fgets(line, sizeof line, f) != NULL) {
        found = script_line_is_load(line);
    }
    fclose(f);
    return found;
}

/* Path argument: everything after the keyword, trimmed, quotes removed.
 * If `fmt` is not NULL a trailing " p2" / " p5" is removed and reported. */
static void rest_of_line(const char *line, char *out, size_t n, PgmFormat *fmt)
{
    const char *p = line;
    size_t len;
    while (*p != '\0' && isspace((unsigned char)*p)) p++;
    while (*p != '\0' && !isspace((unsigned char)*p)) p++;   /* skip keyword */
    snprintf(out, n, "%s", p);
    util_trim(out);
    if (fmt != NULL) {
        len = strlen(out);
        if (len >= 3 && isspace((unsigned char)out[len - 3]) && (out[len - 2] == 'p' || out[len - 2] == 'P') &&
            (out[len - 1] == '2' || out[len - 1] == '5')) {
            *fmt = out[len - 1] == '5' ? PGM_FORMAT_P5 : PGM_FORMAT_P2;
            out[len - 3] = '\0';
            util_trim(out);
        }
    }
    len = strlen(out);
    if (len >= 2 && out[0] == '"' && out[len - 1] == '"') {
        memmove(out, out + 1, len - 2);
        out[len - 2] = '\0';
    }
}

static int need_image(const Session *s, char *err, size_t errlen)
{
    if (!session_has_image(s)) {
        set_error(err, errlen, "no image loaded (use: load FILE)");
        return 0;
    }
    return 1;
}

static void print_info(const Session *s)
{
    ImageStats st;
    image_stats(s->current, &st);
    printf("  %dx%d, maxval %d | min %d  max %d  mean %.3f  stddev %.3f  median %.1f  entropy %.3f bits\n",
           s->current->width, s->current->height, s->current->maxval, st.min, st.max,
           st.mean, st.stddev, st.median, st.entropy);
}

static int parse_lbp_mode(const char *tok, LbpMode *mode)
{
    if (util_streq_nocase(tok, "basic")) { *mode = LBP_BASIC; return 1; }
    if (util_streq_nocase(tok, "ri")) { *mode = LBP_RI; return 1; }
    if (util_streq_nocase(tok, "uniform") || util_streq_nocase(tok, "riu2")) { *mode = LBP_UNIFORM; return 1; }
    return 0;
}

static int parse_lbp_dist(const char *tok, LbpDistance *d)
{
    if (util_streq_nocase(tok, "l1")) { *d = LBP_DIST_L1; return 1; }
    if (util_streq_nocase(tok, "chi2")) { *d = LBP_DIST_CHI2; return 1; }
    if (util_streq_nocase(tok, "inter")) { *d = LBP_DIST_INTERSECTION; return 1; }
    return 0;
}

void command_print_help(void)
{
    printf("  Session commands:\n");
    printf("    load PATH                     load a P2/P5 PGM image\n");
    printf("    save PATH [p2|p5]             save the current image (default P2)\n");
    printf("    export_bmp PATH               export current image as BMP\n");
    printf("    undo | redo | reset           undo/redo last action, restore original\n");
    printf("    info                          size and statistics\n");
    printf("    view [COLS]                   ASCII preview\n");
    printf("    histogram [CSV]               show histogram (and export CSV)\n");
    printf("    step N edit OP [PARAMS] | step N up/down/delete/toggle (1-based)\n");
    printf("    history [PATH]                show history (and export replayable script)\n");
    printf("    compare REF.pgm               MSE/PSNR/SSIM of current image vs REF\n");
    printf("    diff PATH [AMPLIFY]           save |current - original| image\n");
    printf("    lbp_hist CSV [MODE]           export normalised LBP histogram\n");
    printf("    lbp_compare PATH [MODE] [l1|chi2|inter]  LBP distance to another image\n");
    printf("    canny_stages SIGMA LOW HIGH PREFIX       save Canny intermediate images\n");
    printf("    mkdir DIR                     create an output directory\n");
    printf("    echo TEXT                     print text\n");
    printf("  Image operations (MODE = basic|ri|uniform):\n");
    viewer_op_catalog(NULL);
}

static int cmd_compare(Session *s, const char *path, char *err, size_t errlen)
{
    QualityMetrics m;
    char ptxt[64];
    Image *ref = pgm_load(path, NULL, err, errlen);
    if (ref == NULL) {
        return 0;
    }
    if (!metrics_compare(ref, s->current, &m, err, errlen)) {
        image_free(ref);
        return 0;
    }
    metrics_format_psnr(m.psnr, ptxt, sizeof ptxt);
    printf("  vs %s: MSE %.4f  MAE %.4f  PSNR %s  SSIM %.4f\n", path, m.mse, m.mae, ptxt, m.ssim);
    history_log(&s->history, "compare with %s: MSE %.4f PSNR %s SSIM %.4f", path, m.mse, ptxt, m.ssim);
    image_free(ref);
    return 1;
}

static int cmd_lbp_compare(Session *s, const char *path, LbpMode mode, LbpDistance dist,
                           char *err, size_t errlen)
{
    double h1[256], h2[256], d;
    Image *other = pgm_load(path, NULL, err, errlen);
    if (other == NULL) {
        return 0;
    }
    if (lbp_histogram(s->current, mode, h1, err, errlen) == 0 ||
        lbp_histogram(other, mode, h2, err, errlen) == 0) {
        image_free(other);
        return 0;
    }
    d = lbp_distance(h1, h2, dist);
    printf("  LBP (%s) distance [%s] between current image and %s: %.6f\n",
           lbp_mode_name(mode), lbp_distance_name(dist), path, d);
    printf("  (smaller = more similar texture descriptors; it does not prove the images show the same object)\n");
    history_log(&s->history, "lbp_compare %s (%s, %s) = %.6f", path, lbp_mode_name(mode),
                lbp_distance_name(dist), d);
    image_free(other);
    return 1;
}

static int save_double_as_image(const double *buf, int w, int h, double maxv, const char *path,
                                char *err, size_t errlen)
{
    Image *img = image_create(w, h, 255);
    size_t i, n = (size_t)w * (size_t)h;
    int ok;
    if (img == NULL) {
        set_error(err, errlen, "out of memory");
        return 0;
    }
    if (maxv <= 0.0) maxv = 1.0;
    for (i = 0; i < n; i++) {
        img->pixels[i] = clamp_round(buf[i] * 255.0 / maxv, 255);
    }
    ok = pgm_save(img, path, PGM_FORMAT_P2, err, errlen);
    image_free(img);
    return ok;
}

static int cmd_canny_stages(Session *s, double sigma, double low, double high, const char *prefix,
                            char *err, size_t errlen)
{
    CannyStages st;
    char path[PATH_LEN];
    size_t i, n;
    double mmax = 0.0;
    Image *edges, *cls;
    int ok = 1, w = s->current->width, h = s->current->height;
    edges = edge_canny(s->current, sigma, low, high, &st, err, errlen);
    if (edges == NULL) {
        return 0;
    }
    n = image_pixel_count(edges);
    for (i = 0; i < n; i++) {
        if (st.magnitude[i] > mmax) mmax = st.magnitude[i];
    }
    snprintf(path, sizeof path, "%s_1_smoothed.pgm", prefix);
    ok = ok && save_double_as_image(st.smoothed, w, h, 255.0, path, err, errlen);
    snprintf(path, sizeof path, "%s_2_magnitude.pgm", prefix);
    ok = ok && save_double_as_image(st.magnitude, w, h, mmax, path, err, errlen);
    snprintf(path, sizeof path, "%s_3_nonmax.pgm", prefix);
    ok = ok && save_double_as_image(st.suppressed, w, h, mmax, path, err, errlen);
    cls = image_create(w, h, 255);
    if (cls != NULL && ok) {
        for (i = 0; i < n; i++) {
            cls->pixels[i] = (unsigned char)(st.classes[i] == 2 ? 255 : (st.classes[i] == 1 ? 110 : 0));
        }
        snprintf(path, sizeof path, "%s_4_weak_strong.pgm", prefix);
        ok = pgm_save(cls, path, PGM_FORMAT_P2, err, errlen);
    }
    image_free(cls);
    if (ok) {
        snprintf(path, sizeof path, "%s_5_edges.pgm", prefix);
        ok = pgm_save(edges, path, PGM_FORMAT_P2, err, errlen);
    }
    if (ok) {
        printf("  Canny stages written: %s_1_smoothed .. %s_5_edges.pgm (max gradient %.2f)\n",
               prefix, prefix, mmax);
        history_log(&s->history, "canny_stages %g %g %g %s", sigma, low, high, prefix);
    }
    canny_stages_free(&st);
    image_free(edges);
    return ok;
}

int command_execute(Session *s, const char *raw_line, ScriptContext *ctx,
                    char *err, size_t errlen)
{
    char line[LINE_LEN], work[LINE_LEN], arg[LINE_LEN];
    char *tok[MAX_TOKENS];
    char *hash;
    int ntok;
    const char *cmd;

    /* variable substitution (batch mode) */
    if (ctx != NULL && ctx->batch) {
        char tmp[LINE_LEN];
        util_replace(raw_line, "$NAME", ctx->name ? ctx->name : "", tmp, sizeof tmp);
        util_replace(tmp, "$IN", ctx->in_path ? ctx->in_path : "", line, sizeof line);
        util_replace(line, "$OUT", ctx->outdir ? ctx->outdir : ".", tmp, sizeof tmp);
        snprintf(line, sizeof line, "%s", tmp);
    } else {
        snprintf(line, sizeof line, "%s", raw_line);
    }
    {
        int quoted = 0;
        for (hash = line; *hash; hash++) {
            if (*hash == '"') quoted = !quoted;
            if (!quoted && *hash == '#') {
                *hash = '\0';
                break;
            }
        }
    }
    util_trim(line);
    if (line[0] == '\0') {
        return 1;
    }
    snprintf(work, sizeof work, "%s", line);
    ntok = script_tokenize(work, tok, MAX_TOKENS);
    if (ntok == 0) {
        return 1;
    }
    cmd = tok[0];

    if (util_streq_nocase(cmd, "load")) {
        if (ctx != NULL && ctx->batch) {
            set_error(err, errlen, "'load' is not allowed in batch mode (inputs come from the command line)");
            return 0;
        }
        rest_of_line(line, arg, sizeof arg, NULL);
        if (!session_load(s, arg, err, errlen)) {
            return 0;
        }
        printf("  loaded %s (%dx%d, maxval %d)\n", arg, s->current->width, s->current->height,
               s->current->maxval);
        return 1;
    }
    if (util_streq_nocase(cmd, "save")) {
        PgmFormat fmt = PGM_FORMAT_P2;
        if (!need_image(s, err, errlen)) return 0;
        rest_of_line(line, arg, sizeof arg, &fmt);
        if (arg[0] == '\0') {
            set_error(err, errlen, "usage: save PATH [p2|p5]");
            return 0;
        }
        if (!session_save(s, arg, fmt, err, errlen)) return 0;
        printf("  saved %s (%s)\n", arg, fmt == PGM_FORMAT_P5 ? "P5" : "P2");
        return 1;
    }
    if (util_streq_nocase(cmd, "export_bmp")) {
        if (!need_image(s, err, errlen)) return 0;
        rest_of_line(line, arg, sizeof arg, NULL);
        if (arg[0] == '\0') {
            set_error(err, errlen, "usage: export_bmp PATH");
            return 0;
        }
        if (!bmp_save(s->current, arg, err, errlen)) return 0;
        history_log(&s->history, "export_bmp %s", arg);
        printf("  exported %s\n", arg);
        return 1;
    }
    if (util_streq_nocase(cmd, "undo") || util_streq_nocase(cmd, "redo")) {
        char label[128];
        int undo = util_streq_nocase(cmd, "undo");
        if (!(undo ? session_undo(s, label, sizeof label, err, errlen)
                   : session_redo(s, label, sizeof label, err, errlen))) {
            return 0;
        }
        printf("  %s: %s\n", undo ? "undone" : "redone", label);
        return 1;
    }
    if (util_streq_nocase(cmd, "reset")) {
        if (!session_reset(s, err, errlen)) return 0;
        printf("  original image restored\n");
        return 1;
    }
    if (util_streq_nocase(cmd, "info") || util_streq_nocase(cmd, "stats")) {
        if (!need_image(s, err, errlen)) return 0;
        print_info(s);
        return 1;
    }
    if (util_streq_nocase(cmd, "view")) {
        long cols = 72;
        if (!need_image(s, err, errlen)) return 0;
        if (ntok > 1 && (!util_parse_int(tok[1], &cols) || cols < 16 || cols > 400)) {
            set_error(err, errlen, "usage: view [COLS 16..400]");
            return 0;
        }
        viewer_ascii(s->current, (int)cols);
        return 1;
    }
    if (util_streq_nocase(cmd, "histogram")) {
        Histogram h;
        if (!need_image(s, err, errlen)) return 0;
        histogram_compute(s->current, &h);
        viewer_histogram(&h, 64, 10);
        if (ntok > 1) {
            rest_of_line(line, arg, sizeof arg, NULL);
            if (!histogram_save_csv(h.counts, arg, "imgproc histogram (256 bins, 0..255 range)", err, errlen)) {
                return 0;
            }
            history_log(&s->history, "histogram exported to %s", arg);
            printf("  histogram written to %s\n", arg);
        }
        return 1;
    }
    if (util_streq_nocase(cmd, "step")) {
        static const char *const actions[] = {"edit", "delete", "up", "down", "toggle"};
        long index;
        int action;
        Op replacement;
        if (ntok >= 3 && util_parse_int(tok[1], &index) && index > 0) {
            for (action = 0; action <= STEP_TOGGLE; action++) {
                if (!util_streq_nocase(tok[2], actions[action])) continue;
                if (action == STEP_EDIT) {
                    if (!op_parse_tokens(tok+3, ntok-3, &replacement, err, errlen)) return 0;
                } else if (ntok != 3) break;
                return session_edit(s, (size_t)index, (StepAction)action,
                                    action == STEP_EDIT ? &replacement : NULL, err, errlen);
            }
        }
        set_error(err, errlen, "usage: step N edit OP [PARAMS] or step N up/down/delete/toggle");
        return 0;
    }
    if (util_streq_nocase(cmd, "history")) {
        if (ntok > 1) {
            rest_of_line(line, arg, sizeof arg, NULL);
            if (!history_export(&s->history, arg, s->dirty ? NULL : s->last_saved, err, errlen)) return 0;
            printf("  history written to %s\n", arg);
        } else {
            viewer_history(&s->history);
        }
        return 1;
    }
    if (util_streq_nocase(cmd, "compare")) {
        if (!need_image(s, err, errlen)) return 0;
        rest_of_line(line, arg, sizeof arg, NULL);
        return cmd_compare(s, arg, err, errlen);
    }
    if (util_streq_nocase(cmd, "diff")) {
        long amp = 1;
        Image *d;
        int ok;
        if (!need_image(s, err, errlen)) return 0;
        if (ntok < 2 || ntok > 3 || (ntok == 3 && (!util_parse_int(tok[2], &amp) || amp < 1 || amp > 100))) {
            set_error(err, errlen, "usage: diff PATH [AMPLIFY 1..100]");
            return 0;
        }
        d = intensity_abs_diff(s->original, s->current, (int)amp, err, errlen);
        if (d == NULL) return 0;
        ok = pgm_save(d, tok[1], PGM_FORMAT_P2, err, errlen);
        image_free(d);
        if (ok) {
            printf("  |current - original| x%ld written to %s\n", amp, tok[1]);
            history_log(&s->history, "diff image saved to %s", tok[1]);
        }
        return ok;
    }
    if (util_streq_nocase(cmd, "lbp_hist")) {
        double hist[256];
        LbpMode mode = LBP_BASIC;
        size_t used;
        if (!need_image(s, err, errlen)) return 0;
        if (ntok < 2 || (ntok > 2 && !parse_lbp_mode(tok[2], &mode))) {
            set_error(err, errlen, "usage: lbp_hist CSV [basic|ri|uniform]");
            return 0;
        }
        used = lbp_histogram(s->current, mode, hist, err, errlen);
        if (used == 0) return 0;
        if (!normhist_save_csv(hist, tok[1], "normalised LBP histogram (border pixels excluded)", err, errlen)) {
            return 0;
        }
        printf("  LBP histogram (%s, %lu interior pixels) written to %s\n", lbp_mode_name(mode),
               (unsigned long)used, tok[1]);
        history_log(&s->history, "lbp_hist %s (%s)", tok[1], lbp_mode_name(mode));
        return 1;
    }
    if (util_streq_nocase(cmd, "lbp_compare")) {
        LbpMode mode = LBP_BASIC;
        LbpDistance dist = LBP_DIST_L1;
        if (!need_image(s, err, errlen)) return 0;
        if (ntok < 2 || (ntok > 2 && !parse_lbp_mode(tok[2], &mode)) ||
            (ntok > 3 && !parse_lbp_dist(tok[3], &dist))) {
            set_error(err, errlen, "usage: lbp_compare PATH [basic|ri|uniform] [l1|chi2|inter]");
            return 0;
        }
        return cmd_lbp_compare(s, tok[1], mode, dist, err, errlen);
    }
    if (util_streq_nocase(cmd, "canny_stages")) {
        double sg, lo, hi;
        if (!need_image(s, err, errlen)) return 0;
        if (ntok != 5 || !util_parse_double(tok[1], &sg) || !util_parse_double(tok[2], &lo) ||
            !util_parse_double(tok[3], &hi)) {
            set_error(err, errlen, "usage: canny_stages SIGMA LOW HIGH PREFIX");
            return 0;
        }
        return cmd_canny_stages(s, sg, lo, hi, tok[4], err, errlen);
    }
    if (util_streq_nocase(cmd, "mkdir")) {
        rest_of_line(line, arg, sizeof arg, NULL);
        if (arg[0] == '\0' || !util_mkdir(arg)) {
            set_error(err, errlen, "cannot create directory '%s'", arg);
            return 0;
        }
        return 1;
    }
    if (util_streq_nocase(cmd, "echo")) {
        rest_of_line(line, arg, sizeof arg, NULL);
        printf("  %s\n", arg);
        return 1;
    }
    if (util_streq_nocase(cmd, "help") || util_streq_nocase(cmd, "ops")) {
        command_print_help();
        return 1;
    }

    /* otherwise: an image operation */
    {
        Op op;
        char text[128];
        if (!op_parse_tokens(tok, ntok, &op, err, errlen)) {
            return 0;
        }
        if (!need_image(s, err, errlen)) return 0;
        if (!session_apply(s, &op, err, errlen)) {
            return 0;
        }
        if (ctx == NULL || ctx->verbose) {
            op_format(&op, text, sizeof text);
            printf("  applied: %-28s -> %dx%d  (%.2f ms)\n", text, s->current->width,
                   s->current->height, s->last_op_seconds * 1000.0);
        }
        return 1;
    }
}

int script_run_file(Session *s, const char *path, ScriptContext *ctx,
                    char *err, size_t errlen)
{
    FILE *f = fopen(path, "r");
    char line[LINE_LEN];
    int lineno = 0;
    if (f == NULL) {
        set_error(err, errlen, "cannot open script '%s'", path);
        return 0;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        char msg[ERR_LEN];
        lineno++;
        if (strchr(line, '\n') == NULL && !feof(f)) {
            set_error(err, errlen, "%s:%d: line too long", path, lineno);
            fclose(f);
            return 0;
        }
        util_trim(line);
        if (line[0] == '\0' || line[0] == '#') {
            continue;
        }
        if (ctx == NULL || ctx->verbose) {
            printf("[%s:%d] %s\n", path, lineno, line);
        }
        if (!command_execute(s, line, ctx, msg, sizeof msg)) {
            set_error(err, errlen, "%s:%d: %s", path, lineno, msg);
            fclose(f);
            return 0;
        }
    }
    fclose(f);
    return 1;
}

int batch_run(const char *script, const char *outdir, char **files, int nfiles)
{
    int i, done = 0;
    if (!util_file_exists(script)) {
        fprintf(stderr, "error: cannot open script '%s'\n", script);
        return 0;
    }
    if (!util_mkdir(outdir)) {
        fprintf(stderr, "error: cannot create output directory '%s'\n", outdir);
        return 0;
    }
    for (i = 0; i < nfiles; i++) {
        Session s;
        ScriptContext ctx;
        char err[ERR_LEN], name[256], out[PATH_LEN], fname[300], hist[PATH_LEN];
        session_init(&s);
        script_context_init(&ctx);
        util_basename_noext(files[i], name, sizeof name);
        ctx.batch = 1;
        ctx.in_path = files[i];
        ctx.name = name;
        ctx.outdir = outdir;
        printf("\n=== batch %d/%d: %s ===\n", i + 1, nfiles, files[i]);
        if (!session_load(&s, files[i], err, sizeof err)) {
            fprintf(stderr, "  skipped: %s\n", err);
            session_free(&s);
            continue;
        }
        if (!script_run_file(&s, script, &ctx, err, sizeof err)) {
            fprintf(stderr, "  failed: %s\n", err);
            session_free(&s);
            continue;
        }
        snprintf(fname, sizeof fname, "%s_out.pgm", name);
        util_path_join(out, sizeof out, outdir, fname);
        if (!session_save(&s, out, PGM_FORMAT_P2, err, sizeof err)) {
            fprintf(stderr, "  failed to save: %s\n", err);
            session_free(&s);
            continue;
        }
        snprintf(fname, sizeof fname, "%s_history.txt", name);
        util_path_join(hist, sizeof hist, outdir, fname);
        if (!history_export(&s.history, hist, s.dirty ? NULL : s.last_saved, err, sizeof err)) {
            fprintf(stderr, "  warning: %s\n", err);
        }
        printf("  -> %s (history: %s)\n", out, hist);
        done++;
        session_free(&s);
    }
    printf("\nBatch finished: %d of %d file(s) processed.\n", done, nfiles);
    return done;
}
