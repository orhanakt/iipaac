/*
 * image_io.c - PGM / BMP / CSV file handling.
 *
 * PGM loader rules (Netpbm specification, with clear error messages):
 *   - magic number "P2" (ASCII) or "P5" (binary); P1/P3/P4/P6/P7 and
 *     anything else are rejected with an explanation;
 *   - header fields width, height, maxval separated by any whitespace;
 *     '#' starts a comment that runs to the end of the line;
 *   - width/height must be positive and within IMAGE_MAX_DIM, and
 *     width*height must not exceed IMAGE_MAX_PIXELS (no size overflow);
 *   - maxval must be 1..255 (16-bit PGM is reported as unsupported);
 *   - P2: exactly width*height decimal values in [0, maxval] (missing AND extra
 *     values are errors); comments are
 *     tolerated between pixel values; missing, malformed or out-of-range
 *     values are errors and report their row/column;
 *   - P5: exactly one whitespace byte after maxval, then width*height bytes
 *     (bytes after them are ignored: Netpbm allows several images per file).
 */
#include "image_io.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------- */
/* Token reader                                                            */
/* ---------------------------------------------------------------------- */

#define TOKEN_LEN 32

/* Skip whitespace and '#' comments. Returns the next non-space character
 * (already consumed) or EOF. */
static int skip_space_and_comments(FILE *f)
{
    int c;
    for (;;) {
        c = fgetc(f);
        if (c == EOF) {
            return EOF;
        }
        if (c == '#') {
            do {
                c = fgetc(f);
            } while (c != EOF && c != '\n' && c != '\r');
            if (c == EOF) {
                return EOF;
            }
            continue;
        }
        if (!isspace(c)) {
            return c;
        }
    }
}

/* Read one whitespace-delimited token.
 * Returns 1 = token read, 0 = end of file, -1 = token too long.
 * The delimiter following the token is consumed (if any) and stored in
 * *delim (EOF if the token ended at end of file). */
static int read_token(FILE *f, char *buf, size_t n, int *delim)
{
    size_t len = 0;
    int c = skip_space_and_comments(f);
    if (c == EOF) {
        return 0;
    }
    while (c != EOF && !isspace(c) && c != '#') {
        if (c == 0 || len + 1 >= n) {
            buf[len] = '\0';
            return -1;
        }
        buf[len++] = (char)c;
        c = fgetc(f);
    }
    buf[len] = '\0';
    if (c == '#') {
        /* comment directly after a token: push it back for the next call */
        ungetc(c, f);
        c = ' ';
    }
    if (delim != NULL) {
        *delim = c;
    }
    return 1;
}

/* Parse an unsigned decimal token (digits only). Values larger than
 * `limit` are reported as such through *too_big. Returns 1 if the token
 * consists only of digits. */
static int parse_unsigned(const char *tok, long limit, long *out, int *too_big)
{
    long v = 0;
    const char *p = tok;
    *too_big = 0;
    if (*p == '\0') {
        return 0;
    }
    for (; *p != '\0'; p++) {
        if (!isdigit((unsigned char)*p)) {
            return 0;
        }
        if (!*too_big) {
            v = v * 10 + (*p - '0');
            if (v > limit) {
                *too_big = 1;
            }
        }
    }
    *out = v;
    return 1;
}

static const char *describe_magic(const char *magic)
{
    if (strcmp(magic, "P1") == 0) return "P1 is an ASCII PBM (black/white bitmap)";
    if (strcmp(magic, "P3") == 0) return "P3 is an ASCII PPM (colour image)";
    if (strcmp(magic, "P4") == 0) return "P4 is a binary PBM (black/white bitmap)";
    if (strcmp(magic, "P6") == 0) return "P6 is a binary PPM (colour image)";
    if (strcmp(magic, "P7") == 0) return "P7 is a PAM image";
    if (magic[0] == 'B' && magic[1] == 'M') return "the file looks like a BMP image";
    if ((unsigned char)magic[0] == 0x89 && magic[1] == 'P') return "the file looks like a PNG image";
    if ((unsigned char)magic[0] == 0xFF && (unsigned char)magic[1] == 0xD8) return "the file looks like a JPEG image";
    return "the file does not start with a PGM magic number";
}

/* ---------------------------------------------------------------------- */
/* PGM loading                                                             */
/* ---------------------------------------------------------------------- */

static int read_header_value(FILE *f, const char *name, long limit, long *out,
                             int *delim, char *err, size_t errlen)
{
    char tok[TOKEN_LEN];
    int too_big = 0;
    int rc = read_token(f, tok, sizeof tok, delim);
    if (rc == 0) {
        set_error(err, errlen, "header is incomplete: %s is missing", name);
        return 0;
    }
    if (rc < 0) {
        set_error(err, errlen, "header field %s is not a valid number", name);
        return 0;
    }
    if (tok[0] == '-') {
        set_error(err, errlen, "%s must be positive (found '%s')", name, tok);
        return 0;
    }
    if (!parse_unsigned(tok, limit, out, &too_big)) {
        set_error(err, errlen, "header field %s is not a valid number (found '%s')", name, tok);
        return 0;
    }
    if (too_big) {
        set_error(err, errlen, "%s is too large (found '%s', limit %ld)", name, tok, limit);
        return 0;
    }
    return 1;
}

Image *pgm_load(const char *path, PgmFormat *format_out, char *err, size_t errlen)
{
    FILE *f;
    char magic[3] = {0, 0, 0};
    int c1, c2, delim = 0;
    long width = 0, height = 0, maxval = 0;
    Image *img = NULL;
    PgmFormat fmt;
    size_t count, i;

    if (path == NULL || *path == '\0') {
        set_error(err, errlen, "no file name given");
        return NULL;
    }
    f = fopen(path, "rb");
    if (f == NULL) {
        set_error(err, errlen, "cannot open '%s' (file missing or not readable)", path);
        return NULL;
    }

    c1 = fgetc(f);
    c2 = fgetc(f);
    if (c1 == EOF || c2 == EOF) {
        set_error(err, errlen, "'%s' is empty or too short to be a PGM file", path);
        fclose(f);
        return NULL;
    }
    magic[0] = (char)c1;
    magic[1] = (char)c2;
    if (strcmp(magic, "P2") == 0) {
        fmt = PGM_FORMAT_P2;
    } else if (strcmp(magic, "P5") == 0) {
        fmt = PGM_FORMAT_P5;
    } else {
        set_error(err, errlen, "unsupported format: %s; only grayscale PGM (P2 or P5) is supported",
                  describe_magic(magic));
        fclose(f);
        return NULL;
    }
    /* the magic number must be followed by whitespace or a comment */
    c1 = fgetc(f);
    if (c1 == EOF || (!isspace(c1) && c1 != '#')) {
        set_error(err, errlen, "invalid PGM identifier '%s%c...'", magic, c1 == EOF ? ' ' : c1);
        fclose(f);
        return NULL;
    }
    ungetc(c1, f);

    if (!read_header_value(f, "width", IMAGE_MAX_DIM, &width, &delim, err, errlen) ||
        !read_header_value(f, "height", IMAGE_MAX_DIM, &height, &delim, err, errlen) ||
        !read_header_value(f, "maxval", 65535, &maxval, &delim, err, errlen)) {
        fclose(f);
        return NULL;
    }
    if (width <= 0 || height <= 0) {
        set_error(err, errlen, "invalid dimensions %ldx%ld: width and height must be positive",
                  width, height);
        fclose(f);
        return NULL;
    }
    if (!image_size_ok(width, height)) {
        set_error(err, errlen, "image %ldx%ld exceeds the supported size (%lu pixels)",
                  width, height, (unsigned long)IMAGE_MAX_PIXELS);
        fclose(f);
        return NULL;
    }
    if (maxval < 1) {
        set_error(err, errlen, "invalid maximum gray value %ld (must be 1..255)", maxval);
        fclose(f);
        return NULL;
    }
    if (maxval > 255) {
        set_error(err, errlen, "maximum gray value %ld means a 16-bit PGM; only 1..255 is supported",
                  maxval);
        fclose(f);
        return NULL;
    }

    img = image_create((int)width, (int)height, (int)maxval);
    if (img == NULL) {
        set_error(err, errlen, "out of memory allocating %ldx%ld image", width, height);
        fclose(f);
        return NULL;
    }
    count = image_pixel_count(img);

    if (fmt == PGM_FORMAT_P2) {
        char tok[TOKEN_LEN];
        for (i = 0; i < count; i++) {
            long v = 0;
            int too_big = 0;
            int rc = read_token(f, tok, sizeof tok, NULL);
            long row = (long)(i / (size_t)width), col = (long)(i % (size_t)width);
            if (rc == 0) {
                set_error(err, errlen, "missing pixel data: expected %lu values, found only %lu",
                          (unsigned long)count, (unsigned long)i);
                image_free(img);
                fclose(f);
                return NULL;
            }
            if (rc < 0 || !parse_unsigned(tok, maxval, &v, &too_big)) {
                set_error(err, errlen, "malformed pixel value '%s' at row %ld, column %ld",
                          tok, row, col);
                image_free(img);
                fclose(f);
                return NULL;
            }
            if (too_big) {
                set_error(err, errlen, "pixel value %s at row %ld, column %ld is outside 0..%ld",
                          tok, row, col, maxval);
                image_free(img);
                fclose(f);
                return NULL;
            }
            img->pixels[i] = (unsigned char)v;
        }
        /* anything except whitespace and comments after the last pixel means
           the file does not match its header (malformed pixel data) */
        if (read_token(f, tok, sizeof tok, NULL) != 0) {
            set_error(err, errlen, "malformed pixel data: more than the %lu values declared by the "
                      "header (%ldx%ld); first extra value '%s'", (unsigned long)count, width, height, tok);
            image_free(img);
            fclose(f);
            return NULL;
        }
    } else {
        size_t got;
        if (!isspace(delim)) {
            set_error(err, errlen, "P5 header must end with a single whitespace character");
            image_free(img);
            fclose(f);
            return NULL;
        }
        got = fread(img->pixels, 1, count, f);
        if (got != count) {
            set_error(err, errlen, "missing pixel data: expected %lu bytes, found only %lu",
                      (unsigned long)count, (unsigned long)got);
            image_free(img);
            fclose(f);
            return NULL;
        }
        for (i = 0; i < count; i++) {
            if (img->pixels[i] > maxval) {
                set_error(err, errlen, "pixel value %d at row %lu, column %lu is outside 0..%ld",
                          img->pixels[i], (unsigned long)(i / (size_t)width),
                          (unsigned long)(i % (size_t)width), maxval);
                image_free(img);
                fclose(f);
                return NULL;
            }
        }
    }

    fclose(f);
    if (format_out != NULL) {
        *format_out = fmt;
    }
    return img;
}

/* ---------------------------------------------------------------------- */
/* PGM saving                                                              */
/* ---------------------------------------------------------------------- */

static int write_pgm(const Image *img, const char *path, PgmFormat format, int exclusive,
             char *err, size_t errlen)
{
    FILE *f;
    size_t count, i;
    int ok = 1;

    if (img == NULL || img->pixels == NULL) {
        set_error(err, errlen, "no image to save");
        return 0;
    }
    if (path == NULL || *path == '\0') {
        set_error(err, errlen, "no file name given");
        return 0;
    }
    f = fopen(path, exclusive ? "wbx" : "wb");
    if (f == NULL) {
        set_error(err, errlen, "cannot create '%s'", path);
        return 0;
    }
    count = image_pixel_count(img);
    if (format == PGM_FORMAT_P5) {
        if (fprintf(f, "P5\n# Created by imgproc (CS3005)\n%d %d\n%d\n",
                    img->width, img->height, img->maxval) < 0) {
            ok = 0;
        }
        if (ok && fwrite(img->pixels, 1, count, f) != count) {
            ok = 0;
        }
    } else {
        int line_len = 0;
        if (fprintf(f, "P2\n# Created by imgproc (CS3005)\n%d %d\n%d\n",
                    img->width, img->height, img->maxval) < 0) {
            ok = 0;
        }
        /* Netpbm recommends lines of at most 70 characters */
        for (i = 0; ok && i < count; i++) {
            char num[8];
            int len = snprintf(num, sizeof num, "%d", img->pixels[i]);
            int end_of_row = ((i + 1) % (size_t)img->width) == 0;
            if (line_len > 0 && line_len + 1 + len > 70) {
                if (fputc('\n', f) == EOF) ok = 0;
                line_len = 0;
            }
            if (line_len > 0) {
                if (fputc(' ', f) == EOF) ok = 0;
                line_len++;
            }
            if (fputs(num, f) == EOF) ok = 0;
            line_len += len;
            if (end_of_row) {
                if (fputc('\n', f) == EOF) ok = 0;
                line_len = 0;
            }
        }
    }
    if (fclose(f) != 0) {
        ok = 0;
    }
    if (!ok) {
        set_error(err, errlen, "write error while saving '%s'", path);
        remove(path);
        return 0;
    }
    return 1;
}

/* ---------------------------------------------------------------------- */
/* BMP export (8-bit palettised, bottom-up rows padded to 4 bytes)         */
/* ---------------------------------------------------------------------- */

static void put_u16(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
}

static void put_u32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
    p[2] = (unsigned char)((v >> 16) & 0xFF);
    p[3] = (unsigned char)((v >> 24) & 0xFF);
}

int bmp_save(const Image *img, const char *path, char *err, size_t errlen)
{
    FILE *f;
    unsigned char header[54];
    unsigned char palette[1024];
    unsigned char *row;
    size_t stride;
    unsigned long data_size, file_size;
    int y, i, ok = 1;

    if (img == NULL) {
        set_error(err, errlen, "no image to export");
        return 0;
    }
    stride = ((size_t)img->width + 3) & ~(size_t)3;
    data_size = (unsigned long)(stride * (size_t)img->height);
    file_size = 54UL + 1024UL + data_size;

    memset(header, 0, sizeof header);
    header[0] = 'B';
    header[1] = 'M';
    put_u32(header + 2, file_size);
    put_u32(header + 10, 54UL + 1024UL);
    put_u32(header + 14, 40UL);
    put_u32(header + 18, (unsigned long)img->width);
    put_u32(header + 22, (unsigned long)img->height);
    put_u16(header + 26, 1);
    put_u16(header + 28, 8);
    put_u32(header + 34, data_size);
    put_u32(header + 38, 2835UL);
    put_u32(header + 42, 2835UL);
    put_u32(header + 46, 256UL);

    for (i = 0; i < 256; i++) {
        /* palette index = pixel value; displayed gray scaled by maxval */
        int g = i > img->maxval ? 255 : (i * 255 + img->maxval / 2) / img->maxval;
        palette[i * 4 + 0] = (unsigned char)g;
        palette[i * 4 + 1] = (unsigned char)g;
        palette[i * 4 + 2] = (unsigned char)g;
        palette[i * 4 + 3] = 0;
    }

    row = (unsigned char *)calloc(stride, 1);
    if (row == NULL) {
        set_error(err, errlen, "out of memory");
        return 0;
    }
    f = fopen(path, "wb");
    if (f == NULL) {
        set_error(err, errlen, "cannot create '%s'", path);
        free(row);
        return 0;
    }
    if (fwrite(header, 1, sizeof header, f) != sizeof header ||
        fwrite(palette, 1, sizeof palette, f) != sizeof palette) {
        ok = 0;
    }
    for (y = img->height - 1; ok && y >= 0; y--) {
        memcpy(row, &IMG_AT(img, 0, y), (size_t)img->width);
        if (fwrite(row, 1, stride, f) != stride) {
            ok = 0;
        }
    }
    free(row);
    if (fclose(f) != 0) {
        ok = 0;
    }
    if (!ok) {
        set_error(err, errlen, "write error while exporting '%s'", path);
        remove(path);
        return 0;
    }
    return 1;
}

/* ---------------------------------------------------------------------- */
/* CSV export                                                              */
/* ---------------------------------------------------------------------- */

int histogram_save_csv(const unsigned long counts[256], const char *path,
                       const char *label, char *err, size_t errlen)
{
    FILE *f;
    unsigned long total = 0, cumulative = 0;
    int i, ok = 1;

    for (i = 0; i < 256; i++) {
        total += counts[i];
    }
    f = fopen(path, "w");
    if (f == NULL) {
        set_error(err, errlen, "cannot create '%s'", path);
        return 0;
    }
    if (label != NULL && fprintf(f, "# %s\n", label) < 0) {
        ok = 0;
    }
    if (fprintf(f, "bin,count,normalized,cumulative\n") < 0) {
        ok = 0;
    }
    for (i = 0; ok && i < 256; i++) {
        double norm = total > 0 ? (double)counts[i] / (double)total : 0.0;
        cumulative += counts[i];
        if (fprintf(f, "%d,%lu,%.8f,%.8f\n", i, counts[i], norm,
                    total > 0 ? (double)cumulative / (double)total : 0.0) < 0) {
            ok = 0;
        }
    }
    if (fclose(f) != 0) {
        ok = 0;
    }
    if (!ok) {
        set_error(err, errlen, "write error while saving '%s'", path);
        return 0;
    }
    return 1;
}

int normhist_save_csv(const double hist[256], const char *path,
                      const char *label, char *err, size_t errlen)
{
    FILE *f;
    int i, ok = 1;
    f = fopen(path, "w");
    if (f == NULL) {
        set_error(err, errlen, "cannot create '%s'", path);
        return 0;
    }
    if (label != NULL && fprintf(f, "# %s\n", label) < 0) {
        ok = 0;
    }
    if (fprintf(f, "bin,value\n") < 0) {
        ok = 0;
    }
    for (i = 0; ok && i < 256; i++) {
        if (fprintf(f, "%d,%.8f\n", i, hist[i]) < 0) {
            ok = 0;
        }
    }
    if (fclose(f) != 0) {
        ok = 0;
    }
    if (!ok) {
        set_error(err, errlen, "write error while saving '%s'", path);
        return 0;
    }
    return 1;
}

int pgm_save(const Image *img, const char *path, PgmFormat format, char *err, size_t n)
{
    return write_pgm(img, path, format, 0, err, n);
}

int pgm_snapshot(const Image *img, const char *path, char *err, size_t n)
{
    return write_pgm(img, path, PGM_FORMAT_P2, 1, err, n);
}
