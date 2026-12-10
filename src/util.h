/*
 * util.h - Small portable helpers shared by all modules
 * (error formatting, string helpers, paths, directories).
 */
#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>
#include <stdio.h>

#define ERR_LEN   256   /* size of error-message buffers passed around */
#define PATH_LEN  1024  /* maximum path length handled by the program   */
#define LINE_LEN  1024  /* maximum length of an input / script line     */

/* printf-style write into an error buffer (safe when err == NULL). */
void set_error(char *err, size_t errlen, const char *fmt, ...);

/* Duplicate a string with malloc (C99 has no strdup). NULL on failure. */
char *util_strdup(const char *s);

/* Remove leading/trailing whitespace in place; returns s. */
char *util_trim(char *s);

/* Case-insensitive string equality. */
int util_streq_nocase(const char *a, const char *b);

/* Split a line into whitespace-separated tokens (modifies line).
 * Returns the number of tokens stored (max maxtok). */
int util_tokenize(char *line, char **tokens, int maxtok);

/* Strict integer / double parsing. Returns 1 on success, 0 otherwise. */
int util_parse_int(const char *s, long *out);
int util_parse_double(const char *s, double *out);

/* Create a directory and any missing parent directories (like
 * "mkdir -p"); no error if it already exists. 1 on success. */
int util_mkdir(const char *path);

/* Join directory and file name into out. */
void util_path_join(char *out, size_t n, const char *dir, const char *file);

/* Copy the file name without directory and extension into out. */
void util_basename_noext(const char *path, char *out, size_t n);

/* Returns 1 if the file can be opened for reading. */
int util_file_exists(const char *path);

/* Close a file that was written to. Returns 1 only if no write error
 * happened (ferror) and fclose succeeded, e.g. 0 when the disk was full. */
int util_close_checked(FILE *f);

/* Replace every occurrence of `key` in src by `value`, result in out. */
void util_replace(const char *src, const char *key, const char *value,
                  char *out, size_t n);

#endif
