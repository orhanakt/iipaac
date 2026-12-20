/*
 * image_io.h - File handling: PGM (P2 ASCII required, P5 binary optional
 * extension) loading and saving, BMP export for viewing in any program,
 * and CSV export of histograms.
 */
#ifndef IMAGE_IO_H
#define IMAGE_IO_H

#include <stddef.h>
#include "image.h"

typedef enum {
    PGM_FORMAT_P2 = 2,   /* ASCII ("plain") PGM  */
    PGM_FORMAT_P5 = 5    /* binary ("raw") PGM   */
} PgmFormat;

/* Load a P2 or P5 PGM file. On failure returns NULL and writes an
 * explanatory message into err. If format_out is not NULL it receives the
 * format of the file that was read. */
Image *pgm_load(const char *path, PgmFormat *format_out, char *err, size_t errlen);

/* Save an image as P2 or P5. Returns 1 on success, 0 on failure (err set). */
int pgm_snapshot(const Image *img, const char *path, char *err, size_t n);
int pgm_save(const Image *img, const char *path, PgmFormat format,
             char *err, size_t errlen);

/* Export as an 8-bit grayscale Windows BMP (viewable everywhere). */
int bmp_save(const Image *img, const char *path, char *err, size_t errlen);

/* Write a 256-bin histogram as CSV: bin,count,normalized,cumulative. */
int histogram_save_csv(const unsigned long counts[256], const char *path,
                       const char *label, char *err, size_t errlen);

/* Write a normalized (double) histogram as CSV: bin,value. */
int normhist_save_csv(const double hist[256], const char *path,
                      const char *label, char *err, size_t errlen);

#endif
