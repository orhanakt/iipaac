/*
 * ops.h - Uniform description of every image operation.
 *
 * Each operation has a textual form ("gaussian 5 1.4") that is used by
 * the interactive menu, the command prompt, operation scripts, batch
 * processing and the history. The same parser/formatter/dispatcher is
 * used everywhere, so the history is always replayable.
 */
#ifndef OPS_H
#define OPS_H

#include <stddef.h>
#include "image.h"

typedef enum {
    OP_ENLARGE, OP_REDUCE, OP_RESIZE, OP_ROTATE, OP_ROTATE_ANY, OP_FLIP, OP_CROP,
    OP_NEGATIVE, OP_BRIGHTNESS, OP_CONTRAST, OP_GAMMA, OP_THRESHOLD, OP_OTSU,
    OP_ADAPTIVE, OP_EQUALIZE, OP_NORMALIZE,
    OP_MEAN, OP_GAUSSIAN, OP_MEDIAN, OP_ERODE, OP_DILATE, OP_UNSHARP,
    OP_SOBEL, OP_PREWITT, OP_CANNY,
    OP_LBP,
    OP_SALTPEPPER, OP_GNOISE,
    OP_MEDIAN_FAST, OP_MEDIAN_ADAPTIVE,
    OP_COUNT
} OpType;

#define OP_MAX_PARAMS 5
#define OP_SEED_MAX 2147483647L

typedef struct {
    OpType type;
    int nparams;                  /* number of parameters supplied */
    double p[OP_MAX_PARAMS];      /* numeric parameters            */
} Op;

typedef struct {
    const char *name;        /* command keyword                         */
    int min_params;
    int max_params;
    const char *kinds;       /* per parameter: i=int d=real f=h|v l=lbp mode
                                r=reduce policy (discard|reject) */
    const char *usage;      /* parameter syntax                        */
    const char *category;    /* menu group                              */
    const char *description; /* one-line explanation                    */
} OpInfo;

const OpInfo *op_info(OpType type);

/* Find an operation by keyword (case-insensitive). -1 if unknown. */
int op_find(const char *name);

/* Parse tokens (tokens[0] = keyword). Validates count and types only;
 * value ranges that depend on the image are checked by op_apply.
 * Returns 1 on success, 0 with message in err. */
int op_parse_tokens(char **tokens, int ntok, Op *op, char *err, size_t errlen);

/* Parse a whole command line, e.g. "median 3". */
int op_parse_line(const char *line, Op *op, char *err, size_t errlen);

/* Canonical text form of an operation ("gaussian 5 1.4"). */
void op_format(const Op *op, char *buf, size_t n);

/* Human-readable description for the history ("Gaussian filter, 5x5,
 * sigma 1.4"), in the style of the specification's example
 * "Load image -> median filter, 3x3 -> contrast stretching -> ...". */
void op_describe(const Op *op, char *buf, size_t n);

/* Apply to src, producing a new image (src unchanged). NULL on failure. */
Image *op_apply(const Image *src, const Op *op, char *err, size_t errlen);

/* Size the result of `op` on `src` must have, computed independently of
 * the operation's own code (enlarge f: w*f x h*f, reduce d: floor(w/d) x
 * floor(h/d), rotate 90/270: h x w, crop: W x H, resize: W x H, every
 * other operation: unchanged). Returns 1 and fills *w, *h when the size is
 * known in advance, 0 when it depends on the computation (rotate_any with
 * an expanding canvas). Used to check every result at run time. */
int op_expected_size(const Op *op, const Image *src, int *w, int *h);

#endif
