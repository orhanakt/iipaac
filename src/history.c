/*
 * history.c - Operation history lists and export.
 */
#include "history.h"
#include "util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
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
        char **grown = (char **)realloc(sl->items, cap * sizeof(char *));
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
    h->source[0] = '\0';
    sl_init(&h->pipeline);
    sl_init(&h->log);
}

void history_free(History *h)
{
    sl_free(&h->pipeline);
    sl_free(&h->log);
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

void history_print(const History *h)
{
    size_t i;
    printf("  Effective pipeline (%lu operation%s):\n    Load image (%s)",
           (unsigned long)h->pipeline.count, h->pipeline.count == 1 ? "" : "s",
           h->source[0] ? h->source : "none");
    for (i = 0; i < h->pipeline.count; i++) {
        printf(" -> %s", h->pipeline.items[i]);
        if ((i + 1) % 4 == 0 && i + 1 < h->pipeline.count) {
            printf("\n   ");
        }
    }
    printf("\n\n  Full session log (%lu entr%s):\n",
           (unsigned long)h->log.count, h->log.count == 1 ? "y" : "ies");
    for (i = 0; i < h->log.count; i++) {
        printf("    %3lu. %s\n", (unsigned long)(i + 1), h->log.items[i]);
    }
}

int history_export(const History *h, const char *path, const char *last_saved,
                   char *err, size_t errlen)
{
    FILE *f;
    size_t i;
    int ok = 1;
    char stamp[64];
    time_t now = time(NULL);
    struct tm *tmv = localtime(&now);

    if (tmv != NULL) {
        strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", tmv);
    } else {
        snprintf(stamp, sizeof stamp, "unknown time");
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
        fprintf(f, " -> %s", h->pipeline.items[i]);
    }
    if (last_saved != NULL && *last_saved != '\0') {
        fprintf(f, " -> save");
    }
    fprintf(f, "\n#\n# ---- Effective pipeline (original -> current image) ----\n");
    if (h->source[0] != '\0') {
        fprintf(f, "load %s\n", h->source);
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
    if (fclose(f) != 0) {
        ok = 0;
    }
    if (!ok) {
        set_error(err, errlen, "write error while saving '%s'", path);
        return 0;
    }
    return 1;
}
