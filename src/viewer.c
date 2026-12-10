/*
 * viewer.c - ASCII preview and Win32 GDI image window.
 */
#include "viewer.h"
#include "history.h"
#include "intensity.h"
#include "ops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void viewer_ascii(const Image *img, int cols)
{
    /* dark -> bright ramp */
    static const char ramp[] = " .:-=+*#%@";
    const int levels = (int)(sizeof ramp - 1);
    int rows, x, y;
    double sx, sy;
    if (img == NULL) {
        return;
    }
    if (cols < 16) cols = 16;
    if (cols > img->width) cols = img->width;
    /* console characters are about twice as tall as wide */
    rows = (int)((double)img->height * cols / img->width / 2.0 + 0.5);
    if (rows < 1) rows = 1;
    if (rows > img->height) rows = img->height;
    sx = (double)img->width / cols;
    sy = (double)img->height / rows;
    printf("  +");
    for (x = 0; x < cols; x++) putchar('-');
    printf("+\n");
    for (y = 0; y < rows; y++) {
        printf("  |");
        for (x = 0; x < cols; x++) {
            /* average the block that maps to this character */
            int x0 = (int)(x * sx), x1 = (int)((x + 1) * sx);
            int y0 = (int)(y * sy), y1 = (int)((y + 1) * sy);
            long sum = 0, cnt = 0;
            int i, j, idx;
            if (x1 <= x0) x1 = x0 + 1;
            if (y1 <= y0) y1 = y0 + 1;
            for (j = y0; j < y1 && j < img->height; j++) {
                for (i = x0; i < x1 && i < img->width; i++) {
                    sum += IMG_AT(img, i, j);
                    cnt++;
                }
            }
            idx = cnt > 0 ? (int)((double)sum / cnt * (levels - 1) / img->maxval + 0.5) : 0;
            if (idx < 0) idx = 0;
            if (idx >= levels) idx = levels - 1;
            putchar(ramp[idx]);
        }
        printf("|\n");
    }
    printf("  +");
    for (x = 0; x < cols; x++) putchar('-');
    printf("+\n");
}

/* ---------------------------------------------------------------------- */
/* Text output of analysis results (kept out of the processing modules)    */
/* ---------------------------------------------------------------------- */

void viewer_histogram(const Histogram *h, int bars, int height)
{
    unsigned long groups[256];
    unsigned long peak = 0;
    int per, b, r, i;
    if (bars < 8) bars = 8;
    if (bars > 128) bars = 128;
    if (height < 4) height = 4;
    per = (256 + bars - 1) / bars;
    bars = (256 + per - 1) / per;
    for (b = 0; b < bars; b++) {
        groups[b] = 0;
        for (i = b * per; i < (b + 1) * per && i < 256; i++) {
            groups[b] += h->counts[i];
        }
        if (groups[b] > peak) {
            peak = groups[b];
        }
    }
    if (peak == 0) {
        printf("  (empty histogram)\n");
        return;
    }
    for (r = height; r >= 1; r--) {
        printf("  |");
        for (b = 0; b < bars; b++) {
            double level = (double)groups[b] * height / (double)peak;
            putchar(level >= r ? '#' : (level >= r - 0.5 ? '.' : ' '));
        }
        putchar('\n');
    }
    printf("  +");
    for (b = 0; b < bars; b++) {
        putchar('-');
    }
    printf("\n   0%*s255   (each column = %d bins, peak column = %lu pixels)\n",
           bars - 4, "", per, peak);
}

void viewer_history(const History *h)
{
    size_t i;
    printf("  Effective pipeline (%lu operation%s):\n    Load image (%s)",
           (unsigned long)h->pipeline.count, h->pipeline.count == 1 ? "" : "s",
           h->source[0] ? h->source : "none");
    for (i = 0; i < h->pipeline.count; i++) {
        char step[160];
        history_describe_step(h->pipeline.items[i], step, sizeof step);
        printf(" -> %s", step);
        if ((i + 1) % 3 == 0 && i + 1 < h->pipeline.count) {
            printf("\n   ");
        }
    }
    if (h->pipeline.count > 0) {
        printf("\n  As commands:");
        for (i = 0; i < h->pipeline.count; i++) {
            printf("%s%s", i == 0 ? " " : " ; ", h->pipeline.items[i]);
        }
    }
    printf("\n\n  Full session log (%lu entr%s):\n",
           (unsigned long)h->log.count, h->log.count == 1 ? "y" : "ies");
    for (i = 0; i < h->log.count; i++) {
        printf("    %3lu. %s\n", (unsigned long)(i + 1), h->log.items[i]);
    }
}

void viewer_op_catalog(const char *category)
{
    int i;
    const char *last = "";
    for (i = 0; i < OP_COUNT; i++) {
        const OpInfo *info = op_info((OpType)i);
        char syntax[64];
        if (category != NULL && strcmp(category, info->category) != 0) {
            continue;
        }
        if (strcmp(last, info->category) != 0) {
            printf("  [%s]\n", info->category);
            last = info->category;
        }
        snprintf(syntax, sizeof syntax, "%s %s", info->name, info->usage);
        printf("    %-30s %s\n", syntax, info->description);
    }
}

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#endif

typedef struct {
    const Image *img[2];
    const char *title[2];
    int count;
    ViewerDib dib[2];
} ViewerData;

int viewer_dib_make(ViewerDib *d, const Image *img)
{
    BITMAPINFO *bmi;
    int stride = (img->width + 3) & ~3, x, y, i;
    memset(d, 0, sizeof *d);
    bmi = (BITMAPINFO *)calloc(1, sizeof(BITMAPINFOHEADER) + 256 * sizeof(RGBQUAD));
    d->bits = (unsigned char *)calloc((size_t)stride * (size_t)img->height, 1);
    if (bmi == NULL || d->bits == NULL) {
        free(bmi);
        free(d->bits);
        d->bits = NULL;
        return 0;
    }
    bmi->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi->bmiHeader.biWidth = img->width;
    bmi->bmiHeader.biHeight = -img->height; /* top-down */
    bmi->bmiHeader.biPlanes = 1;
    bmi->bmiHeader.biBitCount = 8;
    bmi->bmiHeader.biCompression = BI_RGB;
    bmi->bmiHeader.biClrUsed = 256;
    for (i = 0; i < 256; i++) {
        /* gray palette: value v of an image with maxval M is shown as v*255/M */
        BYTE g = (BYTE)(i > img->maxval ? 255 : (i * 255 + img->maxval / 2) / img->maxval);
        bmi->bmiColors[i].rgbRed = g;
        bmi->bmiColors[i].rgbGreen = g;
        bmi->bmiColors[i].rgbBlue = g;
        bmi->bmiColors[i].rgbReserved = 0;
    }
    for (y = 0; y < img->height; y++) {
        for (x = 0; x < img->width; x++) {
            d->bits[(size_t)y * stride + x] = IMG_AT(img, x, y);
        }
    }
    d->info = bmi;
    d->width = img->width;
    d->height = img->height;
    return 1;
}

void viewer_dib_free(ViewerDib *d)
{
    free(d->info);
    free(d->bits);
    memset(d, 0, sizeof *d);
}

double viewer_dib_paint(const ViewerDib *d, void *hdc, int x, int y, int w, int h)
{
    double scale, scale_h;
    int dw, dh;
    if (d->info == NULL || w < 1 || h < 1) {
        return 0.0;
    }
    scale = (double)w / d->width;
    scale_h = (double)h / d->height;
    if (scale_h < scale) scale = scale_h;
    dw = (int)(d->width * scale);
    dh = (int)(d->height * scale);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    /* COLORONCOLOR = nearest neighbour: enlarged pixels stay sharp squares */
    SetStretchBltMode((HDC)hdc, COLORONCOLOR);
    StretchDIBits((HDC)hdc, x + (w - dw) / 2, y + (h - dh) / 2, dw, dh, 0, 0, d->width, d->height,
                  d->bits, (const BITMAPINFO *)d->info, DIB_RGB_COLORS, SRCCOPY);
    return scale;
}

static LRESULT CALLBACK viewer_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    ViewerData *vd = (ViewerData *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTA *cs = (CREATESTRUCTA *)lp;
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE || wp == 'Q') {
            DestroyWindow(hwnd);
        }
        return 0;
    case WM_SIZE:
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT rc;
        HDC hdc = BeginPaint(hwnd, &ps);
        int i, pane_w, pane_h, label_h = 22;
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, (HBRUSH)GetStockObject(DKGRAY_BRUSH));
        if (vd != NULL && vd->count > 0) {
            pane_w = (rc.right - rc.left) / vd->count;
            pane_h = (rc.bottom - rc.top) - label_h;
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(255, 255, 255));
            for (i = 0; i < vd->count; i++) {
                const Image *img = vd->img[i];
                char label[256];
                double scale = viewer_dib_paint(&vd->dib[i], hdc, i * pane_w + 5, label_h + 5,
                                                pane_w - 10, pane_h - 10);
                snprintf(label, sizeof label, "%s  (%dx%d, maxval %d, zoom %.0f%%)",
                         vd->title[i] ? vd->title[i] : "", img->width, img->height,
                         img->maxval, scale * 100.0);
                TextOutA(hdc, i * pane_w + 6, 3, label, (int)strlen(label));
            }
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int viewer_window_available(void)
{
    return 1;
}

int viewer_window(const Image *left, const char *left_title,
                  const Image *right, const char *right_title,
                  const char *window_title)
{
    static const char *cls_name = "ImgprocViewerWindow";
    WNDCLASSA wc;
    ViewerData vd;
    HWND hwnd;
    MSG msg;
    HINSTANCE inst = GetModuleHandleA(NULL);
    int i, total_w = 0, max_h = 0, win_w, win_h, ok = 1;

    if (left == NULL) {
        return 0;
    }
    memset(&vd, 0, sizeof vd);
    vd.img[0] = left;
    vd.title[0] = left_title;
    vd.count = 1;
    if (right != NULL) {
        vd.img[1] = right;
        vd.title[1] = right_title;
        vd.count = 2;
    }
    for (i = 0; i < vd.count; i++) {
        if (!viewer_dib_make(&vd.dib[i], vd.img[i])) {
            ok = 0;
        }
        total_w += vd.img[i]->width + 20;
        if (vd.img[i]->height > max_h) {
            max_h = vd.img[i]->height;
        }
    }
    if (ok) {
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = viewer_proc;
        wc.hInstance = inst;
        wc.lpszClassName = cls_name;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)GetStockObject(DKGRAY_BRUSH);
        if (!RegisterClassA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            ok = 0;
        }
    }
    if (ok) {
        /* initial size: images at 100% (at least 2x for tiny images),
           limited to most of the screen */
        int sw = GetSystemMetrics(SM_CXSCREEN) * 9 / 10;
        int sh = GetSystemMetrics(SM_CYSCREEN) * 8 / 10;
        int zoom = (total_w < 400 && max_h < 300) ? 3 : 1;
        win_w = total_w * zoom + 40;
        win_h = max_h * zoom + 90;
        if (win_w < 480) win_w = 480;
        if (win_h < 320) win_h = 320;
        if (win_w > sw) win_w = sw;
        if (win_h > sh) win_h = sh;
        hwnd = CreateWindowA(cls_name, window_title ? window_title : "imgproc viewer",
                             WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                             win_w, win_h, NULL, NULL, inst, &vd);
        if (hwnd == NULL) {
            ok = 0;
        } else {
            /* Windows applies the program's start-up show state (e.g. hidden
               or minimised) to the first ShowWindow call, so ask again if the
               window did not end up visible and normal. */
            ShowWindow(hwnd, SW_SHOWNORMAL);
            if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) {
                ShowWindow(hwnd, SW_SHOWNORMAL);
            }
            UpdateWindow(hwnd);
            SetForegroundWindow(hwnd);
            while (GetMessageA(&msg, NULL, 0, 0) > 0) {
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
        }
    }
    for (i = 0; i < vd.count; i++) {
        viewer_dib_free(&vd.dib[i]);
    }
    return ok;
}

#else

int viewer_window_available(void)
{
    return 0;
}

int viewer_window(const Image *left, const char *left_title,
                  const Image *right, const char *right_title,
                  const char *window_title)
{
    (void)left; (void)left_title; (void)right; (void)right_title; (void)window_title;
    return 0;
}

#endif
