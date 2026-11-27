/*
 * viewer.h - Display helpers (extension: graphical viewer).
 *   - ASCII-art preview in the console (portable);
 *   - on Windows, a real GDI window showing one or two images side by
 *     side (e.g. original vs. current), scaled to fit.
 */
#ifndef VIEWER_H
#define VIEWER_H

#include "image.h"

/* Print an ASCII-art rendering at most `cols` characters wide. */
void viewer_ascii(const Image *img, int cols);

/* 1 if a graphical window is available on this platform. */
int viewer_window_available(void);

/* Open a window showing `left` and (optionally) `right` side by side.
 * Blocks until the window is closed. Returns 0 if not available. */
int viewer_window(const Image *left, const char *left_title,
                  const Image *right, const char *right_title,
                  const char *window_title);

#endif
