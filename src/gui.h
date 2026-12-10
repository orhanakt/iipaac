/*
 * gui.h - Optional graphical interface (Windows):  imgproc --gui [IMAGE]
 *
 * The GUI is a third front end next to the console menu (ui.c) and the
 * command language (script.c). It contains no image processing: every
 * action goes through the same Session functions (session_apply,
 * session_undo/redo/reset, session_load/save) and the same operation table
 * (ops.c) as the menu and scripts, so a pipeline built with the mouse is
 * recorded, undone and replayed exactly like a typed one.
 *
 * The form helpers below contain no Windows code; tests/test_main.c tests
 * them on every platform.
 */
#ifndef GUI_H
#define GUI_H

#include <stddef.h>
#include "ops.h"

#define GUI_MAX_PARAMS 4     /* parameter boxes in the form (crop needs 4) */
#define GUI_LABEL_LEN  32

/* 1 if the graphical interface exists on this platform (Windows). */
int gui_available(void);

/* Open the main window (optionally with an image loaded) and run until it
 * is closed. Returns the program exit code: 0 normally, 1 if the window
 * could not be created, 2 if there is no GUI on this platform. */
int gui_run(const char *initial_path);

/* Example parameter values the form shows when an operation is selected,
 * e.g. "3" for median or "1.4 20 50" for canny ("" = no parameters). */
const char *gui_default_params(OpType type);

/* Labels of the parameter boxes, taken from the operation's usage text:
 * "K SIGMA" -> "K", "SIGMA"; "DEG [EXPAND 0|1] [FILL]" -> "DEG",
 * "EXPAND 0|1", "FILL". Returns the number of labels (= max_params). */
int gui_param_labels(OpType type, char labels[][GUI_LABEL_LEN], int max);

/* Turn the texts of the parameter boxes into an Op with the same parser as
 * scripts (op_parse_tokens). Empty boxes at the end are optional
 * parameters that were left out; an empty box before a filled one is an
 * error. Returns 1 on success, 0 with a message in err. */
int gui_build_op(OpType type, const char *const texts[], int ntexts, Op *op,
                 char *err, size_t errlen);

#endif
