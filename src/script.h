/*
 * script.h - Command language shared by the interactive command prompt,
 * operation scripts (--script) and batch processing (--batch).
 *
 * A script is a text file with one command per line; '#' starts a
 * comment. Commands are either image operations (see ops.h, e.g.
 * "median 3") or session commands:
 *
 *   load PATH                 save PATH [p2|p5]        export_bmp PATH
 *   undo   redo   reset       info                     view [COLS]
 *   histogram [CSV]           history [PATH]           compare REF.pgm
 *   diff PATH [AMPLIFY]       lbp_hist CSV [MODE]      lbp_compare PATH [MODE] [l1|chi2|inter]
 *   canny_stages SIGMA LOW HIGH PREFIX                 echo TEXT
 *
 * In batch mode the variables $NAME (input base name), $IN (input path)
 * and $OUT (output directory) are substituted in every line.
 */
#ifndef SCRIPT_H
#define SCRIPT_H

#include <stddef.h>
#include "session.h"

typedef struct {
    int batch;              /* 1 while running a batch job          */
    const char *in_path;    /* $IN                                  */
    const char *name;       /* $NAME                                */
    const char *outdir;     /* $OUT                                 */
    int verbose;            /* print each command and its result    */
} ScriptContext;

void script_context_init(ScriptContext *ctx);

/* Execute one command line. Blank lines and comments succeed.
 * Returns 1 on success, 0 on failure (err set; session unchanged). */
int command_execute(Session *s, const char *line, ScriptContext *ctx,
                    char *err, size_t errlen);

/* Run every line of a script file; stops at the first failing line. */
int script_run_file(Session *s, const char *path, ScriptContext *ctx,
                    char *err, size_t errlen);

/* Apply a script to many images: each input is loaded, the script is run
 * and the result saved as OUTDIR/<name>_out.pgm. Returns number of
 * successfully processed files. */
int batch_run(const char *script, const char *outdir, char **files, int nfiles);

/* Print the list of commands and operations. */
void command_print_help(void);

/* 1 if the command line is a "load" command (would replace the image). */
int script_line_is_load(const char *line);

/* 1 if the script file contains a "load" command. */
int script_file_loads_image(const char *path);

/* Quote-aware tokenizer ("a b" is one token). Modifies line. */
int script_tokenize(char *line, char **tokens, int maxtok);

#endif
