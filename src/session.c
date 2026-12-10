/*
 * session.c - Session state, undo/redo and history bookkeeping.
 */
#include "session.h"
#include "metrics.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void entry_clear(UndoEntry *e)
{
    image_free(e->image);
    e->image = NULL;
    sl_free(&e->pipeline);
    e->label[0] = '\0';
}

static void stack_clear(UndoEntry *stack, int *count)
{
    int i;
    for (i = 0; i < *count; i++) {
        entry_clear(&stack[i]);
    }
    *count = 0;
}

/* Push (image, pipeline, label) onto a stack, dropping the oldest entry
 * when full. Ownership of img passes to the stack on success. */
static int stack_push(UndoEntry *stack, int *count, Image *img,
                      const StringList *pipeline, const char *label)
{
    UndoEntry *e;
    if (*count == UNDO_LEVELS) {
        entry_clear(&stack[0]);
        memmove(&stack[0], &stack[1], (UNDO_LEVELS - 1) * sizeof(UndoEntry));
        (*count)--;
        sl_init(&stack[*count].pipeline);
        stack[*count].image = NULL;
    }
    e = &stack[*count];
    sl_init(&e->pipeline);
    if (!sl_copy(&e->pipeline, pipeline)) {
        sl_free(&e->pipeline);
        return 0;
    }
    e->image = img;
    snprintf(e->label, sizeof e->label, "%s", label);
    (*count)++;
    return 1;
}

void session_init(Session *s)
{
    memset(s, 0, sizeof *s);
    history_init(&s->history);
    s->format = PGM_FORMAT_P2;
}

void session_free(Session *s)
{
    image_free(s->original);
    image_free(s->current);
    stack_clear(s->undo, &s->undo_count);
    stack_clear(s->redo, &s->redo_count);
    history_free(&s->history);
    s->original = NULL;
    s->current = NULL;
    s->filename[0] = '\0';
    s->dirty = 0;
}

int session_has_image(const Session *s)
{
    return s->current != NULL;
}

int session_set_image(Session *s, Image *img, const char *label, char *err, size_t errlen)
{
    Image *copy = image_clone(img);
    if (copy == NULL) {
        image_free(img);
        set_error(err, errlen, "out of memory");
        return 0;
    }
    image_free(s->original);
    image_free(s->current);
    stack_clear(s->undo, &s->undo_count);
    stack_clear(s->redo, &s->redo_count);
    s->original = img;
    s->current = copy;
    snprintf(s->filename, sizeof s->filename, "%s", label);
    s->last_saved[0] = '\0';
    s->dirty = 0;
    history_start(&s->history, label);
    return 1;
}

int session_load(Session *s, const char *path, char *err, size_t errlen)
{
    PgmFormat fmt = PGM_FORMAT_P2;
    Image *img = pgm_load(path, &fmt, err, errlen);
    if (img == NULL) {
        return 0;   /* the existing session stays untouched */
    }
    if (!session_set_image(s, img, path, err, errlen)) {
        return 0;
    }
    s->format = fmt;
    return 1;
}

int session_apply(Session *s, const Op *op, char *err, size_t errlen)
{
    char text[128];
    Image *result;
    double t0;
    int ew, eh;
    if (!session_has_image(s)) {
        set_error(err, errlen, "no image loaded");
        return 0;
    }
    t0 = timer_seconds();
    result = op_apply(s->current, op, err, errlen);
    s->last_op_seconds = timer_seconds() - t0;
    if (result == NULL) {
        return 0;   /* current image unchanged */
    }
    op_format(op, text, sizeof text);
    /* run-time check that the result has the size the operation must give */
    if (op_expected_size(op, s->current, &ew, &eh) &&
        (result->width != ew || result->height != eh)) {
        set_error(err, errlen, "internal error: '%s' produced a %dx%d image, expected %dx%d; "
                  "result discarded", text, result->width, result->height, ew, eh);
        image_free(result);
        return 0;
    }
    if (!stack_push(s->undo, &s->undo_count, s->current, &s->history.pipeline, text)) {
        image_free(result);
        set_error(err, errlen, "out of memory recording undo information");
        return 0;
    }
    if (!sl_push(&s->history.pipeline, text)) {
        /* roll back the undo push */
        UndoEntry *e = &s->undo[--s->undo_count];
        sl_free(&e->pipeline);
        e->image = NULL;
        image_free(result);
        set_error(err, errlen, "out of memory recording history");
        return 0;
    }
    s->current = result;
    stack_clear(s->redo, &s->redo_count);
    history_log(&s->history, "%s", text);
    s->dirty = 1;
    return 1;
}

int session_undo(Session *s, char *label_out, size_t n, char *err, size_t errlen)
{
    UndoEntry *e;
    if (s->undo_count == 0) {
        set_error(err, errlen, "nothing to undo");
        return 0;
    }
    e = &s->undo[s->undo_count - 1];
    /* move the current state to the redo stack */
    if (!stack_push(s->redo, &s->redo_count, s->current, &s->history.pipeline, e->label)) {
        set_error(err, errlen, "out of memory");
        return 0;
    }
    s->current = e->image;
    e->image = NULL;
    if (!sl_copy(&s->history.pipeline, &e->pipeline)) {
        set_error(err, errlen, "out of memory restoring history");
    }
    if (label_out != NULL) {
        snprintf(label_out, n, "%s", e->label);
    }
    history_log(&s->history, "undo (reverted: %s)", e->label);
    entry_clear(e);
    s->undo_count--;
    s->dirty = 1;
    return 1;
}

int session_redo(Session *s, char *label_out, size_t n, char *err, size_t errlen)
{
    UndoEntry *e;
    if (s->redo_count == 0) {
        set_error(err, errlen, "nothing to redo");
        return 0;
    }
    e = &s->redo[s->redo_count - 1];
    if (!stack_push(s->undo, &s->undo_count, s->current, &s->history.pipeline, e->label)) {
        set_error(err, errlen, "out of memory");
        return 0;
    }
    s->current = e->image;
    e->image = NULL;
    if (!sl_copy(&s->history.pipeline, &e->pipeline)) {
        set_error(err, errlen, "out of memory restoring history");
    }
    if (label_out != NULL) {
        snprintf(label_out, n, "%s", e->label);
    }
    history_log(&s->history, "redo (re-applied: %s)", e->label);
    entry_clear(e);
    s->redo_count--;
    s->dirty = 1;
    return 1;
}

int session_reset(Session *s, char *err, size_t errlen)
{
    Image *copy;
    if (!session_has_image(s)) {
        set_error(err, errlen, "no image loaded");
        return 0;
    }
    copy = image_clone(s->original);
    if (copy == NULL) {
        set_error(err, errlen, "out of memory");
        return 0;
    }
    if (!stack_push(s->undo, &s->undo_count, s->current, &s->history.pipeline, "reset")) {
        image_free(copy);
        set_error(err, errlen, "out of memory");
        return 0;
    }
    s->current = copy;
    sl_clear(&s->history.pipeline);
    stack_clear(s->redo, &s->redo_count);
    history_log(&s->history, "reset (restored original)");
    s->dirty = 1;
    return 1;
}

int session_save(Session *s, const char *path, PgmFormat format, char *err, size_t errlen)
{
    if (!session_has_image(s)) {
        set_error(err, errlen, "no image loaded");
        return 0;
    }
    if (!pgm_save(s->current, path, format, err, errlen)) {
        return 0;
    }
    snprintf(s->last_saved, sizeof s->last_saved, "%s%s", path, format == PGM_FORMAT_P5 ? " p5" : "");
    history_log(&s->history, "save %s (%s)", path, format == PGM_FORMAT_P5 ? "P5" : "P2");
    s->dirty = 0;
    return 1;
}
