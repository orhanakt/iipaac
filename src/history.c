/*
 * history.c - Operation history lists and export.
 */
#include "history.h"
#include "image_io.h"
#include "ops.h"
#include "util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "memcheck.h"
#include <string.h>
#include <time.h>

void sl_init(StringList *sl)
{
    sl->items = NULL;
    sl->count = 0;
    sl->capacity = 0;
}

void sl_clear(StringList *sl)
{
    size_t i;
    for (i = 0; i < sl->count; i++) {
        free(sl->items[i]);
    }
    sl->count = 0;
}

void sl_free(StringList *sl)
{
    sl_clear(sl);
    free(sl->items);
    sl_init(sl);
}

int sl_push(StringList *sl, const char *text)
{
    char *copy;
    if (sl->count == sl->capacity) {
        size_t cap = sl->capacity == 0 ? 8 : sl->capacity * 2;
        char **grown = (char **)mem_resize(sl->items, cap * sizeof(char *));
        if (grown == NULL) {
            return 0;
        }
        sl->items = grown;
        sl->capacity = cap;
    }
    copy = util_strdup(text);
    if (copy == NULL) {
        return 0;
    }
    sl->items[sl->count++] = copy;
    return 1;
}

int sl_pop(StringList *sl)
{
    if (sl->count == 0) {
        return 0;
    }
    free(sl->items[--sl->count]);
    return 1;
}

int sl_copy(StringList *dst, const StringList *src)
{
    size_t i;
    sl_clear(dst);
    for (i = 0; i < src->count; i++) {
        if (!sl_push(dst, src->items[i])) {
            sl_clear(dst);
            return 0;
        }
    }
    return 1;
}

const char *sl_last(const StringList *sl)
{
    return sl->count > 0 ? sl->items[sl->count - 1] : NULL;
}

void history_init(History *h)
{
    h->original = NULL;
    h->source[0] = '\0';
    sl_init(&h->pipeline);
    sl_init(&h->log);
}

void history_free(History *h)
{
    sl_free(&h->pipeline);
    sl_free(&h->log);
    h->original = NULL;
    h->source[0] = '\0';
}

int history_start(History *h, const char *source)
{
    sl_clear(&h->pipeline);
    sl_clear(&h->log);
    snprintf(h->source, sizeof h->source, "%s", source != NULL ? source : "");
    return history_log(h, "load %s", h->source);
}

int history_log(History *h, const char *fmt, ...)
{
    char buf[LINE_LEN];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    buf[sizeof buf - 1] = '\0';
    return sl_push(&h->log, buf);
}

void history_describe_step(const char *command, char *buf, size_t n)
{
    Op op;
    if (op_parse_line(command, &op, NULL, 0)) {
        op_describe(&op, buf, n);
    } else {
        snprintf(buf, n, "%s", command);
    }
}

int history_export(const History *h, const char *path, const char *last_saved,
                   char *err, size_t errlen)
{
    FILE *f;
    size_t i;
    int ok = 1;
    char backup[PATH_LEN];
    const char *source = h->source;
    char stamp[64];
    time_t now = time(NULL);
    struct tm *tmv = localtime(&now);

    if (tmv != NULL) {
        strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", tmv);
    } else {
        snprintf(stamp, sizeof stamp, "unknown time");
    }
    /* A Save over the input changes the meaning of "load". Keep the actual
       original beside the exported script when the source has changed. */
    if (h->original) {
        Image *disk = pgm_load(source, NULL, NULL, 0);
        int changed = !disk || !image_equal(disk,h->original);
        image_free(disk);
        if (util_streq_nocase(path,source)) {
            set_error(err,errlen,"choose a history file different from the input image");
            return 0;
        }
        if (changed) {
            for (i = 0; ; ++i) {
                int len = snprintf(backup,sizeof backup,"%s.source%lu.pgm",path,(unsigned long)i);
                if (len < 0 || len >= LINE_LEN-10 || i >= 10000) {
                    set_error(err,errlen,"choose a shorter or different history path");
                    return 0;
                }
                if (!util_file_exists(backup)) {
                    if (!pgm_snapshot(h->original,backup,err,errlen)) return 0;
                    break;
                }
                disk = pgm_load(backup,NULL,NULL,0);
                changed = !disk || !image_equal(disk,h->original);
                image_free(disk);
                if (!changed) break;
            }
            source = backup;
        }
    }
    f = fopen(path, "w");
    if (f == NULL) {
        set_error(err, errlen, "cannot create '%s'", path);
        return 0;
    }
    if (fprintf(f, "# imgproc operation history (CS3005 Project 1)\n") < 0) ok = 0;
    fprintf(f, "# Exported: %s\n", stamp);
    fprintf(f, "# This file is a valid operation script. Replay it with:\n");
    fprintf(f, "#     imgproc --script %s\n#\n", path);
    fprintf(f, "# Readable form:\n#   Load image");
    for (i = 0; i < h->pipeline.count; i++) {
        char step[160];
        history_describe_step(h->pipeline.items[i], step, sizeof step);
        fprintf(f, " -> %s", step);
        if ((i + 1) % 3 == 0 && i + 1 < h->pipeline.count) {
            fprintf(f, "\n#  ");
        }
    }
    if (last_saved != NULL && *last_saved != '\0') {
        fprintf(f, " -> save");
    }
    fprintf(f, "\n#\n# ---- Effective pipeline (original -> current image) ----\n");
    if (source[0] != '\0') {
        fprintf(f, strchr(source, '#') ? "load \"%s\"\n" : "load %s\n", source);
    }
    for (i = 0; i < h->pipeline.count; i++) {
        fprintf(f, "%s\n", h->pipeline.items[i]);
    }
    if (last_saved != NULL && *last_saved != '\0') {
        fprintf(f, "save %s\n", last_saved);
    }
    fprintf(f, "#\n# ---- Full chronological session log ----\n");
    for (i = 0; i < h->log.count; i++) {
        if (fprintf(f, "# %3lu. %s\n", (unsigned long)(i + 1), h->log.items[i]) < 0) {
            ok = 0;
        }
    }
    if (!util_close_checked(f)) {   /* catches a failed fprintf anywhere above */
        ok = 0;
    }
    if (!ok) {
        set_error(err, errlen, "write error while saving '%s'", path);
        return 0;
    }
    return 1;
}
