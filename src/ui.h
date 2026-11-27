/*
 * ui.h - Interactive console user interface (menus and validated input).
 * All user interaction lives here; processing is delegated to the
 * session / ops / analysis modules.
 */
#ifndef UI_H
#define UI_H

#include "session.h"

/* Validated input helpers. Each returns 1 on success and 0 when the
 * input stream ended (EOF); invalid input is re-prompted. */
int ui_read_line(const char *prompt, char *buf, size_t n);
int ui_read_int(const char *prompt, long min, long max, long *out);
int ui_read_double(const char *prompt, double min, double max, double *out);
int ui_read_int_default(const char *prompt, long min, long max, long def, long *out);
int ui_read_double_default(const char *prompt, double min, double max, double def, double *out);
int ui_confirm(const char *prompt);  /* y/n */

/* Run the interactive main menu. initial_file may be NULL. */
int ui_run(const char *initial_file);

#endif
