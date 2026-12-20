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

/* The stack takes ownership of both objects. No allocation during commit. */
static void stack_push(UndoEntry *stack, int *count, Image *img, StringList *steps, const char *label)
{
    UndoEntry *e;
    if (*count == UNDO_LEVELS) {
        entry_clear(&stack[0]);
        memmove(stack, stack + 1, (UNDO_LEVELS - 1) * sizeof *stack);
        (*count)--;
    }
    e = &stack[(*count)++];
    e->image = img;
    e->pipeline = *steps;
    sl_init(steps);
    snprintf(e->label, sizeof e->label, "%s", label);
}

static void commit(Session *s, Image *result, StringList *steps, const char *label)
{
    stack_push(s->undo, &s->undo_count, s->current, &s->history.pipeline, label);
    s->history.pipeline = *steps;
    sl_init(steps);
    s->current = result;
    stack_clear(s->redo, &s->redo_count);
    s->dirty = 1;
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
    History fresh;
    Image *copy = image_clone(img);
    if (copy == NULL) {
        image_free(img);
        set_error(err, errlen, "out of memory");
        return 0;
    }
    history_init(&fresh);
    if (!history_start(&fresh, label)) {
        image_free(copy);
        image_free(img);
        history_free(&fresh);
        set_error(err, errlen, "out of memory starting history");
        return 0;
    }
    session_free(s);
    s->history = fresh;
    s->original = img;
    s->history.original = img;
    s->current = copy;
    snprintf(s->filename, sizeof s->filename, "%s", label);
    s->last_saved[0] = '\0';
    s->dirty = 0;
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
    {
        StringList next;
        sl_init(&next);
        if (!sl_copy(&next, &s->history.pipeline) || !sl_push(&next, text) ||
            !history_log(&s->history, "%s", text)) {
            sl_free(&next);
            image_free(result);
            set_error(err, errlen, "out of memory recording history");
            return 0;
        }
        commit(s, result, &next, text);
    }
    return 1;
}

/* On success commit consumes the new list and image. A failed replay leaves
 * even the redo stack intact. Lines beginning with "# off " replay as comments. */
static int rebuild(Session *s, StringList *steps, const char *label, char *err, size_t n)
{
    Image *work = image_clone(s->original);
    size_t i;
    if (!work) {
        set_error(err, n, "out of memory rebuilding pipeline");
        return 0;
    }
    for (i = 0; i < steps->count; i++) {
        Op op;
        Image *next;
        char why[ERR_LEN] = "";
        if (steps->items[i][0] == '#') continue;
        next = op_parse_line(steps->items[i], &op, why, sizeof why)
             ? op_apply(work, &op, why, sizeof why) : NULL;
        image_free(work);
        if (!next) {
            set_error(err, n, "step %lu: %s", (unsigned long)i+1, why);
            return 0;
        }
        work = next;
    }
    if (!history_log(&s->history, "%s", label)) {
        image_free(work);
        set_error(err, n, "out of memory logging changes");
        return 0;
    }
    commit(s, work, steps, label);
    return 1;
}

int session_edit(Session *s, size_t step, StepAction action, const Op *replacement, char *err, size_t n)
{
    StringList *old = &s->history.pipeline, next;
    size_t i, index, other;
    char label[128], text[160];
    static const char *const names[] = {"edit", "delete", "move up", "move down", "toggle"};
    int ok;
    if (!step || step > old->count || (action == STEP_UP && step == 1) ||
        (action == STEP_DOWN && step == old->count) || (action == STEP_EDIT && !replacement) ||
        (int)action < 0 || action > STEP_TOGGLE) {
        set_error(err, n, "select a valid operation and position");
        return 0;
    }
    index = step - 1;
    other = action == STEP_UP ? index-1 : action == STEP_DOWN ? index+1 : index;
    sl_init(&next);
    for (i = 0; i < old->count; i++) {
        const char *cmd = old->items[i == index ? other : i == other ? index : i];
        if (i == index && action == STEP_REMOVE) continue;
        if (i == index && action == STEP_EDIT) {
            op_format(replacement, text, sizeof text);
            cmd = text;
        }
        if (i == index && action == STEP_TOGGLE) {
            if (!strncmp(cmd, "# off ", 6)) cmd += 6;
            else {
                size_t len = strlen(cmd);
                if (len > sizeof text - sizeof "# off ") {
                    sl_free(&next);
                    set_error(err, n, "step is too long to disable without losing its parameters");
                    return 0;
                }
                memcpy(text, "# off ", sizeof "# off " - 1);
                memcpy(text + sizeof "# off " - 1, cmd, len + 1);
                cmd = text;
            }
        }
        if (!sl_push(&next, cmd)) {
            sl_free(&next);
            set_error(err, n, "out of memory editing pipeline");
            return 0;
        }
    }
    snprintf(label, sizeof label, "%s step %lu: %.80s", names[action], (unsigned long)step,
             action == STEP_EDIT ? text : old->items[index]);
    ok = rebuild(s, &next, label, err, n);
    sl_free(&next);
    return ok;
}

/* A lab selection is one undoable action, even when it adds noise and filters it. */
int session_append(Session *s, const Op *ops, int count, char *err, size_t n)
{
    StringList next;
    char text[128], label[128];
    int i, ok;
    if (!s->original || !ops || count < 1) {
        set_error(err, n, "load an image and choose a result");
        return 0;
    }
    sl_init(&next);
    if (!sl_copy(&next, &s->history.pipeline)) goto oom;
    for (i = 0; i < count; i++) {
        op_format(&ops[i], text, sizeof text);
        if (!sl_push(&next, text)) goto oom;
    }
    snprintf(label, sizeof label, "Lab: %.50s%s%.50s", next.items[next.count-count],
             count > 1 ? " -> " : "", count > 1 ? text : "");
    ok = rebuild(s, &next, label, err, n);
    sl_free(&next);
    return ok;
oom:
    sl_free(&next);
    set_error(err, n, "out of memory extending pipeline");
    return 0;
}

static int restore(Session *s, int undo, char *label_out, size_t n, char *err, size_t errlen)
{
    int *count = undo ? &s->undo_count : &s->redo_count;
    UndoEntry *e;
    if (*count == 0) {
        set_error(err, errlen, undo ? "nothing to undo" : "nothing to redo");
        return 0;
    }
    e = &(undo ? s->undo : s->redo)[*count - 1];
    if (!history_log(&s->history, undo ? "undo (reverted: %s)" : "redo (re-applied: %s)", e->label)) {
        set_error(err, errlen, "out of memory recording history");
        return 0;
    }
    stack_push(undo ? s->redo : s->undo, undo ? &s->redo_count : &s->undo_count,
               s->current, &s->history.pipeline, e->label);
    s->current = e->image;
    s->history.pipeline = e->pipeline;
    if (label_out != NULL) snprintf(label_out, n, "%s", e->label);
    memset(e, 0, sizeof *e);
    (*count)--;
    s->dirty = 1;
    return 1;
}

int session_undo(Session *s, char *label_out, size_t n, char *err, size_t errlen)
{
    return restore(s, 1, label_out, n, err, errlen);
}

int session_redo(Session *s, char *label_out, size_t n, char *err, size_t errlen)
{
    return restore(s, 0, label_out, n, err, errlen);
}

int session_reset(Session *s, char *err, size_t errlen)
{
    StringList empty;
    Image *copy;
    if (!session_has_image(s)) {
        set_error(err, errlen, "no image loaded");
        return 0;
    }
    sl_init(&empty);
    copy = image_clone(s->original);
    if (!copy || !history_log(&s->history, "reset (restored original)")) {
        image_free(copy);
        set_error(err, errlen, "out of memory");
        return 0;
    }
    commit(s, copy, &empty, "reset");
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
    snprintf(s->last_saved, sizeof s->last_saved, strchr(path, '#') ? "\"%s\"%s" : "%s%s", path, format == PGM_FORMAT_P5 ? " p5" : "");
    history_log(&s->history, "save %s (%s)", path, format == PGM_FORMAT_P5 ? "P5" : "P2");
    s->dirty = 0;
    return 1;
}
