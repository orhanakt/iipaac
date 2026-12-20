/*
 * history.h - Reproducible operation history.
 *
 * Two lists are kept:
 *   pipeline - the EFFECTIVE sequence of operations that turns the
 *              loaded original into the current image. Undo removes the
 *              last entry, redo re-adds it, reset clears it. Replaying
 *              the pipeline reproduces the current image exactly.
 *   log      - the full chronological session log (load, operations,
 *              undo, redo, reset, save, exports ...).
 * The exported history file is a valid operation script: the pipeline
 * lines are commands and the log is written as '#' comments, so the
 * file can be replayed with  imgproc --script history.txt
 */
#ifndef HISTORY_H
#define HISTORY_H

#include <stddef.h>
#include "image.h"

typedef struct {
    char **items;
    size_t count;
    size_t capacity;
} StringList;

void sl_init(StringList *sl);
void sl_free(StringList *sl);
void sl_clear(StringList *sl);
int sl_push(StringList *sl, const char *text);      /* 1 on success */
int sl_pop(StringList *sl);                          /* 1 if removed */
int sl_copy(StringList *dst, const StringList *src); /* dst must be initialised */
const char *sl_last(const StringList *sl);

typedef struct {
    const Image *original; /* borrowed from session until history_free */
    char source[1024];   /* file the current original came from */
    StringList pipeline;
    StringList log;
} History;

void history_init(History *h);
void history_free(History *h);

/* Start a new history for a freshly loaded image. */
int history_start(History *h, const char *source);

/* Append to the session log (printf-style). */
int history_log(History *h, const char *fmt, ...);

/* Readable description of one pipeline step, e.g. "median 3" ->
 * "median filter, 3x3" (the command itself if it cannot be parsed). */
void history_describe_step(const char *command, char *buf, size_t n);

/* Export as a replayable script with the session log as comments. */
int history_export(const History *h, const char *path, const char *last_saved,
                   char *err, size_t errlen);

#endif
