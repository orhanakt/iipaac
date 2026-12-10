/*
 * input.c - Validated console input. Every reader re-asks until the input
 * is valid, and treats the end of the input stream (EOF) as "quit".
 */
#include "input.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

static int g_eof = 0;   /* set once standard input is exhausted */

int input_eof(void)
{
    return g_eof;
}

int input_line(const char *prompt, char *buf, size_t n)
{
    size_t len;
    if (g_eof) {
        return 0;
    }
    if (prompt != NULL) {
        printf("%s", prompt);
        fflush(stdout);
    }
    if (fgets(buf, (int)n, stdin) == NULL) {
        g_eof = 1;
        buf[0] = '\0';
        printf("\n");
        return 0;
    }
    len = strlen(buf);
    if (len > 0 && buf[len - 1] != '\n' && !feof(stdin)) {
        /* line longer than the buffer: discard the rest */
        int c;
        while ((c = getchar()) != '\n' && c != EOF) {
        }
    }
    util_trim(buf);
    return 1;
}

int input_int(const char *prompt, long min, long max, long *out)
{
    char buf[128];
    long v;
    for (;;) {
        if (!input_line(prompt, buf, sizeof buf)) {
            return 0;
        }
        if (util_parse_int(buf, &v) && v >= min && v <= max) {
            *out = v;
            return 1;
        }
        printf("  Invalid input: please enter a whole number between %ld and %ld.\n", min, max);
    }
}

int input_int_default(const char *prompt, long min, long max, long def, long *out)
{
    char buf[128];
    long v;
    for (;;) {
        if (!input_line(prompt, buf, sizeof buf)) {
            return 0;
        }
        if (buf[0] == '\0') {
            *out = def;
            return 1;
        }
        if (util_parse_int(buf, &v) && v >= min && v <= max) {
            *out = v;
            return 1;
        }
        printf("  Invalid input: enter a whole number between %ld and %ld (Enter = %ld).\n",
               min, max, def);
    }
}

int input_double(const char *prompt, double min, double max, double *out)
{
    char buf[128];
    double v;
    for (;;) {
        if (!input_line(prompt, buf, sizeof buf)) {
            return 0;
        }
        if (util_parse_double(buf, &v) && v >= min && v <= max) {
            *out = v;
            return 1;
        }
        printf("  Invalid input: please enter a number between %g and %g.\n", min, max);
    }
}

int input_double_default(const char *prompt, double min, double max, double def, double *out)
{
    char buf[128];
    double v;
    for (;;) {
        if (!input_line(prompt, buf, sizeof buf)) {
            return 0;
        }
        if (buf[0] == '\0') {
            *out = def;
            return 1;
        }
        if (util_parse_double(buf, &v) && v >= min && v <= max) {
            *out = v;
            return 1;
        }
        printf("  Invalid input: enter a number between %g and %g (Enter = %g).\n", min, max, def);
    }
}

int input_confirm(const char *prompt)
{
    char buf[32];
    for (;;) {
        if (!input_line(prompt, buf, sizeof buf)) {
            return 0;
        }
        if (util_streq_nocase(buf, "y") || util_streq_nocase(buf, "yes")) return 1;
        if (util_streq_nocase(buf, "n") || util_streq_nocase(buf, "no")) return 0;
        printf("  Please answer y or n.\n");
    }
}
