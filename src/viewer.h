/*
 * viewer.h - Display helpers: every on-screen rendering of images and
 * analysis results lives here, so the processing modules never print.
 * Extension: graphical viewer.
 *   - ASCII-art preview in the console (portable);
 *   - on Windows, a real GDI window showing one or two images side by
 *     side (e.g. original vs. current), scaled to fit.
 */
#ifndef VIEWER_H
#define VIEWER_H

#include "history.h"
#include "image.h"
#include "intensity.h"

/* Print an ASCII-art rendering at most `cols` characters wide. */
void viewer_ascii(const Image *img, int cols);

/* 1 if a graphical window is available on this platform. */
int viewer_window_available(void);

/* Open a window showing `left` and (optionally) `right` side by side.
 * Blocks until the window is closed. Returns 0 if not available. */
int viewer_window(const Image *left, const char *left_title,
                  const Image *right, const char *right_title,
                  const char *window_title);

/* Text bar chart of a 256-bin histogram (grouped into `bars` columns). */
void viewer_histogram(const Histogram *h, int bars, int height);

/* Print the effective pipeline ("Load image -> median 3 -> ...") and the
 * full session log. */
void viewer_history(const History *h);

/* Print the list of operations (optionally only one category). */
void viewer_op_catalog(const char *category);

#ifdef _WIN32
/* Windows only: an 8-bit device-independent bitmap (DIB) copy of an image,
 * made once and painted many times. Shared by the viewer window and the
 * graphical interface (gui.c), so both draw images with the same code. */
typedef struct {
    void *info;              /* BITMAPINFO with a 256-entry gray palette */
    unsigned char *bits;     /* rows padded to a multiple of 4 bytes      */
    int width, height;
} ViewerDib;

/* Fill d from img (d is cleared first). 1 on success, 0 if out of memory. */
int viewer_dib_make(ViewerDib *d, const Image *img);
void viewer_dib_free(ViewerDib *d);

/* Paint d scaled to fit inside the rectangle (x, y, w, h) of the device
 * context `hdc` (an HDC), centred and keeping the aspect ratio. Returns the
 * zoom factor used (1.0 = 100%), 0 if nothing was painted. */
double viewer_dib_paint(const ViewerDib *d, void *hdc, int x, int y, int w, int h);
#endif

#endif
