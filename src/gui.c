/*
 * gui.c - Optional graphical interface (Windows, Win32 API).
 *
 * Layout of the main window:
 *
 *   [Open...][Save as...][Undo][Redo][Restore original][Export history...]
 *   Category  v      +- Original ------+ +- Current result -+  Pipeline
 *   Operation list   |                 | |                  |  (replayable)
 *   description      +-----------------+ +------------------+
 *   PARAM 1 [    ]   +- Histogram: bars = current, line = original -+  Session log
 *   PARAM 2 [    ]   |                                              |
 *   [ Apply ]        +----------------------------------------------+
 *   OK: median 3  (256x256 -> 256x256, 2.10 ms)          <- message line
 *   Original 256x256 | Current ... min max mean ... | undo 1, redo 0 | ...
 *
 * This file is only a shell around existing code. What each control calls:
 *   Apply            gui_build_op -> op_parse_tokens (ops.c) -> session_apply
 *   Undo/Redo/Reset  session_undo / session_redo / session_reset
 *   Open             gui_confirm_discard, then session_load
 *   Save as          gui_confirm_overwrite, then session_save or bmp_save
 *   Export history   history_export (same call as menu 13)
 *   Pipeline/log     History lists, steps described by history_describe_step
 *   Histogram        histogram_compute (intensity.c)
 *   Status bar       image_stats (intensity.c)
 *   Image panes      viewer_dib_make / viewer_dib_paint (viewer.c)
 */
#ifdef _WIN32
/* Windows 7 or later; defined before any header, because MinGW's C headers
   already pick a (possibly older) default version */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WINVER
#define WINVER 0x0601
#endif
#endif
#include "gui.h"
#include "lab_window.h"
#include "history.h"
#include "image_io.h"
#include "intensity.h"
#include "session.h"
#include "util.h"
#include "viewer.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------------- */
/* Portable part: the operation form (tested by tests/test_main.c)         */
/* ---------------------------------------------------------------------- */

/* Example values shown in the form; operations not listed take none. The
 * designated initializers ([OP_MEDIAN] = ...) make the order irrelevant. */
static const char *const GUI_DEFAULTS[OP_COUNT] = {
    [OP_ENLARGE] = "2",       [OP_REDUCE] = "2",        [OP_RESIZE] = "128 128",
    [OP_ROTATE] = "90",       [OP_ROTATE_ANY] = "30",   [OP_FLIP] = "h",
    [OP_CROP] = "0 0 64 64",  [OP_BRIGHTNESS] = "40",   [OP_GAMMA] = "0.5",
    [OP_THRESHOLD] = "128",   [OP_ADAPTIVE] = "15 5",   [OP_MEAN] = "3",
    [OP_GAUSSIAN] = "5 1.4",  [OP_MEDIAN] = "3",        [OP_ERODE] = "3",
    [OP_DILATE] = "3",        [OP_UNSHARP] = "5 1 1.5", [OP_CANNY] = "1.4 20 50",
    [OP_MEDIAN_FAST] = "5", [OP_MEDIAN_ADAPTIVE] = "7",
    [OP_SALTPEPPER] = "0.1 1", [OP_GNOISE] = "15 1"
};

const char *gui_default_params(OpType type)
{
    if ((int)type < 0 || type >= OP_COUNT || GUI_DEFAULTS[type] == NULL) {
        return "";
    }
    return GUI_DEFAULTS[type];
}

int gui_param_labels(OpType type, char labels[][GUI_LABEL_LEN], int max)
{
    const OpInfo *info = op_info(type);
    char usage[128], *tok[16];
    int ntok, i, n = 0;
    if (info == NULL) {
        return 0;
    }
    snprintf(usage, sizeof usage, "%s", info->usage);
    for (i = 0; usage[i] != '\0'; i++) {
        if (usage[i] == '[' || usage[i] == ']') {
            usage[i] = ' ';   /* brackets only mark optional parameters */
        }
    }
    ntok = util_tokenize(usage, tok, 16);
    for (i = 0; i < ntok; i++) {
        if (n > 0 && ntok > info->max_params && strchr(tok[i], '|') != NULL) {
            /* a value list after a name ("EXPAND 0|1") belongs to that name */
            size_t len = strlen(labels[n - 1]);
            snprintf(labels[n - 1] + len, GUI_LABEL_LEN - len, " %s", tok[i]);
        } else if (n < max) {
            snprintf(labels[n++], GUI_LABEL_LEN, "%s", tok[i]);
        }
    }
    return n;
}

int gui_build_op(OpType type, const char *const texts[], int ntexts, Op *op,
                 char *err, size_t errlen)
{
    const OpInfo *info = op_info(type);
    char name[32], vals[GUI_MAX_PARAMS][64];
    char *tokens[GUI_MAX_PARAMS + 1];
    int i, used = 0, ntok = 1;
    if (info == NULL) {
        set_error(err, errlen, "no operation selected");
        return 0;
    }
    if (ntexts > GUI_MAX_PARAMS) {
        ntexts = GUI_MAX_PARAMS;
    }
    snprintf(name, sizeof name, "%s", info->name);
    tokens[0] = name;
    for (i = 0; i < ntexts; i++) {
        snprintf(vals[i], sizeof vals[i], "%s", texts[i] != NULL ? texts[i] : "");
        util_trim(vals[i]);
        if (vals[i][0] != '\0') {
            used = i + 1;   /* boxes after the last filled one are left out */
        }
    }
    for (i = 0; i < used; i++) {
        if (vals[i][0] == '\0') {
            char labels[GUI_MAX_PARAMS][GUI_LABEL_LEN];
            int nl = gui_param_labels(type, labels, GUI_MAX_PARAMS);
            set_error(err, errlen, "parameter %d (%s) is empty: fill it in or also clear the boxes after it",
                      i + 1, i < nl ? labels[i] : "?");
            return 0;
        }
        tokens[ntok++] = vals[i];
    }
    /* from here on exactly the same checks and messages as a script line */
    return op_parse_tokens(tokens, ntok, op, err, errlen);
}

#ifdef _WIN32

/* ---------------------------------------------------------------------- */
/* Win32 shell                                                             */
/* ---------------------------------------------------------------------- */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "comctl32.lib")
/* use the current (themed) look for buttons, lists and edit boxes */
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' " \
                        "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

/* Control and command IDs (tools/gui_check.ps1 finds the controls by them). */
enum {
    ID_OPEN = 101, ID_SAVE = 102, ID_UNDO = 103, ID_REDO = 104, ID_RESET = 105, ID_EXPORT = 106,
    ID_LAB = 107, ID_EXIT = 120, ID_STEP = 240,
    ID_CATEGORY = 201, ID_OPLIST = 202, ID_DESC = 203, ID_APPLY = 204,
    ID_PLABEL = 210,                 /* 210..213: parameter labels */
    ID_PEDIT = 220,                  /* 220..223: parameter boxes  */
    ID_PIPELINE = 230, ID_LOG = 231, ID_MESSAGE = 232, ID_STATUS = 233
};

#define GUI_BUTTONS  7
#define GUI_CAPTIONS 5

typedef struct {
    Session s;                                /* the one and only session    */
    HWND hwnd;
    HWND button[GUI_BUTTONS], caption[GUI_CAPTIONS];
    HWND category, oplist, desc, apply;
    HWND plabel[GUI_MAX_PARAMS], pedit[GUI_MAX_PARAMS];
    HWND pipeline, log, message, status, steps[5];
    HFONT font, bold;
    int dpi;
    const char *categories[OP_COUNT];         /* distinct, in table order    */
    int ncategories;
    int shown[OP_COUNT];                      /* list row -> OpType          */
    int nshown;
    int nparams;                              /* boxes of the selected op    */
    ViewerDib dib[2];                         /* 0 = original, 1 = current   */
    Histogram hist[2];
    RECT pane[2], hist_rect;
    int message_is_error;
    DWORD save_filter;                        /* 1 = P2, 2 = P5, 3 = BMP     */
} Gui;

static const char *const BUTTON_TEXT[GUI_BUTTONS] = {
    "Open...", "Save as...", "Undo", "Redo", "Restore original", "Export history...", "Analysis lab..."
};
static const int BUTTON_ID[GUI_BUTTONS] = { ID_OPEN, ID_SAVE, ID_UNDO, ID_REDO, ID_RESET, ID_EXPORT, ID_LAB };

/* Same titles as the console menu entries 4..9. */
static const char *category_title(const char *key)
{
    static const char *const map[][2] = {
        { "geometry", "Geometric transforms" }, { "intensity", "Intensity & histogram" },
        { "filter", "Spatial filters" },        { "edge", "Edge detection" },
        { "texture", "Texture (LBP)" },         { "noise", "Noise" }
    };
    size_t i;
    for (i = 0; i < sizeof map / sizeof map[0]; i++) {
        if (strcmp(map[i][0], key) == 0) {
            return map[i][1];
        }
    }
    return key;
}

static int S(const Gui *g, int v)   /* scale a 96-dpi size to the screen */
{
    return MulDiv(v, g->dpi, 96);
}

static void set_message(Gui *g, int is_error, const char *fmt, ...)
{
    char text[PATH_LEN + 2 * ERR_LEN];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    g->message_is_error = is_error;
    SetWindowTextA(g->message, text);
    InvalidateRect(g->message, NULL, TRUE);
}

static const char *file_part(const char *path)
{
    const char *p = path, *q;
    for (q = path; *q != '\0'; q++) {
        if (*q == '/' || *q == '\\') {
            p = q + 1;
        }
    }
    return p;
}

/* ---- dialogs ----------------------------------------------------------- */

static int file_dialog(Gui *g, int save, char *path, size_t n, const char *filter,
                       const char *title, const char *ext, DWORD *index)
{
    OPENFILENAMEA ofn;
    BOOL ok;
    memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = g->hwnd;
    ofn.lpstrFilter = filter;
    ofn.nFilterIndex = *index;
    ofn.lpstrFile = path;
    ofn.nMaxFile = (DWORD)n;
    ofn.lpstrTitle = title;
    ofn.lpstrDefExt = ext;
    /* NOCHANGEDIR: relative paths (data/..., scripts) keep working afterwards */
    ofn.Flags = OFN_NOCHANGEDIR | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST | (save ? 0 : OFN_FILEMUSTEXIST);
    ok = save ? GetSaveFileNameA(&ofn) : GetOpenFileNameA(&ofn);
    if (ok) {
        *index = ofn.nFilterIndex;
    }
    return ok != 0;
}

/* The menu's confirm_overwrite rule: never replace a file without asking. */
static int gui_confirm_overwrite(Gui *g, const char *path)
{
    char question[PATH_LEN + 64];
    if (!util_file_exists(path)) {
        return 1;
    }
    snprintf(question, sizeof question, "'%s' already exists.\n\nOverwrite it?", path);
    if (MessageBoxA(g->hwnd, question, "imgproc - file exists",
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
        return 1;
    }
    set_message(g, 0, "Not written; the existing file was kept.");
    return 0;
}

static void gui_refresh(Gui *g);

/* Save the current image. Returns 1 if a file was written. */
static int gui_save(Gui *g)
{
    char path[PATH_LEN] = "result.pgm", err[ERR_LEN];
    DWORD filter = g->save_filter;
    int ok;
    if (!session_has_image(&g->s)) {
        return 0;
    }
    if (!file_dialog(g, 1, path, sizeof path,
                     "PGM, ASCII P2 (*.pgm)\0*.pgm\0PGM, binary P5 (*.pgm)\0*.pgm\0BMP export (*.bmp)\0*.bmp\0",
                     "Save current image", "pgm", &filter)) {
        set_message(g, 0, "Save cancelled.");
        return 0;
    }
    g->save_filter = filter;
    if (!gui_confirm_overwrite(g, path)) {
        return 0;
    }
    if (filter == 3) {
        /* like the menu: a BMP export does not count as saving the PGM */
        ok = bmp_save(g->s.current, path, err, sizeof err);
        if (ok) {
            history_log(&g->s.history, "export_bmp %s", path);
            set_message(g, 0, "Exported %s (BMP; the image is still marked %s).", path,
                        g->s.dirty ? "unsaved as PGM" : "saved");
        }
    } else {
        ok = session_save(&g->s, path, filter == 2 ? PGM_FORMAT_P5 : PGM_FORMAT_P2, err, sizeof err);
        if (ok) {
            set_message(g, 0, "Saved %s (%s, %dx%d, maxval %d).", path, filter == 2 ? "P5" : "P2",
                        g->s.current->width, g->s.current->height, g->s.current->maxval);
        }
    }
    if (!ok) {
        set_message(g, 1, "Error: %s", err);
    }
    gui_refresh(g);
    return ok;
}

/* The menu's confirm_discard rule. Returns 1 if the current image may be
 * replaced or dropped: it has no unsaved changes, the user saved them, or
 * chose to discard them. Cancel (or closing the question) returns 0. */
static int gui_confirm_discard(Gui *g)
{
    while (session_has_image(&g->s) && g->s.dirty) {
        int answer = MessageBoxA(g->hwnd,
                                 "The current image has UNSAVED changes.\n\n"
                                 "Yes = save them first, No = discard them, Cancel = go back.",
                                 "imgproc - unsaved changes", MB_YESNOCANCEL | MB_ICONWARNING);
        if (answer == IDNO) {
            return 1;
        }
        if (answer != IDYES) {
            return 0;
        }
        gui_save(g);   /* still unsaved (cancelled, BMP, error)? then ask again */
    }
    return 1;
}

static void gui_load(Gui *g, const char *path)
{
    char err[ERR_LEN];
    if (session_load(&g->s, path, err, sizeof err)) {
        set_message(g, 0, "Loaded %s: %dx%d, maxval %d, format %s.", path, g->s.current->width,
                    g->s.current->height, g->s.current->maxval, g->s.format == PGM_FORMAT_P5 ? "P5" : "P2");
    } else {
        set_message(g, 1, "Could not load the image: %s.%s", err,
                    session_has_image(&g->s) ? " The previous image is still loaded." : "");
    }
    gui_refresh(g);
}

static void gui_open(Gui *g)
{
    char path[PATH_LEN] = "";
    DWORD filter = 1;
    if (!gui_confirm_discard(g)) {
        set_message(g, 0, "Open cancelled; current image kept.");
        return;
    }
    if (file_dialog(g, 0, path, sizeof path, "PGM images (*.pgm)\0*.pgm\0All files (*.*)\0*.*\0",
                    "Open PGM image", "pgm", &filter)) {
        gui_load(g, path);
    }
}

static void gui_export_history(Gui *g)
{
    char path[PATH_LEN] = "history.txt", err[ERR_LEN];
    DWORD filter = 1;
    if (!session_has_image(&g->s) ||
        !file_dialog(g, 1, path, sizeof path, "Script / text (*.txt)\0*.txt\0All files (*.*)\0*.*\0",
                     "Export history as a replayable script", "txt", &filter) ||
        !gui_confirm_overwrite(g, path)) {
        return;
    }
    /* same call as menu 13: a save line only if the image is still the saved one */
    if (history_export(&g->s.history, path, g->s.dirty ? NULL : g->s.last_saved, err, sizeof err)) {
        set_message(g, 0, "History written to %s (replay with: imgproc --script \"%s\")", path, path);
    } else {
        set_message(g, 1, "Error: %s", err);
    }
    gui_refresh(g);
}

/* ---- operation form ---------------------------------------------------- */

static int selected_op(const Gui *g)
{
    int row = (int)SendMessageA(g->oplist, LB_GETCURSEL, 0, 0);
    return row >= 0 && row < g->nshown ? g->shown[row] : -1;
}

/* Show the description, labels and example values of the selected op. */
static void gui_select_operation(Gui *g)
{
    char labels[GUI_MAX_PARAMS][GUI_LABEL_LEN], defaults[64], text[GUI_LABEL_LEN + 16];
    char *vals[GUI_MAX_PARAMS];
    int type = selected_op(g), i, n = 0, nval = 0;
    const OpInfo *info = type >= 0 ? op_info((OpType)type) : NULL;
    if (info != NULL) {
        n = gui_param_labels((OpType)type, labels, GUI_MAX_PARAMS);
        snprintf(defaults, sizeof defaults, "%s", gui_default_params((OpType)type));
        nval = util_tokenize(defaults, vals, GUI_MAX_PARAMS);
    }
    SetWindowTextA(g->desc, info != NULL ? info->description : "");
    SetWindowTextA(g->caption[2], n > 0 ? "Parameters" : "Parameters: none");
    for (i = 0; i < GUI_MAX_PARAMS; i++) {
        int show = i < n;
        if (show) {
            snprintf(text, sizeof text, "%s%s", labels[i], i >= info->min_params ? " (optional)" : "");
            SetWindowTextA(g->plabel[i], text);
            SetWindowTextA(g->pedit[i], i < nval ? vals[i] : "");
        }
        ShowWindow(g->plabel[i], show ? SW_SHOW : SW_HIDE);
        ShowWindow(g->pedit[i], show ? SW_SHOW : SW_HIDE);
    }
    g->nparams = n;
    EnableWindow(g->apply, info != NULL && session_has_image(&g->s));
}

/* Fill the operation list with the operations of the chosen category. */
static void gui_fill_operations(Gui *g)
{
    int cat = (int)SendMessageA(g->category, CB_GETCURSEL, 0, 0), i;
    SendMessageA(g->oplist, LB_RESETCONTENT, 0, 0);
    g->nshown = 0;
    for (i = 0; i < OP_COUNT && cat >= 0 && cat < g->ncategories; i++) {
        const OpInfo *info = op_info((OpType)i);
        char row[96];
        if (strcmp(info->category, g->categories[cat]) == 0) {
            snprintf(row, sizeof row, "%s %s", info->name, info->usage);
            SendMessageA(g->oplist, LB_ADDSTRING, 0, (LPARAM)row);
            g->shown[g->nshown++] = i;
        }
    }
    SendMessageA(g->oplist, LB_SETCURSEL, 0, 0);
    gui_select_operation(g);
}

static void gui_apply(Gui *g)
{
    char texts[GUI_MAX_PARAMS][64], err[ERR_LEN], text[128];
    const char *ptr[GUI_MAX_PARAMS] = { NULL };
    int type = selected_op(g), i, ow, oh;
    Op op;
    if (!session_has_image(&g->s) || type < 0) {
        set_message(g, 1, "Open an image and select an operation first.");
        return;
    }
    for (i = 0; i < g->nparams; i++) {
        GetWindowTextA(g->pedit[i], texts[i], (int)sizeof texts[i]);
        ptr[i] = texts[i];
    }
    if (!gui_build_op((OpType)type, ptr, g->nparams, &op, err, sizeof err)) {
        set_message(g, 1, "Invalid parameters: %s", err);
        return;
    }
    op_format(&op, text, sizeof text);
    ow = g->s.current->width;
    oh = g->s.current->height;
    if (session_apply(&g->s, &op, err, sizeof err)) {
        set_message(g, 0, "OK: %s  (%dx%d -> %dx%d, %.2f ms)", text, ow, oh, g->s.current->width,
                    g->s.current->height, g->s.last_op_seconds * 1000.0);
    } else {
        set_message(g, 1, "FAILED: %s - %s. The current image was not changed.", text, err);
    }
    gui_refresh(g);
}

/* ---- showing the session ---------------------------------------------- */

static void enable(Gui *g, int index, int on)
{
    EnableWindow(g->button[index], on);
    EnableMenuItem(GetMenu(g->hwnd), (UINT)BUTTON_ID[index], MF_BYCOMMAND | (on ? MF_ENABLED : MF_GRAYED));
}

/* Add a line to a list box and widen its horizontal scroll range if needed. */
static void list_add(Gui *g, HWND list, const char *text, int *widest)
{
    HDC dc = GetDC(list);
    HGDIOBJ old = SelectObject(dc, g->font);
    SIZE sz;
    if (GetTextExtentPoint32A(dc, text, (int)strlen(text), &sz) && sz.cx + S(g, 8) > *widest) {
        *widest = sz.cx + S(g, 8);
    }
    SelectObject(dc, old);
    ReleaseDC(list, dc);
    SendMessageA(list, LB_ADDSTRING, 0, (LPARAM)text);
}

/* Bring every part of the window up to date with the session. */
static void gui_refresh(Gui *g)
{
    char text[PATH_LEN + 256], step[160];
    const History *h = &g->s.history;
    int has = session_has_image(&g->s), wide_pipeline = 0, wide_log = 0;
    size_t i;

    viewer_dib_free(&g->dib[0]);
    viewer_dib_free(&g->dib[1]);
    memset(g->hist, 0, sizeof g->hist);
    if (has) {
        if (!viewer_dib_make(&g->dib[0], g->s.original) || !viewer_dib_make(&g->dib[1], g->s.current)) {
            set_message(g, 1, "Out of memory: the images cannot be displayed.");
        }
        histogram_compute(g->s.original, &g->hist[0]);
        histogram_compute(g->s.current, &g->hist[1]);
    }

    /* pipeline (what replaying reproduces) and the full session log */
    SendMessageA(g->pipeline, LB_RESETCONTENT, 0, 0);
    if (has) {
        snprintf(text, sizeof text, "0. Load image (%s)", file_part(h->source));
        list_add(g, g->pipeline, text, &wide_pipeline);
        for (i = 0; i < h->pipeline.count; i++) {
            history_describe_step(h->pipeline.items[i], step, sizeof step);
            snprintf(text, sizeof text, "%lu. %s   [%s]", (unsigned long)(i + 1), step, h->pipeline.items[i]);
            list_add(g, g->pipeline, text, &wide_pipeline);
        }
    }
    SendMessageA(g->log, LB_RESETCONTENT, 0, 0);
    for (i = 0; i < h->log.count; i++) {
        snprintf(text, sizeof text, "%lu. %s", (unsigned long)(i + 1), h->log.items[i]);
        list_add(g, g->log, text, &wide_log);
    }
    SendMessageA(g->pipeline, LB_SETHORIZONTALEXTENT, (WPARAM)wide_pipeline, 0);
    SendMessageA(g->log, LB_SETHORIZONTALEXTENT, (WPARAM)wide_log, 0);
    SendMessageA(g->pipeline, LB_SETTOPINDEX, h->pipeline.count, 0);
    SendMessageA(g->log, LB_SETTOPINDEX, h->log.count > 0 ? h->log.count - 1 : 0, 0);

    enable(g, 1, has);
    enable(g, 2, g->s.undo_count > 0);
    enable(g, 3, g->s.redo_count > 0);
    enable(g, 4, has);
    enable(g, 5, has);
    enable(g, 6, has);
    for (i = 0; i < 5; i++) EnableWindow(g->steps[i], h->pipeline.count > 0);
    EnableWindow(g->apply, has && selected_op(g) >= 0);

    snprintf(text, sizeof text, "%s%s - imgproc GUI", has ? file_part(g->s.filename) : "no image",
             g->s.dirty ? " *" : "");
    SetWindowTextA(g->hwnd, text);

    if (has) {
        ImageStats st;
        image_stats(g->s.current, &st);
        snprintf(text, sizeof text,
                 " Original %dx%d   |   Current %dx%d, maxval %d:  min %d  max %d  mean %.2f  std.dev %.2f  "
                 "median %.1f  entropy %.3f bits   |   undo %d, redo %d   |   %s",
                 g->s.original->width, g->s.original->height, g->s.current->width, g->s.current->height,
                 g->s.current->maxval, st.min, st.max, st.mean, st.stddev, st.median, st.entropy,
                 g->s.undo_count, g->s.redo_count, g->s.dirty ? "UNSAVED changes" : "no unsaved changes");
    } else {
        snprintf(text, sizeof text, " No image loaded - use Open... (Ctrl+O)");
    }
    SetWindowTextA(g->status, text);
    InvalidateRect(g->hwnd, NULL, FALSE);
}

static void paint_pane(Gui *g, HDC dc, int which)
{
    const Image *img = which == 0 ? g->s.original : g->s.current;
    RECT r = g->pane[which], area = r;
    HBRUSH dark = CreateSolidBrush(RGB(45, 45, 48));
    char title[160];
    int pad = S(g, 4);
    area.top += S(g, 22);
    FillRect(dc, &area, dark);
    DeleteObject(dark);
    snprintf(title, sizeof title, "%s", which == 0 ? "Original" : "Current result");
    if (img != NULL && g->dib[which].info != NULL) {
        double zoom = viewer_dib_paint(&g->dib[which], dc, area.left + pad, area.top + pad,
                                       area.right - area.left - 2 * pad, area.bottom - area.top - 2 * pad);
        snprintf(title, sizeof title, "%s   %dx%d, maxval %d, zoom %.0f%%", which == 0 ? "Original" : "Current result",
                 img->width, img->height, img->maxval, zoom * 100.0);
    } else {
        SetTextColor(dc, RGB(200, 200, 200));
        DrawTextA(dc, "No image - File > Open", -1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(dc, g->bold);
    SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
    TextOutA(dc, r.left, r.top + S(g, 2), title, (int)strlen(title));
    SelectObject(dc, g->font);
}

/* Histogram of the current image as bars, the original's as a line. Bar
 * heights are proportional to sqrt(count): with a linear scale one dominant
 * bin (e.g. the black background after Sobel) would hide all the others. */
static void paint_histogram(Gui *g, HDC dc)
{
    RECT r = g->hist_rect, plot;
    POINT pts[256];
    unsigned long peak = 0;
    char text[160];
    int i, pw, ph, lbl = S(g, 20);
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255)), bar = CreateSolidBrush(RGB(70, 120, 190));
    HPEN line = CreatePen(PS_SOLID, S(g, 2), RGB(230, 120, 20)), old_pen;

    SelectObject(dc, g->bold);
    SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
    TextOutA(dc, r.left, r.top + S(g, 2), "Histogram", 9);
    SelectObject(dc, g->font);
    snprintf(text, sizeof text, "(256 bins over 0..255, height ~ sqrt(count))   blue bars: current result   "
                                "orange line: original");
    TextOutA(dc, r.left + S(g, 80), r.top + S(g, 2), text, (int)strlen(text));
    plot.left = r.left;
    plot.top = r.top + lbl + S(g, 2);
    plot.right = r.right;
    plot.bottom = r.bottom - lbl;
    FillRect(dc, &plot, white);
    FrameRect(dc, &plot, (HBRUSH)GetStockObject(GRAY_BRUSH));
    InflateRect(&plot, -S(g, 4), -S(g, 4));
    pw = plot.right - plot.left;
    ph = plot.bottom - plot.top;
    for (i = 0; i < 256; i++) {
        if (g->hist[0].counts[i] > peak) peak = g->hist[0].counts[i];
        if (g->hist[1].counts[i] > peak) peak = g->hist[1].counts[i];
    }
    if (peak > 0 && pw > 0 && ph > 0) {
        for (i = 0; i < 256; i++) {
            RECT b;
            b.left = plot.left + i * pw / 256;
            b.right = plot.left + (i + 1) * pw / 256;
            if (b.right <= b.left) b.right = b.left + 1;
            b.bottom = plot.bottom;
            b.top = plot.bottom - (int)(sqrt((double)g->hist[1].counts[i] / peak) * ph);
            FillRect(dc, &b, bar);
            pts[i].x = plot.left + (2 * i + 1) * pw / 512;
            pts[i].y = plot.bottom - (int)(sqrt((double)g->hist[0].counts[i] / peak) * ph);
        }
        old_pen = (HPEN)SelectObject(dc, line);
        Polyline(dc, pts, 256);
        SelectObject(dc, old_pen);
        snprintf(text, sizeof text, "highest bin: %lu pixels", peak);
        TextOutA(dc, plot.right - S(g, 160), r.bottom - lbl + S(g, 3), text, (int)strlen(text));
    }
    TextOutA(dc, plot.left, r.bottom - lbl + S(g, 3), "0", 1);
    TextOutA(dc, plot.left + pw / 2 - S(g, 8), r.bottom - lbl + S(g, 3), "128", 3);
    TextOutA(dc, plot.right - S(g, 20), r.bottom - lbl + S(g, 3), "255", 3);
    DeleteObject(white);
    DeleteObject(bar);
    DeleteObject(line);
}

static void gui_paint(Gui *g)
{
    PAINTSTRUCT ps;
    RECT rc;
    HDC dc = BeginPaint(g->hwnd, &ps), mem;
    HBITMAP bmp;
    HGDIOBJ old_bmp, old_font;
    GetClientRect(g->hwnd, &rc);
    if (rc.right > 0 && rc.bottom > 0) {
        /* draw into an off-screen bitmap first, so resizing does not flicker */
        mem = CreateCompatibleDC(dc);
        bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        if (mem != NULL && bmp != NULL) {
            old_bmp = SelectObject(mem, bmp);
            old_font = SelectObject(mem, g->font);
            SetBkMode(mem, TRANSPARENT);
            FillRect(mem, &rc, GetSysColorBrush(COLOR_BTNFACE));
            paint_pane(g, mem, 0);
            paint_pane(g, mem, 1);
            paint_histogram(g, mem);
            BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old_font);
            SelectObject(mem, old_bmp);
        }
        if (bmp != NULL) DeleteObject(bmp);
        if (mem != NULL) DeleteDC(mem);
    }
    EndPaint(g->hwnd, &ps);
}

/* ---- creating and arranging the controls ------------------------------ */

static HWND add_control(Gui *g, const char *cls, const char *text, DWORD style, DWORD exstyle, int id)
{
    HWND h = CreateWindowExA(exstyle, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g->hwnd,
                             (HMENU)(INT_PTR)id, GetModuleHandleA(NULL), NULL);
    SendMessageA(h, WM_SETFONT, (WPARAM)g->font, FALSE);
    return h;
}

static void gui_create_controls(Gui *g)
{
    static const char *const captions[GUI_CAPTIONS] = {
        "Category", "Operation", "Parameters", "Pipeline (replayable history)", "Session log"
    };
    const DWORD list = WS_VSCROLL | WS_HSCROLL | LBS_NOINTEGRALHEIGHT;
    int i, j;
    for (i = 0; i < GUI_BUTTONS; i++) {
        g->button[i] = add_control(g, "BUTTON", BUTTON_TEXT[i], BS_PUSHBUTTON | WS_TABSTOP, 0, BUTTON_ID[i]);
    }
    for (i = 0; i < GUI_CAPTIONS; i++) {
        g->caption[i] = add_control(g, "STATIC", captions[i], SS_LEFT, 0, -1);
    }
    g->category = add_control(g, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, ID_CATEGORY);
    g->oplist = add_control(g, "LISTBOX", "", WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_TABSTOP,
                            WS_EX_CLIENTEDGE, ID_OPLIST);
    g->desc = add_control(g, "STATIC", "", SS_LEFT | SS_NOPREFIX, 0, ID_DESC);
    for (i = 0; i < GUI_MAX_PARAMS; i++) {
        g->plabel[i] = add_control(g, "STATIC", "", SS_LEFT | SS_CENTERIMAGE, 0, ID_PLABEL + i);
        g->pedit[i] = add_control(g, "EDIT", "", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_PEDIT + i);
    }
    g->apply = add_control(g, "BUTTON", "Apply", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, ID_APPLY);
    g->pipeline = add_control(g, "LISTBOX", "", list | LBS_NOTIFY | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_PIPELINE);
    for (i = 0; i < 5; i++) {
        static const char *const labels[] = {"Replace", "Delete", "Up", "Down", "On/off"};
        g->steps[i] = add_control(g, "BUTTON", labels[i], BS_PUSHBUTTON | WS_TABSTOP, 0, ID_STEP+i);
    }
    g->log = add_control(g, "LISTBOX", "", list | LBS_NOSEL, WS_EX_CLIENTEDGE, ID_LOG);
    g->message = add_control(g, "STATIC", "", SS_LEFTNOWORDWRAP | SS_CENTERIMAGE | SS_NOPREFIX, 0, ID_MESSAGE);
    g->status = add_control(g, "STATIC", "", SS_LEFTNOWORDWRAP | SS_CENTERIMAGE | SS_NOPREFIX | SS_SUNKEN, 0,
                            ID_STATUS);

    /* categories in the order of the operation table, so none can be missed */
    for (i = 0; i < OP_COUNT; i++) {
        const char *cat = op_info((OpType)i)->category;
        for (j = 0; j < g->ncategories && strcmp(g->categories[j], cat) != 0; j++) {
        }
        if (j == g->ncategories) {
            g->categories[g->ncategories++] = cat;
            SendMessageA(g->category, CB_ADDSTRING, 0, (LPARAM)category_title(cat));
        }
    }
    SendMessageA(g->category, CB_SETCURSEL, 0, 0);
    gui_fill_operations(g);
}

static void place(HWND h, int x, int y, int w, int hgt)
{
    MoveWindow(h, x, y, w < 1 ? 1 : w, hgt < 1 ? 1 : hgt, TRUE);
}

static void gui_layout(Gui *g)
{
    RECT rc;
    int pad = S(g, 8), lbl = S(g, 18), row = S(g, 26), lw = S(g, 260), rw = S(g, 280);
    int status_h = S(g, 24), msg_h = S(g, 22), hist_h, x, y, i, top, bottom, list_h, half, cx, cw;
    GetClientRect(g->hwnd, &rc);
    x = pad;
    for (i = 0; i < GUI_BUTTONS; i++) {
        int bw = S(g, i >= 4 ? 128 : 92);
        place(g->button[i], x, pad, bw, S(g, 28));
        x += bw + S(g, 6);
    }
    top = pad + S(g, 28) + pad;
    bottom = rc.bottom - status_h - msg_h - S(g, 6);
    place(g->status, 0, rc.bottom - status_h, rc.right, status_h);
    place(g->message, pad, rc.bottom - status_h - msg_h - S(g, 3), rc.right - 2 * pad, msg_h);

    /* left column: the operation form */
    y = top;
    place(g->caption[0], pad, y, lw, lbl);
    place(g->category, pad, y + lbl, lw, S(g, 220));     /* height includes the drop-down list */
    y += lbl + row + S(g, 6);
    place(g->caption[1], pad, y, lw, lbl);
    y += lbl;
    list_h = bottom - y - (S(g, 50) + lbl + GUI_MAX_PARAMS * row + S(g, 44));
    if (list_h < S(g, 60)) list_h = S(g, 60);
    place(g->oplist, pad, y, lw, list_h);
    y += list_h + S(g, 4);
    place(g->desc, pad, y, lw, S(g, 46));
    y += S(g, 50);
    place(g->caption[2], pad, y, lw, lbl);
    y += lbl;
    for (i = 0; i < GUI_MAX_PARAMS; i++) {
        place(g->plabel[i], pad, y + i * row, S(g, 150), row - S(g, 4));
        place(g->pedit[i], pad + S(g, 152), y + i * row, lw - S(g, 152), row - S(g, 4));
    }
    y += GUI_MAX_PARAMS * row + S(g, 6);
    place(g->apply, pad, y, lw, S(g, 32));

    /* right column: pipeline and session log */
    x = rc.right - pad - rw;
    half = (bottom - top - 2 * lbl - pad) / 2;
    place(g->caption[3], x, top, rw, lbl);
    place(g->pipeline, x, top + lbl, rw, half - row - 2);
    for (i = 0; i < 5; i++) {
        int pos[] = {0, 68, 126, 163, 220, 280};
        place(g->steps[i], x + S(g, pos[i]), top + lbl + half-row, S(g, pos[i+1]-pos[i])-1, row);
    }
    place(g->caption[4], x, top + lbl + half + pad, rw, lbl);
    place(g->log, x, top + 2 * lbl + half + pad, rw, bottom - (top + 2 * lbl + half + pad));

    /* centre: the two images side by side, the histogram below them */
    cx = pad + lw + 2 * pad;
    cw = x - 2 * pad - cx;
    hist_h = (bottom - top) / 3;
    if (hist_h > S(g, 200)) hist_h = S(g, 200);
    SetRect(&g->pane[0], cx, top, cx + (cw - pad) / 2, bottom - hist_h - pad);
    SetRect(&g->pane[1], cx + (cw + pad) / 2, top, cx + cw, bottom - hist_h - pad);
    SetRect(&g->hist_rect, cx, bottom - hist_h, cx + cw, bottom);
    InvalidateRect(g->hwnd, NULL, FALSE);
}

/* ---- window procedure --------------------------------------------------- */

/* Selecting an existing step copies its canonical parameters to the form. */
static void select_step(Gui *g)
{
    int row = (int)SendMessageA(g->pipeline, LB_GETCURSEL, 0, 0), i, count;
    const char *cmd;
    char text[160], *tok[GUI_MAX_PARAMS+1];
    Op op;
    if (row < 1 || (size_t)row > g->s.history.pipeline.count) return;
    cmd = g->s.history.pipeline.items[row-1];
    if (!strncmp(cmd, "# off ", 6)) cmd += 6;
    if (!op_parse_line(cmd, &op, NULL, 0)) return;
    for (i = 0; i < g->ncategories; i++) {
        if (!strcmp(g->categories[i], op_info(op.type)->category)) break;
    }
    SendMessageA(g->category, CB_SETCURSEL, i, 0);
    gui_fill_operations(g);
    for (i = 0; i < g->nshown; i++) if (g->shown[i] == (int)op.type) break;
    SendMessageA(g->oplist, LB_SETCURSEL, i, 0);
    gui_select_operation(g);
    snprintf(text, sizeof text, "%s", cmd);
    count = util_tokenize(text, tok, GUI_MAX_PARAMS+1);
    for (i = 0; i < g->nparams; i++) SetWindowTextA(g->pedit[i], i+1 < count ? tok[i+1] : "");
    set_message(g, 0, "Step %d selected. Change the form and click Replace to edit. Apply appends a new step.", row);
}

static void change_step(Gui *g, StepAction action)
{
    int row = (int)SendMessageA(g->pipeline, LB_GETCURSEL, 0, 0), i;
    char err[ERR_LEN], values[GUI_MAX_PARAMS][64];
    const char *args[GUI_MAX_PARAMS] = {NULL};
    Op op;
    if (row <= 0) { set_message(g, 1, "Select an operation in the pipeline first."); return; }
    if (action == STEP_EDIT) {
        for (i = 0; i < g->nparams; i++) {
            GetWindowTextA(g->pedit[i], values[i], 64);
            args[i] = values[i];
        }
        if (!gui_build_op((OpType)selected_op(g), args, g->nparams, &op, err, sizeof err)) {
            set_message(g, 1, "%s", err);
            return;
        }
    }
    if (!session_edit(&g->s, (size_t)row, action, action == STEP_EDIT ? &op : NULL, err, sizeof err)) {
        set_message(g, 1, "Pipeline unchanged: %s", err);
        return;
    }
    gui_refresh(g);
    if (action == STEP_UP) row--;
    if (action == STEP_DOWN) row++;
    if ((size_t)row > g->s.history.pipeline.count) row--;
    SendMessageA(g->pipeline, LB_SETCURSEL, row, 0);
    if (row > 0) select_step(g);
    set_message(g, 0, "Pipeline rebuilt from original. Undo restores the previous sequence.");
}

static void gui_command(Gui *g, int id, int code)
{
    char label[128], err[ERR_LEN];
    switch (id) {
    case ID_PIPELINE:
        if (code == LBN_SELCHANGE) select_step(g);
        break;
    case ID_STEP: case ID_STEP+1: case ID_STEP+2: case ID_STEP+3: case ID_STEP+4:
        change_step(g, (StepAction)(id-ID_STEP));
        break;
    case ID_LAB:
        if (session_has_image(&g->s) && lab_window(g->hwnd, g->font, g->bold, g->dpi, &g->s)) {
            gui_refresh(g);
            set_message(g, 0, "Lab result applied. Undo restores the input.");
        }
        break;
    case ID_OPEN: gui_open(g); break;
    case ID_SAVE: gui_save(g); break;
    case ID_EXPORT: gui_export_history(g); break;
    case ID_EXIT: PostMessageA(g->hwnd, WM_CLOSE, 0, 0); break;
    case ID_UNDO:
        if (session_undo(&g->s, label, sizeof label, err, sizeof err)) {
            set_message(g, 0, "Undone: %s", label);
        } else {
            set_message(g, 1, "Undo: %s", err);
        }
        gui_refresh(g);
        break;
    case ID_REDO:
        if (session_redo(&g->s, label, sizeof label, err, sizeof err)) {
            set_message(g, 0, "Redone: %s", label);
        } else {
            set_message(g, 1, "Redo: %s", err);
        }
        gui_refresh(g);
        break;
    case ID_RESET:
        if (session_reset(&g->s, err, sizeof err)) {
            set_message(g, 0, "Original restored (Undo brings the previous result back).");
        } else {
            set_message(g, 1, "Restore original: %s", err);
        }
        gui_refresh(g);
        break;
    case IDOK:            /* Enter key */
    case ID_APPLY: gui_apply(g); break;
    case ID_CATEGORY:
        if (code == CBN_SELCHANGE) gui_fill_operations(g);
        break;
    case ID_OPLIST:
        if (code == LBN_SELCHANGE) gui_select_operation(g);
        if (code == LBN_DBLCLK) gui_apply(g);
        break;
    default: break;
    }
}

static LRESULT CALLBACK gui_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    Gui *g = (Gui *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE:
        g = (Gui *)((CREATESTRUCTA *)lp)->lpCreateParams;
        g->hwnd = hwnd;
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)g);
        gui_create_controls(g);
        return 0;
    case WM_SIZE:
        if (g != NULL) gui_layout(g);
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lp)->ptMinTrackSize.x = g != NULL ? S(g, 900) : 900;
        ((MINMAXINFO *)lp)->ptMinTrackSize.y = g != NULL ? S(g, 600) : 600;
        return 0;
    case WM_ERASEBKGND:
        return 1;   /* WM_PAINT fills the whole window */
    case WM_PAINT:
        if (g == NULL) break;
        gui_paint(g);
        return 0;
    case WM_CTLCOLORSTATIC:
        if (g == NULL) break;
        SetBkColor((HDC)wp, GetSysColor(COLOR_BTNFACE));
        if ((HWND)lp == g->message) {
            SetTextColor((HDC)wp, g->message_is_error ? RGB(190, 0, 0) : RGB(0, 110, 0));
        }
        return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    case WM_COMMAND:
        if (g != NULL) gui_command(g, LOWORD(wp), HIWORD(wp));
        return 0;
    case WM_CLOSE:
        if (g == NULL || gui_confirm_discard(g)) {
            DestroyWindow(hwnd);
        } else {
            set_message(g, 0, "Close cancelled; the image is still open.");
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static HMENU gui_create_menu(void)
{
    HMENU bar = CreateMenu(), file = CreatePopupMenu(), edit = CreatePopupMenu();
    AppendMenuA(file, MF_STRING, ID_OPEN, "&Open image...\tCtrl+O");
    AppendMenuA(file, MF_STRING, ID_SAVE, "&Save image as...\tCtrl+S");
    AppendMenuA(file, MF_STRING, ID_EXPORT, "&Export history...");
    AppendMenuA(file, MF_SEPARATOR, 0, NULL);
    AppendMenuA(file, MF_STRING, ID_EXIT, "E&xit");
    AppendMenuA(edit, MF_STRING, ID_UNDO, "&Undo\tCtrl+Z");
    AppendMenuA(edit, MF_STRING, ID_REDO, "&Redo\tCtrl+Y");
    AppendMenuA(edit, MF_STRING, ID_RESET, "Restore &original");
    AppendMenuA(bar, MF_POPUP, (UINT_PTR)file, "&File");
    AppendMenuA(bar, MF_POPUP, (UINT_PTR)edit, "&Edit");
    AppendMenuA(bar, MF_STRING, ID_LAB, "&Analysis lab...");
    return bar;
}

int gui_available(void)
{
    return 1;
}

int gui_run(const char *initial_path)
{
    static const char *cls = "ImgprocGuiWindow";
    ACCEL keys[4] = { { FCONTROL | FVIRTKEY, 'O', ID_OPEN }, { FCONTROL | FVIRTKEY, 'S', ID_SAVE },
                      { FCONTROL | FVIRTKEY, 'Z', ID_UNDO }, { FCONTROL | FVIRTKEY, 'Y', ID_REDO } };
    INITCOMMONCONTROLSEX icc;
    NONCLIENTMETRICSA ncm;
    WNDCLASSA wc;
    HACCEL accel;
    RECT work;
    MSG msg;
    HDC screen;
    Gui g;
    int w, h, rc = 0;

    memset(&g, 0, sizeof g);
    session_init(&g.s);
    g.save_filter = 1;
    SetProcessDPIAware();   /* sharp text on high-dpi screens; sizes are scaled by S() */
    icc.dwSize = sizeof icc;
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);
    screen = GetDC(NULL);
    g.dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(NULL, screen);
    if (g.dpi < 96) g.dpi = 96;
    memset(&ncm, 0, sizeof ncm);
    ncm.cbSize = sizeof ncm;
    if (SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0)) {
        g.font = CreateFontIndirectA(&ncm.lfMessageFont);
        ncm.lfMessageFont.lfWeight = FW_BOLD;
        g.bold = CreateFontIndirectA(&ncm.lfMessageFont);
    }
    if (g.font == NULL) g.font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    if (g.bold == NULL) g.bold = g.font;

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = gui_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = cls;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    if (!RegisterClassA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        rc = 1;
    }
    if (rc == 0) {
        /* 1280x820 (at 96 dpi), but never larger than the screen's work area */
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        w = S(&g, 1280);
        h = S(&g, 820);
        if (w > work.right - work.left) w = work.right - work.left;
        if (h > work.bottom - work.top) h = work.bottom - work.top;
        if (CreateWindowExA(0, cls, "imgproc GUI", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                            CW_USEDEFAULT, w, h, NULL, gui_create_menu(), wc.hInstance, &g) == NULL) {
            rc = 1;
        }
    }
    if (rc == 0) {
        gui_refresh(&g);
        if (initial_path != NULL) {
            gui_load(&g, initial_path);
        } else {
            set_message(&g, 0, "Open a PGM image to start (File > Open, Ctrl+O).");
        }
        /* as in viewer.c: the first ShowWindow may get the start-up state of
           the console (e.g. hidden), so ask again if needed */
        ShowWindow(g.hwnd, SW_SHOWNORMAL);
        if (!IsWindowVisible(g.hwnd) || IsIconic(g.hwnd)) {
            ShowWindow(g.hwnd, SW_SHOWNORMAL);
        }
        UpdateWindow(g.hwnd);
        SetForegroundWindow(g.hwnd);
        accel = CreateAcceleratorTableA(keys, 4);
        while (GetMessageA(&msg, NULL, 0, 0) > 0) {
            /* keyboard shortcuts, then Tab/Enter handling for the controls */
            if (accel != NULL && TranslateAcceleratorA(g.hwnd, accel, &msg)) continue;
            if (IsDialogMessageA(g.hwnd, &msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (accel != NULL) DestroyAcceleratorTable(accel);
    }
    viewer_dib_free(&g.dib[0]);
    viewer_dib_free(&g.dib[1]);
    if (g.bold != g.font) DeleteObject(g.bold);
    DeleteObject(g.font);
    session_free(&g.s);
    return rc;
}

#else   /* not Windows: the console menu is the interface */

int gui_available(void)
{
    return 0;
}

int gui_run(const char *initial_path)
{
    (void)initial_path;
    return 2;
}

#endif
