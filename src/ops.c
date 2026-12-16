/*
 * ops.c - Operation table, parser, formatter and dispatcher.
 */
#include "ops.h"
#include "edge.h"
#include "filter.h"
#include "intensity.h"
#include "lbp.h"
#include "noise.h"
#include "transform.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Order must match the OpType enumeration. */
static const OpInfo OP_TABLE[OP_COUNT] = {
    { "enlarge",    1, 1, "i",     "FACTOR",            "geometry",  "nearest-neighbour enlargement by an integer factor (1..16)" },
    { "reduce",     1, 2, "ir",    "DIVISOR [discard|reject]", "geometry", "block averaging; non-divisible size: discard edge blocks (default) or reject" },
    { "resize",     2, 2, "ii",    "WIDTH HEIGHT",      "geometry",  "[ext] bilinear resize to any size" },
    { "rotate",     1, 1, "i",     "90|180|270",        "geometry",  "rotate clockwise by a multiple of 90 degrees" },
    { "rotate_any", 1, 3, "dii",   "DEG [EXPAND 0|1] [FILL]", "geometry", "[ext] arbitrary-angle rotation, bilinear interpolation" },
    { "flip",       1, 1, "f",     "h|v",               "geometry",  "horizontal (left-right) or vertical (top-bottom) flip" },
    { "crop",       4, 4, "iiii",  "X Y W H",           "geometry",  "extract the rectangle with top-left (X,Y), size WxH" },
    { "negative",   0, 0, "",      "",                  "intensity", "image negative: out = maxval - v" },
    { "brightness", 1, 1, "i",     "OFFSET",            "intensity", "add OFFSET (-255..255) and clamp" },
    { "contrast",   0, 2, "dd",    "[LOW% HIGH%]",      "intensity", "linear contrast stretch (min-max, or percentile clip)" },
    { "gamma",      1, 1, "d",     "GAMMA",             "intensity", "[ext] gamma correction out = M*(v/M)^gamma" },
    { "threshold",  1, 1, "i",     "T",                 "intensity", "binary threshold: v >= T -> maxval, else 0" },
    { "otsu",       0, 0, "",      "",                  "intensity", "[ext] automatic binary threshold (Otsu's method)" },
    { "adaptive",   2, 2, "ii",    "K C",               "intensity", "[ext] adaptive threshold: v > localmean(KxK) - C" },
    { "equalize",   0, 0, "",      "",                  "intensity", "histogram equalization" },
    { "normalize",  0, 0, "",      "",                  "intensity", "[ext] rescale range 0..maxval to 0..255" },
    { "mean",       1, 1, "i",     "K",                 "filter",    "mean (average) filter, KxK neighbourhood (3, 5, ...)" },
    { "gaussian",   2, 2, "id",    "K SIGMA",           "filter",    "Gaussian filter, KxK, standard deviation SIGMA > 0" },
    { "median",     1, 1, "i",     "K",                 "filter",    "median filter, KxK neighbourhood" },
    { "erode",      1, 1, "i",     "K",                 "filter",    "[ext] grayscale erosion (minimum filter)" },
    { "dilate",     1, 1, "i",     "K",                 "filter",    "[ext] grayscale dilation (maximum filter)" },
    { "unsharp",    3, 3, "idd",   "K SIGMA AMOUNT",    "filter",    "[ext] unsharp-mask sharpening" },
    { "sobel",      0, 1, "d",     "[THRESHOLD]",       "edge",      "Sobel edge strength (binary map if THRESHOLD given)" },
    { "prewitt",    0, 1, "d",     "[THRESHOLD]",       "edge",      "Prewitt edge strength (binary map if THRESHOLD given)" },
    { "canny",      3, 3, "ddd",   "SIGMA LOW HIGH",    "edge",      "Canny detector (thresholds in gray levels/pixel)" },
    { "lbp",        0, 1, "l",     "[basic|ri|uniform]", "texture",  "LBP image (basic, [ext] rotation-invariant, [ext] uniform)" },
    { "saltpepper", 2, 2, "di",    "DENSITY SEED",      "noise",     "salt-and-pepper noise, DENSITY 0..1, reproducible SEED" },
    { "gnoise",     2, 2, "di",    "SIGMA SEED",        "noise",     "[ext] additive Gaussian noise" },
    { "median_fast", 1, 1, "i", "K", "filter", "Sliding histogram median, odd K from 3 to 15" },
    { "amedian", 1, 1, "i", "MAX_K", "filter", "Adaptive median, grow 3x3 to odd MAX_K up to 15" }
};

const OpInfo *op_info(OpType type)
{
    if ((int)type < 0 || type >= OP_COUNT) {
        return NULL;
    }
    return &OP_TABLE[type];
}

int op_find(const char *name)
{
    int i;
    if (name == NULL) {
        return -1;
    }
    for (i = 0; i < OP_COUNT; i++) {
        if (util_streq_nocase(name, OP_TABLE[i].name)) {
            return i;
        }
    }
    /* a few friendly aliases */
    if (util_streq_nocase(name, "average") || util_streq_nocase(name, "box")) return OP_MEAN;
    if (util_streq_nocase(name, "invert") || util_streq_nocase(name, "negate")) return OP_NEGATIVE;
    if (util_streq_nocase(name, "stretch")) return OP_CONTRAST;
    if (util_streq_nocase(name, "equalise") || util_streq_nocase(name, "histeq")) return OP_EQUALIZE;
    if (util_streq_nocase(name, "noise") || util_streq_nocase(name, "sp")) return OP_SALTPEPPER;
    if (util_streq_nocase(name, "scale_up")) return OP_ENLARGE;
    if (util_streq_nocase(name, "scale_down")) return OP_REDUCE;
    return -1;
}

int op_parse_tokens(char **tokens, int ntok, Op *op, char *err, size_t errlen)
{
    int idx, i, nparams;
    const OpInfo *info;
    if (ntok < 1) {
        set_error(err, errlen, "empty command");
        return 0;
    }
    idx = op_find(tokens[0]);
    if (idx < 0) {
        set_error(err, errlen, "unknown operation '%s' (type 'ops' or 'help' for the list)", tokens[0]);
        return 0;
    }
    info = &OP_TABLE[idx];
    nparams = ntok - 1;
    if (nparams < info->min_params || nparams > info->max_params) {
        if (info->max_params == 0) {
            set_error(err, errlen, "'%s' takes no parameters", info->name);
        } else {
            set_error(err, errlen, "wrong number of parameters; usage: %s %s", info->name, info->usage);
        }
        return 0;
    }
    memset(op, 0, sizeof *op);
    op->type = (OpType)idx;
    op->nparams = nparams;
    for (i = 0; i < nparams; i++) {
        const char *tok = tokens[i + 1];
        char kind = info->kinds[i];
        if (kind == 'f') {
            if (util_streq_nocase(tok, "h") || util_streq_nocase(tok, "horizontal")) {
                op->p[i] = 1.0;
            } else if (util_streq_nocase(tok, "v") || util_streq_nocase(tok, "vertical")) {
                op->p[i] = 0.0;
            } else {
                set_error(err, errlen, "flip direction must be 'h' or 'v' (got '%s')", tok);
                return 0;
            }
        } else if (kind == 'l') {
            if (util_streq_nocase(tok, "basic")) {
                op->p[i] = LBP_BASIC;
            } else if (util_streq_nocase(tok, "ri")) {
                op->p[i] = LBP_RI;
            } else if (util_streq_nocase(tok, "uniform") || util_streq_nocase(tok, "riu2")) {
                op->p[i] = LBP_UNIFORM;
            } else {
                set_error(err, errlen, "LBP mode must be basic, ri or uniform (got '%s')", tok);
                return 0;
            }
        } else if (kind == 'r') {
            if (util_streq_nocase(tok, "discard")) {
                op->p[i] = REDUCE_DISCARD;
            } else if (util_streq_nocase(tok, "reject")) {
                op->p[i] = REDUCE_REJECT;
            } else {
                set_error(err, errlen, "reduce policy must be 'discard' or 'reject' (got '%s')", tok);
                return 0;
            }
        } else if (kind == 'i') {
            long v = 0;
            int seed = i == 1 && (idx == OP_SALTPEPPER || idx == OP_GNOISE);
            if (seed && (!util_parse_int(tok, &v) || v < 0 || v > OP_SEED_MAX)) {
                set_error(err, errlen, "seed must be an integer in 0..%ld", OP_SEED_MAX);
                return 0;
            }
            if (!seed && (!util_parse_int(tok, &v) || v < -1000000L || v > 1000000L)) {
                set_error(err, errlen, "parameter %d of '%s' must be an integer (got '%s'); usage: %s %s",
                          i + 1, info->name, tok, info->name, info->usage);
                return 0;
            }
            op->p[i] = (double)v;
        } else {
            double v;
            size_t len = strlen(tok);
            char tmp[64];
            /* allow a trailing '%' for densities, e.g. "5%" */
            if (len > 1 && len < sizeof tmp && tok[len - 1] == '%') {
                memcpy(tmp, tok, len - 1);
                tmp[len - 1] = '\0';
                if (!util_parse_double(tmp, &v)) {
                    set_error(err, errlen, "parameter %d of '%s' must be a number (got '%s')",
                              i + 1, info->name, tok);
                    return 0;
                }
                if (idx == OP_SALTPEPPER && i == 0) {
                    v /= 100.0;
                } else if (idx != OP_CONTRAST) {
                    set_error(err, errlen, "percentages are only valid for density and contrast");
                    return 0;
                }
            } else if (!util_parse_double(tok, &v)) {
                set_error(err, errlen, "parameter %d of '%s' must be a number (got '%s'); usage: %s %s",
                          i + 1, info->name, tok, info->name, info->usage);
                return 0;
            }
            if (v != v || v > 1e9 || v < -1e9) {
                set_error(err, errlen, "parameter %d of '%s' is out of range", i + 1, info->name);
                return 0;
            }
            op->p[i] = v;
        }
    }
    return 1;
}

int op_parse_line(const char *line, Op *op, char *err, size_t errlen)
{
    char buf[LINE_LEN];
    char *tokens[16];
    int ntok;
    snprintf(buf, sizeof buf, "%s", line);
    ntok = util_tokenize(buf, tokens, 16);
    if (ntok >= 16) {
        set_error(err, errlen, "too many parameters");
        return 0;
    }
    return op_parse_tokens(tokens, ntok, op, err, errlen);
}

void op_format(const Op *op, char *buf, size_t n)
{
    const OpInfo *info = op_info(op->type);
    size_t used;
    int i;
    if (info == NULL) {
        snprintf(buf, n, "?");
        return;
    }
    snprintf(buf, n, "%s", info->name);
    for (i = 0; i < op->nparams; i++) {
        char part[64];
        char kind = info->kinds[i];
        if (kind == 'f') {
            snprintf(part, sizeof part, " %s", op->p[i] != 0.0 ? "h" : "v");
        } else if (kind == 'l') {
            snprintf(part, sizeof part, " %s", lbp_mode_name((LbpMode)(int)op->p[i]));
        } else if (kind == 'r') {
            snprintf(part, sizeof part, " %s", op->p[i] != 0.0 ? "reject" : "discard");
        } else if (kind == 'i') {
            snprintf(part, sizeof part, " %ld", (long)op->p[i]);
        } else {
            double parsed;
            /* Keep short decimals readable, but never round a replay parameter. */
            snprintf(part, sizeof part, " %.10g", op->p[i]);
            if (!util_parse_double(part, &parsed) || parsed != op->p[i]) {
                snprintf(part, sizeof part, " %.17g", op->p[i]);
            }
        }
        used = strlen(buf);
        if (used + strlen(part) < n) {
            strcat(buf, part);
        }
    }
}

static int as_int(double v)
{
    return (int)(v < 0 ? v - 0.5 : v + 0.5);
}

void op_describe(const Op *op, char *buf, size_t n)
{
    const double *p = op->p;
    int k = as_int(p[0]);
    switch (op->type) {
    case OP_ENLARGE: snprintf(buf, n, "enlargement x%d (nearest neighbour)", k); break;
    case OP_REDUCE:
        snprintf(buf, n, "reduction /%d (block average%s)", k,
                 op->nparams > 1 && p[1] != 0.0 ? ", size must be divisible" : "");
        break;
    case OP_RESIZE: snprintf(buf, n, "bilinear resize to %dx%d", k, as_int(p[1])); break;
    case OP_ROTATE: snprintf(buf, n, "rotation by %d degrees", k); break;
    case OP_ROTATE_ANY: snprintf(buf, n, "rotation by %.4g degrees (bilinear)", p[0]); break;
    case OP_FLIP: snprintf(buf, n, "%s flip", p[0] != 0.0 ? "horizontal" : "vertical"); break;
    case OP_CROP:
        snprintf(buf, n, "crop %dx%d at (%d,%d)", as_int(p[2]), as_int(p[3]), k, as_int(p[1]));
        break;
    case OP_NEGATIVE: snprintf(buf, n, "negative"); break;
    case OP_BRIGHTNESS: snprintf(buf, n, "brightness %+d", k); break;
    case OP_CONTRAST:
        if (op->nparams == 2) {
            snprintf(buf, n, "contrast stretching (%.4g%%..%.4g%%)", p[0], p[1]);
        } else {
            snprintf(buf, n, "contrast stretching");
        }
        break;
    case OP_GAMMA: snprintf(buf, n, "gamma correction %.4g", p[0]); break;
    case OP_THRESHOLD: snprintf(buf, n, "threshold %d", k); break;
    case OP_OTSU: snprintf(buf, n, "Otsu threshold"); break;
    case OP_ADAPTIVE: snprintf(buf, n, "adaptive threshold, %dx%d, C = %d", k, k, as_int(p[1])); break;
    case OP_EQUALIZE: snprintf(buf, n, "histogram equalization"); break;
    case OP_NORMALIZE: snprintf(buf, n, "normalisation to 0..255"); break;
    case OP_MEAN: snprintf(buf, n, "mean filter, %dx%d", k, k); break;
    case OP_GAUSSIAN: snprintf(buf, n, "Gaussian filter, %dx%d, sigma %.4g", k, k, p[1]); break;
    case OP_MEDIAN: snprintf(buf, n, "median filter, %dx%d", k, k); break;
    case OP_ERODE: snprintf(buf, n, "erosion, %dx%d", k, k); break;
    case OP_DILATE: snprintf(buf, n, "dilation, %dx%d", k, k); break;
    case OP_UNSHARP:
        snprintf(buf, n, "unsharp masking, %dx%d, sigma %.4g, amount %.4g", k, k, p[1], p[2]);
        break;
    case OP_SOBEL:
    case OP_PREWITT:
        if (op->nparams > 0) {
            snprintf(buf, n, "%s, binary at %.4g", op->type == OP_SOBEL ? "Sobel" : "Prewitt", p[0]);
        } else {
            snprintf(buf, n, "%s", op->type == OP_SOBEL ? "Sobel" : "Prewitt");
        }
        break;
    case OP_CANNY: snprintf(buf, n, "Canny (sigma %.4g, low %.4g, high %.4g)", p[0], p[1], p[2]); break;
    case OP_LBP:
        snprintf(buf, n, "%s", op->nparams == 0 || k == LBP_BASIC ? "LBP image"
                               : (k == LBP_RI ? "rotation-invariant LBP image" : "uniform LBP image"));
        break;
    case OP_SALTPEPPER:
        snprintf(buf, n, "salt-and-pepper noise %.4g%% (seed %d)", p[0] * 100.0, as_int(p[1]));
        break;
    case OP_GNOISE: snprintf(buf, n, "Gaussian noise, sigma %.4g (seed %d)", p[0], as_int(p[1])); break;
    default: op_format(op, buf, n); break;
    }
}

int op_expected_size(const Op *op, const Image *src, int *w, int *h)
{
    const double *p = op->p;
    *w = src->width;
    *h = src->height;
    switch (op->type) {
    case OP_ENLARGE:
        *w = src->width * as_int(p[0]);
        *h = src->height * as_int(p[0]);
        return 1;
    case OP_REDUCE:
        if (as_int(p[0]) < 1) return 0;
        *w = src->width / as_int(p[0]);
        *h = src->height / as_int(p[0]);
        return 1;
    case OP_RESIZE:
        *w = as_int(p[0]);
        *h = as_int(p[1]);
        return 1;
    case OP_ROTATE: {
        int d = as_int(p[0]) % 360;
        if (d < 0) d += 360;
        if (d == 90 || d == 270) {
            *w = src->height;
            *h = src->width;
        }
        return 1;
    }
    case OP_ROTATE_ANY:
        /* an expanded canvas depends on the angle's sine and cosine */
        return op->nparams > 1 && as_int(p[1]) == 0;
    case OP_CROP:
        *w = as_int(p[2]);
        *h = as_int(p[3]);
        return 1;
    default:
        return 1;   /* point operations, filters, edges, LBP, noise */
    }
}

Image *op_apply(const Image *src, const Op *op, char *err, size_t errlen)
{
    const double *p = op->p;
    if (src == NULL) {
        set_error(err, errlen, "no image loaded");
        return NULL;
    }
    switch (op->type) {
    case OP_ENLARGE:
        return transform_enlarge(src, as_int(p[0]), err, errlen);
    case OP_REDUCE:
        return transform_reduce(src, as_int(p[0]),
                                op->nparams > 1 && p[1] != 0.0 ? REDUCE_REJECT : REDUCE_DISCARD,
                                err, errlen);
    case OP_RESIZE:
        return transform_resize_bilinear(src, as_int(p[0]), as_int(p[1]), err, errlen);
    case OP_ROTATE:
        return transform_rotate(src, as_int(p[0]), err, errlen);
    case OP_ROTATE_ANY:
        return transform_rotate_any(src, p[0], op->nparams > 1 ? as_int(p[1]) != 0 : 1,
                                    op->nparams > 2 ? as_int(p[2]) : 0, err, errlen);
    case OP_FLIP:
        return transform_flip(src, p[0] != 0.0, err, errlen);
    case OP_CROP:
        return transform_crop(src, as_int(p[0]), as_int(p[1]), as_int(p[2]), as_int(p[3]), err, errlen);
    case OP_NEGATIVE:
        return intensity_negative(src, err, errlen);
    case OP_BRIGHTNESS:
        return intensity_brightness(src, as_int(p[0]), err, errlen);
    case OP_CONTRAST:
        if (op->nparams == 1) {
            set_error(err, errlen, "contrast needs either no parameters or both LOW% and HIGH%");
            return NULL;
        }
        return intensity_contrast_stretch(src, op->nparams == 2 ? p[0] : 0.0,
                                          op->nparams == 2 ? p[1] : 100.0, err, errlen);
    case OP_GAMMA:
        return intensity_gamma(src, p[0], err, errlen);
    case OP_THRESHOLD:
        return intensity_threshold(src, as_int(p[0]), err, errlen);
    case OP_OTSU:
        return intensity_otsu(src, NULL, err, errlen);
    case OP_ADAPTIVE:
        return intensity_adaptive_threshold(src, as_int(p[0]), as_int(p[1]), err, errlen);
    case OP_EQUALIZE:
        return intensity_equalize(src, err, errlen);
    case OP_NORMALIZE:
        return intensity_normalize(src, err, errlen);
    case OP_MEAN:
        return filter_mean(src, as_int(p[0]), err, errlen);
    case OP_GAUSSIAN:
        return filter_gaussian(src, as_int(p[0]), p[1], err, errlen);
    case OP_MEDIAN:
        return filter_median(src, as_int(p[0]), err, errlen);
    case OP_ERODE:
        return filter_min(src, as_int(p[0]), err, errlen);
    case OP_DILATE:
        return filter_max(src, as_int(p[0]), err, errlen);
    case OP_UNSHARP:
        return filter_unsharp(src, as_int(p[0]), p[1], p[2], err, errlen);
    case OP_SOBEL:
        return edge_detect(src, EDGE_SOBEL, op->nparams > 0 ? p[0] : -1.0, err, errlen);
    case OP_PREWITT:
        return edge_detect(src, EDGE_PREWITT, op->nparams > 0 ? p[0] : -1.0, err, errlen);
    case OP_CANNY:
        return edge_canny(src, p[0], p[1], p[2], NULL, err, errlen);
    case OP_LBP:
        return lbp_image(src, op->nparams > 0 ? (LbpMode)as_int(p[0]) : LBP_BASIC, err, errlen);
    case OP_MEDIAN_FAST: return filter_median_fast(src, as_int(p[0]), err, errlen);
    case OP_MEDIAN_ADAPTIVE: return filter_median_adaptive(src, as_int(p[0]), err, errlen);
    case OP_SALTPEPPER:
        if (p[1] < 0) {
            set_error(err, errlen, "seed must not be negative");
            return NULL;
        }
        return noise_salt_pepper(src, p[0], (unsigned long long)as_int(p[1]), err, errlen);
    case OP_GNOISE:
        if (p[1] < 0) {
            set_error(err, errlen, "seed must not be negative");
            return NULL;
        }
        return noise_gaussian(src, p[0], (unsigned long long)as_int(p[1]), err, errlen);
    default:
        set_error(err, errlen, "unsupported operation");
        return NULL;
    }
}

