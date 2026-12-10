/*
 * input.h - Validated console input (part of the user-interaction layer).
 *
 * Each reader prints the prompt, reads one line and re-asks until the
 * input is valid. All return 1 on success and 0 when the input stream has
 * ended (EOF), which the menus treat as "quit"; after that, every further
 * call returns 0 immediately.
 */
#ifndef INPUT_H
#define INPUT_H

#include <stddef.h>

/* One line, trimmed; an over-long line is cut to the buffer and the rest
 * of it discarded. */
int input_line(const char *prompt, char *buf, size_t n);

/* Whole number in [min, max]. */
int input_int(const char *prompt, long min, long max, long *out);

/* Whole number in [min, max]; an empty line gives def. */
int input_int_default(const char *prompt, long min, long max, long def, long *out);

/* Number in [min, max] (NaN and text are rejected). */
int input_double(const char *prompt, double min, double max, double *out);

/* Number in [min, max]; an empty line gives def. */
int input_double_default(const char *prompt, double min, double max, double def, double *out);

/* y/yes or n/no; returns 1 for yes. */
int input_confirm(const char *prompt);

/* 1 once standard input has ended. */
int input_eof(void);

#endif
