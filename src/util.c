/*
 * util.c - Portable helper functions.
 */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "memcheck.h"
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

void set_error(char *err, size_t errlen, const char *fmt, ...)
{
    va_list ap;
    if (err == NULL || errlen == 0) {
        return;
    }
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
    err[errlen - 1] = '\0';
}

char *util_strdup(const char *s)
{
    size_t len;
    char *copy;
    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    copy = (char *)mem_alloc(len + 1);
    if (copy != NULL) {
        memcpy(copy, s, len + 1);
    }
    return copy;
}

char *util_trim(char *s)
{
    char *start = s;
    size_t len;
    if (s == NULL) {
        return s;
    }
    while (*start != '\0' && isspace((unsigned char)*start)) {
        start++;
    }
    if (start != s) {
        memmove(s, start, strlen(start) + 1);
    }
    len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    return s;
}

int util_streq_nocase(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

int util_tokenize(char *line, char **tokens, int maxtok)
{
    int count = 0;
    char *p = line;
    while (*p != '\0' && count < maxtok) {
        while (*p != '\0' && isspace((unsigned char)*p)) {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        tokens[count++] = p;
        while (*p != '\0' && !isspace((unsigned char)*p)) {
            p++;
        }
        if (*p != '\0') {
            *p = '\0';
            p++;
        }
    }
    return count;
}

int util_parse_int(const char *s, long *out)
{
    char *end = NULL;
    long v;
    if (s == NULL || *s == '\0') {
        return 0;
    }
    errno = 0;
    v = strtol(s, &end, 10);
    if (errno == ERANGE || end == s) {
        return 0;
    }
    while (*end != '\0' && isspace((unsigned char)*end)) {
        end++;
    }
    if (*end != '\0') {
        return 0;
    }
    *out = v;
    return 1;
}

int util_parse_double(const char *s, double *out)
{
    char *end = NULL;
    double v;
    if (s == NULL || *s == '\0') {
        return 0;
    }
    errno = 0;
    v = strtod(s, &end);
    if (errno == ERANGE || end == s) {
        return 0;
    }
    while (*end != '\0' && isspace((unsigned char)*end)) {
        end++;
    }
    if (*end != '\0' || v != v) { /* reject trailing junk and NaN */
        return 0;
    }
    *out = v;
    return 1;
}

static int make_one_dir(const char *path)
{
    int rc;
#ifdef _WIN32
    rc = _mkdir(path);
#else
    rc = mkdir(path, 0755);
#endif
    return rc == 0 || errno == EEXIST;
}

int util_mkdir(const char *path)
{
    char buf[PATH_LEN];
    size_t i, len;
    if (path == NULL || *path == '\0') {
        return 0;
    }
    len = strlen(path);
    if (len >= sizeof buf) {
        return 0;
    }
    memcpy(buf, path, len + 1);
    /* create every parent first, like "mkdir -p": a/b/c -> a, a/b, a/b/c.
       Leading separators (absolute or network paths) and drive letters
       such as "C:" are not directories of their own and are skipped. */
    for (i = 1; i < len; i++) {
        if ((buf[i] == '/' || buf[i] == '\\') && buf[i - 1] != '/' && buf[i - 1] != '\\' &&
            buf[i - 1] != ':') {
            char saved = buf[i];
            buf[i] = '\0';
            if (!make_one_dir(buf)) {
                return 0;
            }
            buf[i] = saved;
        }
    }
    return make_one_dir(buf);
}

void util_path_join(char *out, size_t n, const char *dir, const char *file)
{
    size_t len;
    if (dir == NULL || *dir == '\0') {
        snprintf(out, n, "%s", file);
        return;
    }
    len = strlen(dir);
    if (dir[len - 1] == '/' || dir[len - 1] == '\\') {
        snprintf(out, n, "%s%s", dir, file);
    } else {
        snprintf(out, n, "%s/%s", dir, file);
    }
}

void util_basename_noext(const char *path, char *out, size_t n)
{
    const char *base = path;
    const char *p;
    char *dot;
    for (p = path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') {
            base = p + 1;
        }
    }
    snprintf(out, n, "%s", base);
    dot = strrchr(out, '.');
    if (dot != NULL && dot != out) {
        *dot = '\0';
    }
}

int util_file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    fclose(f);
    return 1;
}

int util_close_checked(FILE *f)
{
    int ok = !ferror(f);
    if (fclose(f) != 0) {
        ok = 0;
    }
    return ok;
}

void util_replace(const char *src, const char *key, const char *value,
                  char *out, size_t n)
{
    size_t klen = strlen(key);
    size_t vlen = strlen(value);
    size_t used = 0;
    if (n == 0) {
        return;
    }
    while (*src != '\0' && used + 1 < n) {
        if (klen > 0 && strncmp(src, key, klen) == 0) {
            size_t copy = vlen;
            if (used + copy >= n) {
                copy = n - used - 1;
            }
            memcpy(out + used, value, copy);
            used += copy;
            src += klen;
        } else {
            out[used++] = *src++;
        }
    }
    out[used] = '\0';
}
