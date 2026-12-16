/*
 * session.h - Processing session: original image, current working image,
 * multi-level undo/redo stacks and the operation history.
 *
 * Guarantees:
 *   - the original image is never modified (reset copies it back);
 *   - an operation is computed into a NEW image; only on success does it
 *     replace the current image, so a failed operation leaves the current
 *     image unchanged;
 *   - every undo entry stores the image AND the pipeline as it was, so
 *     undo/redo/reset keep the history exactly consistent.
 */
#ifndef SESSION_H
#define SESSION_H

#include <stddef.h>
#include "history.h"
#include "image.h"
#include "image_io.h"
#include "ops.h"

#define UNDO_LEVELS 32

typedef struct {
    Image *image;          /* image before the action        */
    StringList pipeline;   /* pipeline before the action     */
    char label[128];       /* action description ("median 3") */
} UndoEntry;

typedef struct {
    Image *original;                 /* as loaded (never modified)  */
    Image *current;                  /* working image               */
    char filename[1024];             /* file the original came from */
    char last_saved[1024];           /* last save target            */
    PgmFormat format;                /* format of the loaded file   */
    int dirty;                       /* unsaved changes?            */
    UndoEntry undo[UNDO_LEVELS];
    int undo_count;
    UndoEntry redo[UNDO_LEVELS];
    int redo_count;
    History history;
    double last_op_seconds;          /* duration of last operation  */
} Session;

void session_init(Session *s);
void session_free(Session *s);

int session_has_image(const Session *s);

/* Load a file. On failure the current session is left unchanged. */
int session_load(Session *s, const char *path, char *err, size_t errlen);

/* Adopt an image created in memory (takes ownership). */
int session_set_image(Session *s, Image *img, const char *label, char *err, size_t errlen);

/* Apply an operation to the current image. */
int session_apply(Session *s, const Op *op, char *err, size_t errlen);

/* One-based step numbers. All changes replay from the original and commit atomically. */
typedef enum { STEP_EDIT, STEP_REMOVE, STEP_UP, STEP_DOWN, STEP_TOGGLE } StepAction;
int session_edit(Session *s, size_t step, StepAction action, const Op *replacement, char *err, size_t n);
int session_append(Session *s, const Op *ops, int count, char *err, size_t n);

int session_undo(Session *s, char *label_out, size_t n, char *err, size_t errlen);
int session_redo(Session *s, char *label_out, size_t n, char *err, size_t errlen);

/* Restore the original image (itself undoable). */
int session_reset(Session *s, char *err, size_t errlen);

/* Save the current image. */
int session_save(Session *s, const char *path, PgmFormat format, char *err, size_t errlen);

#endif
