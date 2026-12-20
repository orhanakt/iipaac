/* Modal analysis window. All previews are independent of the editor session.
 * Only Apply commits, via the same replay path as a pipeline edit. */
#include "lab_window.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "lab.h"
#include "viewer.h"
#include "image_io.h"
#include "intensity.h"
#include "transform.h"
#include "util.h"

enum { FILTERS, EDGES, TEXTURE, WIPE, INSPECT, REGION, WALK, DASH };
enum {
    TAB = 300, FIT = 304, APPLY = 305, CLOSE_LAB = 306, STATUS = 307,
    NOISE = 310, SEED, RUN, CSV, CHOICE, DENSITY, SEED_LABEL,
    SIGMA = 320, LOW, HIGH, SIG_LABEL, LOW_LABEL, HIGH_LABEL, PRESET,
    SECOND = 330, ROTATE_B, MODE, ORIGINAL_B, TEXTURE_INFO,
    SPLIT = 340, HEAT, SPLIT_LABEL,
    EXTRA_TAB=350, REGION_RESET=360, NEXT_WAVE, PLAY_WALK, RESET_WALK, WALK_LABEL,
    DATASET=370, DENSITIES, METHOD, KSIZE, METRIC, TRIAL_SEED, TRIAL_LABEL, RERUN
};
typedef struct {
    HWND win;
    HFONT font, bold;
    int dpi, mode, valid, applied, initializing, drag, px, py, pan_x, pan_y;
    int sample_x, sample_y, count, heat;
    double zoom;
    Session *s;
    FilterLab filters;
    EdgeLab edges;
    EdgeWalk walk;
    Region region;
    int x0,y0,x1,y1,selecting,playing;
    FilterLab trials[3];
    Image *sample;
    TextureLab texture;
    Image *other, *diff;
    const Image *src[8];
    ViewerDib dib[8];
    RECT tile[8], dest[8];
    char status[512], other_name[256];
} LabWindow;

#define INK RGB(21,42,61)
#define ACCENT RGB(0,111,101)
#define PAPER RGB(241,245,249)
#define BLUE RGB(36,101,192)
#define ORANGE RGB(191,82,14)

static int u(const LabWindow *w, int x) { return MulDiv(x, w->dpi, 96); }
static HWND ctl(LabWindow *w, int id) { return GetDlgItem(w->win, id); }
static int slider(LabWindow *w, int id) { return (int)SendMessageA(ctl(w,id), TBM_GETPOS, 0, 0); }
static int choice(LabWindow *w, int id) { return (int)SendMessageA(ctl(w,id), CB_GETCURSEL, 0, 0); }

static void note(LabWindow *w, const char *s)
{
    SetWindowTextA(ctl(w,STATUS), s);
}

static HWND control(LabWindow *w, int id, const char *cls, const char *label, int x, int y,
                    int width, DWORD style)
{
    int h = !strcmp(cls,"COMBOBOX") ? 230 : 29;
    HWND c = CreateWindowExA(!strcmp(cls,"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, label,
        WS_CHILD | WS_VISIBLE | style, u(w,x), u(w,y), u(w,width), u(w,h), w->win,
        (HMENU)(INT_PTR)id, GetModuleHandleA(NULL), NULL);
    SendMessageA(c, WM_SETFONT, (WPARAM)w->font, FALSE);
    return c;
}

static void track(LabWindow *w, int id, int x, int width, int lo, int hi, int value)
{
    HWND c = control(w,id,TRACKBAR_CLASSA,"",x,52,width,TBS_NOTICKS|WS_TABSTOP);
    SendMessageA(c, TBM_SETRANGE, FALSE, MAKELONG(lo, hi));
    SendMessageA(c, TBM_SETPOS, TRUE, value);
}

static void button(LabWindow *w, int id, const char *label, int x, int width)
{
    control(w,id,"BUTTON",label,x,52,width,WS_TABSTOP|BS_PUSHBUTTON);
}

static void caption(LabWindow *w, int id, const char *label, int x, int width)
{
    control(w,id,"STATIC",label,x,52,width,SS_CENTERIMAGE|SS_NOPREFIX);
}

static HWND combo(LabWindow *w, int id, int x, int width, const char *const *items, int count, int pos)
{
    int i;
    HWND c = control(w,id,"COMBOBOX","",x,54,width,CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL);
    for (i = 0; i < count; i++) SendMessageA(c,CB_ADDSTRING,0,(LPARAM)items[i]);
    SendMessageA(c,CB_SETCURSEL,pos,0);
    return c;
}

static const int levels[] = {5,10,20};
static const char *const trial_names[] = {"Mean","Median","Gaussian"};
static const char *const measurements[] = {"MSE","PSNR (dB)","SSIM","Time (ms)"};

static void controls(LabWindow *w)
{
    const char *tabs[] = {"Filters","Canny","LBP","Compare","Pixel","Region","Tracking","Trials"};
    const char *sets[]={"Current","Smooth","Edges","Texture"};
    const char *densities[]={"5%","10%","20%"};
    const char *kernels[]={"3 x 3","5 x 5"};
    const char *presets[] = {"Fine   3 / 8", "Scene   10 / 25", "Strong   25 / 50", "Blur   2.5", "Custom"};
    const char *modes[] = {"Basic LBP", "Rotation invariant", "Uniform"};
    const char *names[LAB_FILTERS];
    int i;
    for (i = 0; i < 8; i++) {
        control(w,i<4 ? TAB+i : EXTRA_TAB+i-4,"BUTTON",tabs[i],10+i*81,10,78,BS_AUTORADIOBUTTON|BS_PUSHLIKE|WS_TABSTOP|
                (i == 0 ? WS_GROUP : 0));
    }
    control(w,FIT,"BUTTON","Fit",665,10,42,WS_TABSTOP|WS_GROUP);
    control(w,APPLY,"BUTTON","Apply",711,10,77,WS_TABSTOP);
    control(w,CLOSE_LAB,"BUTTON","Close",792,10,68,WS_TABSTOP);
    control(w,STATUS,"STATIC","",0,0,10,SS_LEFTNOWORDWRAP|SS_CENTERIMAGE|SS_NOPREFIX);
    button(w,REGION_RESET,"Full image",12,102);
    button(w,NEXT_WAVE,"Next step",12,95);
    button(w,PLAY_WALK,"Play",112,74);
    button(w,RESET_WALK,"Reset",191,74);
    caption(w,WALK_LABEL,"",277,575);
    combo(w,DATASET,10,110,sets,4,0);
    combo(w,DENSITIES,126,78,densities,3,2);
    combo(w,METHOD,210,115,trial_names,3,1);
    combo(w,KSIZE,331,78,kernels,2,0);
    combo(w,METRIC,415,118,measurements,4,1);
    caption(w,TRIAL_LABEL,"Seed",545,42);
    control(w,TRIAL_SEED,"EDIT","20261128",588,52,124,ES_AUTOHSCROLL|WS_TABSTOP);
    button(w,RERUN,"Run trials",722,116);
    caption(w,DENSITY,"",12,97);
    track(w,NOISE,112,166,0,100,20);
    caption(w,SEED_LABEL,"Seed",290,38);
    control(w,SEED,"EDIT","20261128",330,52,105,ES_AUTOHSCROLL|WS_TABSTOP);
    button(w,RUN,"Run",443,70);
    for (i = 0; i < LAB_FILTERS; i++) names[i] = lab_filter_name(i);
    combo(w,CHOICE,525,164,names,LAB_FILTERS,2);
    button(w,CSV,"Export CSV...",703,126);
    caption(w,SIG_LABEL,"",12,81);
    track(w,SIGMA,94,124,1,100,14);
    caption(w,LOW_LABEL,"",229,70);
    track(w,LOW,299,136,0,255,10);
    caption(w,HIGH_LABEL,"",447,70);
    track(w,HIGH,517,133,1,256,25);
    combo(w,PRESET,660,169,presets,5,1);
    button(w,SECOND,"Open B...",12,104);
    button(w,ROTATE_B,"B = A rotated 90",122,148);
    button(w,ORIGINAL_B,"B = original",276,110);
    combo(w,MODE,398,168,modes,3,0);
    caption(w,TEXTURE_INFO,"",578,255);
    caption(w,SPLIT_LABEL,"Original / current",12,138);
    track(w,SPLIT,154,375,0,100,50);
    control(w,HEAT,"BUTTON","Difference heatmap",550,52,238,BS_AUTOCHECKBOX|WS_TABSTOP);
}

static void clear_preview(LabWindow *w)
{
    int i;
    for (i = 0; i < 8; i++) {
        viewer_dib_free(&w->dib[i]);
        w->src[i] = NULL;
    }
    KillTimer(w->win,2);
    w->playing=0;
    w->selecting=0;
    for (i=0;i<3;i++) lab_filters_free(&w->trials[i]);
    image_free(w->sample);
    w->sample=NULL;
    walk_free(&w->walk);
    lab_filters_free(&w->filters);
    lab_edges_free(&w->edges);
    lab_texture_free(&w->texture);
    image_free(w->diff);
    w->diff = NULL;
    w->valid = w->count = 0;
}

static void labels(LabWindow *w)
{
    char buf[80];
    snprintf(buf, sizeof buf, "Noise   %d%%", slider(w,NOISE));
    SetWindowTextA(ctl(w,DENSITY),buf);
    snprintf(buf, sizeof buf, "Sigma %.1f", slider(w,SIGMA)/10.0);
    SetWindowTextA(ctl(w,SIG_LABEL),buf);
    snprintf(buf, sizeof buf, "Low %d", slider(w,LOW));
    SetWindowTextA(ctl(w,LOW_LABEL),buf);
    snprintf(buf, sizeof buf, "High %d", slider(w,HIGH));
    SetWindowTextA(ctl(w,HIGH_LABEL),buf);
}

static int region_update(LabWindow *w, char *err, size_t n)
{
    return lab_region(w->s->current,w->s->original,min(w->x0,w->x1),min(w->y0,w->y1),
                      abs(w->x0-w->x1)+1,abs(w->y0-w->y1)+1,&w->region,err,n);
}

static void walk_update(LabWindow *w)
{
    EdgeWalk *v=&w->walk;
    int y, done=v->head==v->tail;
    int stride=(v->map->width+3)&~3;
    BITMAPINFO *b=(BITMAPINFO *)w->dib[0].info;
    RGBQUAD colors[4]={{0,0,0,0},{36,211,255,0},{86,71,255,0},{159,235,44,0}};
    if (done) colors[1]=colors[0];
    memcpy(b->bmiColors,colors,sizeof colors);
    for (y=0;y<v->map->height;y++)
        memcpy(w->dib[0].bits+(size_t)y*stride,v->map->pixels+(size_t)y*v->map->width,(size_t)v->map->width);
    if (done) {
        KillTimer(w->win,2);
        w->playing=0;
    }
    EnableWindow(ctl(w,NEXT_WAVE),!done);
    EnableWindow(ctl(w,PLAY_WALK),!done);
    SetWindowTextA(ctl(w,PLAY_WALK),w->playing ? "Pause" : "Play");
    snprintf(w->status,sizeof w->status,"Step %d    |    %lu of %lu edge pixels reached    |    %s",
             v->level,(unsigned long)v->tail,(unsigned long)w->edges.edge_count,
             done ? "Complete. Isolated weak pixels removed." : "One step follows one layer of 8-connected neighbours.");
    note(w,w->status);
    InvalidateRect(w->win,NULL,FALSE);
}

static int trials_start(LabWindow *w, char *err, size_t n)
{
    static const char *const paths[]={"","data/smooth.pgm","data/edges.pgm","data/texture.pgm"};
    char buf[32];
    long seed;
    int i,k=choice(w,DATASET);
    const Image *a=w->s->current;
    GetWindowTextA(ctl(w,TRIAL_SEED),buf,sizeof buf);
    if (GetWindowTextLengthA(ctl(w,TRIAL_SEED))>=(int)sizeof buf ||
        !util_parse_int(buf,&seed) || seed<0 || seed>OP_SEED_MAX) {
        set_error(err,n,"Seed must be an integer from 0 to 2147483647.");
        return 0;
    }
    if (k>0) {
        w->sample=pgm_load(paths[k],NULL,err,n);
        if (!w->sample) return 0;
        a=w->sample;
    }
    for (i=0;i<3;i++) if (!lab_trial(&w->trials[i],a,levels[i],(int)seed,err,n)) return 0;
    w->count=3;
    w->src[0]=a;
    snprintf(w->status,sizeof w->status,"18 results   |   One shared noisy image per density   |   Seed %ld   |   Gaussian sigma 1   |   Times are single runs.",seed);
    return 1;
}

static int select_trial(LabWindow *w)
{
    int i=choice(w,METHOD)*2+choice(w,KSIZE);
    FilterLab *trial=&w->trials[choice(w,DENSITIES)];
    w->src[1]=trial->noisy;
    w->src[2]=trial->output[i];
    for (i=1;i<3;i++) {
        viewer_dib_free(&w->dib[i]);
        if (!viewer_dib_make(&w->dib[i],w->src[i])) return 0;
    }
    return 1;
}

static void refresh_lab(LabWindow *w)
{
    const Image *a = w->s->current, *b = w->other ? w->other : w->s->original;
    char err[ERR_LEN] = "", seed_text[64];
    int i, ok = 0;
    long seed;
    HCURSOR old = SetCursor(LoadCursor(NULL,IDC_WAIT));
    KillTimer(w->win, 1);
    clear_preview(w);
    labels(w);
    w->src[0] = a;
    if (w->mode == FILTERS) {
        GetWindowTextA(ctl(w,SEED), seed_text, sizeof seed_text);
        if (GetWindowTextLengthA(ctl(w,SEED)) >= (int)sizeof seed_text ||
            !util_parse_int(seed_text,&seed) || seed < 0 || seed > OP_SEED_MAX) {
            set_error(err,sizeof err,"Seed must be an integer from 0 to 2147483647.");
        } else {
            ok = lab_filters(&w->filters,a,slider(w,NOISE),(int)seed,err,sizeof err);
        }
        w->count = 8;
        w->src[1] = w->filters.noisy;
        for (i = 0; i < LAB_FILTERS; i++) w->src[i+2] = w->filters.output[i];
        snprintf(w->status,sizeof w->status,"One noisy copy for all filters. Green = best quality. Click a result to select it. Wheel zooms, drag pans.");
    } else if (w->mode == DASH) {
        ok=trials_start(w,err,sizeof err);
        if (ok && !select_trial(w)) {
            ok=0;
            set_error(err,sizeof err,"Insufficient memory for trial previews.");
        }
    } else if (w->mode == REGION) {
        w->count=1;
        w->x0=w->y0=0; w->x1=a->width-1; w->y1=a->height-1;
        ok=region_update(w,err,sizeof err);
        snprintf(w->status,sizeof w->status,"Drag to select a rectangle. Right drag pans. Quality compares matching coordinates in the original.");
    } else if (w->mode == EDGES || w->mode == INSPECT || w->mode == WALK) {
        ok = lab_edges(&w->edges,a,slider(w,SIGMA)/10.0,slider(w,LOW),slider(w,HIGH),err,sizeof err);
        w->count = 6;
        for (i = 0; i < 5; i++) w->src[i+1] = w->edges.stage[i];
        snprintf(w->status,sizeof w->status,"%lu edge pixels  (%.3f%%)     |     Weak = grey, strong = white. Only connected weak chains survive.",
                 (unsigned long)w->edges.edge_count,100.0*(double)w->edges.edge_count/(double)image_pixel_count(a));
        if (ok && w->mode==INSPECT) {
            w->count=1;
            snprintf(w->status,sizeof w->status,"Click a pixel to inspect its neighbourhood. Borders repeat. Canny uses its own smoothing radius.");
        } else if (ok && w->mode==WALK) {
            w->count=1;
            ok=walk_start(&w->walk,w->edges.stage[3]);
            if (!ok) set_error(err,sizeof err,"Insufficient memory for tracking.");
            w->src[0]=w->walk.map;
            snprintf(w->status,sizeof w->status,"Sigma %.1f    Low %d    High %d    |    Adjust thresholds in Canny.",slider(w,SIGMA)/10.0,slider(w,LOW),slider(w,HIGH));
            SetWindowTextA(ctl(w,WALK_LABEL),w->status);
        }
    } else if (w->mode == TEXTURE) {
        ok = lab_texture(&w->texture,a,b,(LbpMode)choice(w,MODE),err,sizeof err);
        w->count = 4;
        w->src[1] = w->texture.map[0];
        w->src[2] = b;
        w->src[3] = w->texture.map[1];
        snprintf(w->status,sizeof w->status,"L1 %.6f    |    Chi-square %.6f    |    Largest gap at bin %d. Smaller distance means similar texture, not proof of identity.",
                 w->texture.l1,w->texture.chi2,w->texture.peak_diff);
        SetWindowTextA(ctl(w,TEXTURE_INFO), w->other ? w->other_name : "B = original image");
    } else {
        w->count = 2;
        w->src[0] = w->s->original;
        w->src[1] = a;
        ok = w->src[0]->width == a->width && w->src[0]->height == a->height;
        if (!ok) set_error(err,sizeof err,"Before / after requires matching dimensions. Undo the size change or use the editor's side-by-side view.");
        if (ok && w->heat) {
            w->diff = intensity_abs_diff(w->src[0],a,1,err,sizeof err);
            ok = w->diff != NULL;
            w->src[1] = w->diff;
        }
        snprintf(w->status,sizeof w->status,"%s  |  Wheel zooms, right drag pans, hover to inspect pixels.",
                 w->heat ? "Absolute difference: dark = 0, red to yellow = larger" : "Drag the divider: original on left, current on right");
    }
    for (i = 0; ok && i < w->count; i++) {
        if (w->mode==DASH && i>0) continue;
        ok = viewer_dib_make(&w->dib[i], w->src[i]);
        if (!ok) set_error(err,sizeof err,"Insufficient memory for preview.");
    }
    if (ok && w->heat && w->mode == WIPE) {
        BITMAPINFO *bmp = (BITMAPINFO *)w->dib[1].info;
        for (i = 0; i <= w->diff->maxval; i++) {
            int v = i*255/w->diff->maxval;
            bmp->bmiColors[i].rgbRed = (BYTE)clamp_int(3*v,0,255);
            bmp->bmiColors[i].rgbGreen = (BYTE)clamp_int(2*v-120,0,255);
            bmp->bmiColors[i].rgbBlue = (BYTE)clamp_int(60-v,0,255);
        }
    }
    if (!ok) {
        clear_preview(w);
        snprintf(w->status,sizeof w->status,"%s",err);
    }
    w->valid = ok;
    if (ok && w->mode==WALK) walk_update(w);
    EnableWindow(ctl(w,APPLY),ok && w->mode < WIPE);
    EnableWindow(ctl(w,CSV),ok && w->mode == FILTERS);
    note(w,w->status);
    InvalidateRect(w->win,NULL,FALSE);
    SetCursor(old);
}

static void switch_lab(LabWindow *w, int mode)
{
    int i;
    w->mode = mode;
    w->zoom = 1;
    w->pan_x = w->pan_y = 0;
    for (i=0;i<8;i++) CheckDlgButton(w->win,i<4 ? TAB+i : EXTRA_TAB+i-4,
                                    i==mode ? BST_CHECKED : BST_UNCHECKED);
    for (i=REGION_RESET;i<=RERUN;i++) {
        HWND item=ctl(w,i);
        int show=i==REGION_RESET ? mode==REGION : i<DATASET ? mode==WALK : mode==DASH;
        if (item) ShowWindow(item,show ? SW_SHOW : SW_HIDE);
    }
    for (i = NOISE; i <= SPLIT_LABEL; i++) {
        HWND item = ctl(w,i);
        if (item) ShowWindow(item, (i-NOISE)/10 == (mode==INSPECT ? EDGES : mode) ? SW_SHOW : SW_HIDE);
    }
    SetWindowTextA(ctl(w,APPLY),mode == TEXTURE ? "Apply A" : "Apply");
    refresh_lab(w);
}

static void schedule(LabWindow *w)
{
    if (w->initializing) return;
    labels(w);
    w->valid = 0;
    EnableWindow(ctl(w,APPLY),FALSE);
    EnableWindow(ctl(w,CSV),FALSE);
    note(w,"Updating preview...");
    if (!SetTimer(w->win,1,180,NULL)) refresh_lab(w);
}

static void apply_lab(LabWindow *w)
{
    Op ops[2];
    char err[ERR_LEN], line[80];
    int count = 1;
    if (!w->valid || w->mode >= WIPE) return;
    if (w->mode == FILTERS) {
        int index = choice(w,CHOICE);
        if (index < 0 || index >= LAB_FILTERS) return;
        ops[0] = w->filters.noise;
        ops[1] = w->filters.filter[index];
        count = 2;
    } else {
        if (w->mode == EDGES)
            snprintf(line,sizeof line,"canny %.1f %d %d",slider(w,SIGMA)/10.0,slider(w,LOW),slider(w,HIGH));
        else snprintf(line,sizeof line,"lbp %s",lbp_mode_name((LbpMode)choice(w,MODE)));
        if (!op_parse_line(line,ops,err,sizeof err)) { note(w,err); return; }
    }
    if (!session_append(w->s,ops,count,err,sizeof err)) { note(w,err); return; }
    w->applied = 1;
    DestroyWindow(w->win);
}

static void lab_file(LabWindow *w, int save)
{
    OPENFILENAMEA ofn;
    char path[PATH_LEN] = "", err[ERR_LEN];
    memset(&ofn,0,sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = w->win;
    ofn.lpstrFilter = save ? "CSV\0*.csv\0" : "Grayscale PGM\0*.pgm\0All files\0*.*\0";
    ofn.lpstrTitle = save ? "Export filter metrics" : "Choose texture B";
    ofn.lpstrFile = path;
    ofn.nMaxFile = sizeof path;
    ofn.lpstrDefExt = save ? "csv" : "pgm";
    ofn.Flags = OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_HIDEREADONLY|(save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (save) {
        if (w->valid && GetSaveFileNameA(&ofn))
            note(w,lab_csv(&w->filters,path,err,sizeof err) ? "Saved six filter measurements to CSV." : err);
    } else if (GetOpenFileNameA(&ofn)) {
        Image *other = pgm_load(path,NULL,err,sizeof err);
        if (!other) { note(w,err); return; }
        image_free(w->other);
        w->other = other;
        snprintf(w->other_name,sizeof w->other_name,"B = %.230s",path+ofn.nFileOffset);
        refresh_lab(w);
    }
}

static void fill(HDC dc, RECT r, COLORREF c)
{
    SetDCBrushColor(dc,c);
    FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
}

static void title(LabWindow *w, HDC dc, RECT r, const char *text, COLORREF color, int bold)
{
    SelectObject(dc,bold ? w->bold : w->font);
    SetTextColor(dc,color);
    SetBkMode(dc,TRANSPARENT);
    DrawTextA(dc,text,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
}

static void draw_image(LabWindow *w, HDC dc, int i, RECT clip)
{
    ViewerDib *d = &w->dib[i];
    RECT box = w->tile[i], target;
    double scale = fmin((double)(box.right-box.left)/d->width,
                        (double)(box.bottom-box.top)/d->height)*w->zoom;
    int width = max(1,(int)(scale*d->width)), height = max(1,(int)(scale*d->height));
    int x = box.left+(box.right-box.left-width)/2+w->pan_x;
    int y = box.top+(box.bottom-box.top-height)/2+w->pan_y;
    int saved = SaveDC(dc);
    SetRect(&target,x,y,x+width,y+height);
    w->dest[i] = target;
    IntersectClipRect(dc,clip.left,clip.top,clip.right,clip.bottom);
    SetStretchBltMode(dc,COLORONCOLOR);
    StretchDIBits(dc,x,y,width,height,0,0,d->width,d->height,d->bits,(BITMAPINFO *)d->info,DIB_RGB_COLORS,SRCCOPY);
    RestoreDC(dc,saved);
}

static void filter_scores(LabWindow *w, HDC dc, RECT box, int index)
{
    FilterLab *f = &w->filters;
    QualityMetrics *q = &f->quality[index];
    int i, best_err = 1, best_struct = 1, best_edge = 1, fastest = 1;
    char text[96];
    for (i = 0; i < LAB_FILTERS; i++) {
        if (f->quality[i].mse < q->mse) best_err = 0;
        if (f->quality[i].ssim > q->ssim) best_struct = 0;
        if (f->edge_mse[i] < f->edge_mse[index]) best_edge = 0;
        if (f->ms[i] < f->ms[index]) fastest = 0;
    }
    box.top = box.bottom;
    box.bottom += u(w,19);
    snprintf(text,sizeof text,"MSE %.2f   PSNR %.2f dB",q->mse,q->psnr);
    title(w,dc,box,text,best_err ? ACCENT : INK,best_err);
    OffsetRect(&box,0,u(w,19));
    snprintf(text,sizeof text,"SSIM %.4f",q->ssim);
    title(w,dc,box,text,best_struct ? ACCENT : INK,best_struct);
    OffsetRect(&box,0,u(w,19));
    if (f->edge_mse[index] < 0) snprintf(text,sizeof text,"Edge MSE n/a");
    else snprintf(text,sizeof text,"Edge MSE %.2f",f->edge_mse[index]);
    title(w,dc,box,text,best_edge && f->edge_mse[index] >= 0 ? ACCENT : INK,best_edge);
    OffsetRect(&box,0,u(w,19));
    snprintf(text,sizeof text,"%.3f ms%s",f->ms[index],fastest ? "   fastest" : "");
    title(w,dc,box,text,fastest ? ACCENT : INK,fastest);
}

static void texture_detail(LabWindow *w, HDC dc, RECT box)
{
    int i, j, x = w->sample_x, y = w->sample_y, row = u(w,23);
    const Image *a = w->s->current;
    double peak = 0;
    char text[100], bits[9];
    RECT r = box, plot = box;
    unsigned char code = lbp_code_at(a,x,y);
    fill(dc,box,RGB(255,255,255));
    r.left = box.right-u(w,302);
    r.bottom = box.top+row;
    plot.right = r.left-u(w,16);
    plot.left += u(w,16);
    plot.top += row+u(w,8);
    plot.bottom -= row;
    snprintf(text,sizeof text,"A at (%d, %d)   |   centre = %d",x,y,IMG_AT(a,x,y));
    title(w,dc,r,text,INK,1);
    for (i = -1; i <= 1; i++) {
        OffsetRect(&r,0,row);
        for (j = -1; j <= 1; j++) {
            RECT cell = r;
            int v = IMG_AT(a,x+j,y+i);
            cell.left = r.left+(r.right-r.left)/2+(2*j-1)*u(w,28);
            cell.right = cell.left+u(w,54);
            cell.bottom--;
            fill(dc,cell,(!i && !j) ? RGB(198,236,226) : PAPER);
            snprintf(text,sizeof text,"%d",v);
            title(w,dc,cell,text,INK,!i && !j);
        }
    }
    for (i = 0; i < 8; i++) bits[i] = (char)('0'+((code >> (7-i)) & 1));
    bits[8] = 0;
    snprintf(text,sizeof text,"%s = %u    mapped %u",bits,(unsigned)code,
             (unsigned)lbp_map_code(code,(LbpMode)choice(w,MODE)));
    OffsetRect(&r,0,row);
    title(w,dc,r,text,ACCENT,1);
    OffsetRect(&r,0,row);
    title(w,dc,r,"Top left first, clockwise, >= centre",INK,0);
    for (i = 0; i < 2; i++) for (j = 0; j < 256; j++) peak = fmax(peak,w->texture.hist[i][j]);
    r = plot;
    r.top = box.top;
    r.bottom = box.top+row;
    title(w,dc,r,"Normalized LBP    /    A blue    /    B orange    /    square-root height",INK,1);
    r.top = plot.bottom;
    r.bottom = box.bottom;
    title(w,dc,r,"LBP bin",INK,0);
    r.right = plot.left+u(w,16);
    title(w,dc,r,"0",INK,0);
    r.right = plot.right;
    r.left = plot.right-u(w,26);
    title(w,dc,r,"255",INK,0);
    fill(dc,plot,PAPER);
    for (i = 0; i < 2; i++) {
        HPEN pen = CreatePen(PS_SOLID,u(w,2),i ? ORANGE : BLUE);
        HGDIOBJ old = SelectObject(dc,pen);
        for (j = 0; j < 256; j++) {
            int px = plot.left+j*(plot.right-plot.left)/255;
            int py = plot.bottom-(int)((plot.bottom-plot.top)*sqrt(w->texture.hist[i][j]/peak));
            if (!j) MoveToEx(dc,px,py,NULL);
            else LineTo(dc,px,py);
        }
        SelectObject(dc,old);
        DeleteObject(pen);
    }
}

static void detail_line(LabWindow *w, HDC dc, RECT *r, int emphasis, const char *fmt,...)
{
    char text[180];
    va_list args;
    va_start(args,fmt);
    vsnprintf(text,sizeof text,fmt,args);
    va_end(args);
    title(w,dc,*r,text,emphasis ? ACCENT : INK,emphasis);
    OffsetRect(r,0,r->bottom-r->top);
}

static void inspect_panel(LabWindow *w, HDC dc, RECT box)
{
    const Image *a=w->s->current;
    int x=w->sample_x, y=w->sample_y, i;
    double sigma=slider(w,SIGMA)/10.0;
    size_t pos=(size_t)y*a->width+x;
    int cls=w->edges.stage[3]->pixels[pos],kept=w->edges.stage[4]->pixels[pos];
    PixelDetail d;
    RECT r=box;
    if (!lab_pixel(a,x,y,sigma,&d)) return;
    r.bottom=r.top+min(u(w,29),(box.bottom-box.top)/15);
    detail_line(w,dc,&r,1,"Pixel (%d, %d)   /   3 x 3 samples",x,y);
    for (i=0;i<9;i+=3)
        detail_line(w,dc,&r,0,"%3d          %3d          %3d",d.raw[i],d.raw[i+1],d.raw[i+2]);
    detail_line(w,dc,&r,1,"Mean    %d / 9 = %.2f   ->   %d",d.sum,d.sum/9.0,(d.sum+4)/9);
    detail_line(w,dc,&r,0,"%d  %d  %d  %d  [%d]  %d  %d  %d  %d",d.sorted[0],d.sorted[1],d.sorted[2],
                d.sorted[3],d.sorted[4],d.sorted[5],d.sorted[6],d.sorted[7],d.sorted[8]);
    detail_line(w,dc,&r,1,"Median    fifth sorted value = %d",d.sorted[4]);
    detail_line(w,dc,&r,1,"Gaussian weights   /   sigma %.1f",sigma);
    for (i=0;i<9;i+=3)
        detail_line(w,dc,&r,0,"%.4f       %.4f       %.4f",d.weights[i],d.weights[i+1],d.weights[i+2]);
    detail_line(w,dc,&r,0,"Weighted sum %.3f   ->   %d",d.smooth,(int)clamp_round(d.smooth,a->maxval));
    detail_line(w,dc,&r,1,"Sobel (0-255)   Gx %.2f    Gy %.2f    |G| %.2f",d.gx,d.gy,d.magnitude);
    detail_line(w,dc,&r,0,"Canny after suppression %.3f   /   thresholds %d, %d",
                w->edges.suppressed[pos],slider(w,LOW),slider(w,HIGH));
    detail_line(w,dc,&r,1,"%s",cls==255 ? "Strong edge" : !cls ? "Suppressed or below threshold" :
                kept ? "Weak edge connected to a strong edge" : "Isolated weak edge removed");
}

static void region_panel(LabWindow *w, HDC dc, RECT box)
{
    Region *roi=&w->region;
    RECT r=box, plot;
    unsigned long peak=1;
    int i;
    r.bottom=r.top+min(u(w,32),(box.bottom-box.top)/13);
    detail_line(w,dc,&r,1,"Selected area    %d x %d",abs(w->x1-w->x0)+1,abs(w->y1-w->y0)+1);
    detail_line(w,dc,&r,0,"(%d, %d) to (%d, %d)",min(w->x0,w->x1),min(w->y0,w->y1),
                max(w->x0,w->x1),max(w->y0,w->y1));
    if (w->selecting) {
        detail_line(w,dc,&r,1,"Release to calculate region metrics");
        return;
    }
    detail_line(w,dc,&r,0,"Min %d    Max %d    Mean %.2f    SD %.2f",roi->stats.min,roi->stats.max,
                roi->stats.mean,roi->stats.stddev);
    detail_line(w,dc,&r,0,"Sobel >= 20    /    %.2f%% of pixels",roi->edge_percent);
    if (roi->comparable) {
        detail_line(w,dc,&r,1,"Original vs current");
        detail_line(w,dc,&r,0,"MSE %.3f      SSIM %.4f",roi->quality.mse,roi->quality.ssim);
        if (roi->quality.perfect) detail_line(w,dc,&r,0,"PSNR infinite   /   perfect match");
        else detail_line(w,dc,&r,0,"PSNR %.3f dB",roi->quality.psnr);
    } else detail_line(w,dc,&r,0,"Comparison requires equal image dimensions");
    detail_line(w,dc,&r,1,"Current histogram    /    0 to 255");
    plot=r;
    plot.bottom=box.bottom-u(w,16);
    InflateRect(&plot,-u(w,16),0);
    fill(dc,plot,PAPER);
    for (i=0;i<256;i++) if (roi->hist.counts[i]>peak) peak=roi->hist.counts[i];
    for (i=0;i<256;i++) if (roi->hist.counts[i]) {
        RECT bar=plot;
        bar.left+=i*(plot.right-plot.left)/256;
        bar.right=max(bar.left+1,plot.left+(i+1)*(plot.right-plot.left)/256);
        bar.top=bar.bottom-max(1,(int)((double)roi->hist.counts[i]*(plot.bottom-plot.top)/peak));
        fill(dc,bar,BLUE);
    }
}

static double trial_value(const FilterLab *t, int i, int m)
{
    return m==0 ? t->quality[i].mse : m==1 ? t->quality[i].psnr :
           m==2 ? t->quality[i].ssim : t->ms[i];
}

static void trial_panel(LabWindow *w, HDC dc, RECT body)
{
    int d=choice(w,DENSITIES),selected=choice(w,METHOD)*2+choice(w,KSIZE);
    int m=choice(w,METRIC),i,j,gap=u(w,8),width=(body.right-body.left)/3;
    int top=body.top+(body.bottom-body.top)*48/100;
    int row=(body.bottom-top)/8;
    double peak=0;
    RECT label;
    for (i=0;i<3;i++) {
        char text[80];
        RECT r;
        SetRect(&r,body.left+i*width+gap,body.top,body.left+(i+1)*width-gap,top-gap);
        fill(dc,r,INK);
        label=r; label.bottom=label.top+u(w,26);
        if (!i) snprintf(text,sizeof text,"Reference");
        else if (i==1) snprintf(text,sizeof text,"Shared noise   /   %d%%",levels[d]);
        else snprintf(text,sizeof text,"%s   /   %d x %d",trial_names[selected/2],
                      selected%2 ? 5 : 3,selected%2 ? 5 : 3);
        title(w,dc,label,text,RGB(255,255,255),1);
        r.top=label.bottom;
        w->tile[i]=r;
        draw_image(w,dc,i,r);
        for (j=0;j<6;j++) {
            double v=trial_value(&w->trials[i],j,m);
            if (isfinite(v)) peak=fmax(peak,fabs(v));
        }
    }
    width=(body.right-body.left-u(w,150))/3;
    fill(dc,(RECT){body.left,top,body.right,body.bottom},RGB(255,255,255));
    for (j=-1;j<6;j++) {
        char text[80];
        SetRect(&label,body.left,top+(j+1)*row,body.left+u(w,150),top+(j+2)*row);
        if (j<0) snprintf(text,sizeof text,"%s",measurements[m]);
        else snprintf(text,sizeof text,"%s  %d x %d",trial_names[j/2],j%2 ? 5 : 3,j%2 ? 5 : 3);
        title(w,dc,label,text,j==selected ? ACCENT : INK, j<0 || j==selected);
        for (i=0;i<3;i++) {
            RECT cell=label;
            cell.left=label.right+i*width+gap;
            cell.right=cell.left+width-2*gap;
            if (j<0) snprintf(text,sizeof text,"%d%% noise",levels[i]);
            else {
                double val=trial_value(&w->trials[i],j,m);
                RECT bar=cell;
                int highlight=i==d && j==selected;
                bar.top=bar.bottom-u(w,4);
                fill(dc,bar,PAPER);
                bar.right=bar.left+(int)((bar.right-bar.left)*(!isfinite(val) ? 1.0 : peak>0 ? fabs(val)/peak : 0.0));
                fill(dc,bar,highlight ? ACCENT : val<0 ? ORANGE : BLUE);
                cell.bottom=bar.top;
                if (!isfinite(val)) snprintf(text,sizeof text,"Perfect");
                else snprintf(text,sizeof text,"%.4f",val);
            }
            title(w,dc,cell,text,i==d ? ACCENT : INK, j<0 || j==selected);
        }
    }
    SetRect(&label,body.left,top+7*row,body.right,body.bottom);
    title(w,dc,label,m==0 || m==3 ? "Lower is better" : "Higher is better",INK,0);
}

static void detail_view(LabWindow *w, HDC dc, RECT body)
{
    RECT r=body,box=body,mark;
    int gap=u(w,10);
    InflateRect(&r,-gap,0);
    if (w->mode==WALK) {
        static const char *const legend[]={"Strong","Pending weak","Connected weak","Removed / background"};
        static const COLORREF colors[]={RGB(255,71,86),RGB(255,211,36),RGB(44,235,159),RGB(0,0,0)};
        int i,step=(r.right-r.left)/4;
        box.top=r.bottom-u(w,34);
        r.bottom=box.top;
        for (i=0;i<4;i++) {
            RECT key;
            box.left=r.left+i*step;
            box.right=box.left+step;
            SetRect(&key,box.left,box.top+gap,box.left+gap,box.bottom-gap);
            fill(dc,key,colors[i]);
            title(w,dc,box,legend[i],INK,1);
        }
    } else {
        box.right=r.right;
        box.left=r.right-min(u(w,430),(r.right-r.left)/2);
        r.right=box.left-gap;
        fill(dc,box,RGB(255,255,255));
        if (w->mode==INSPECT) inspect_panel(w,dc,box);
        else region_panel(w,dc,box);
    }
    w->tile[0]=r;
    fill(dc,r,INK);
    draw_image(w,dc,0,r);
    if (w->mode!=WALK) {
        const Image *a=w->src[0];
        RECT dst=w->dest[0];
        int x=w->mode==INSPECT ? w->sample_x : min(w->x0,w->x1);
        int y=w->mode==INSPECT ? w->sample_y : min(w->y0,w->y1);
        int x2=w->mode==INSPECT ? x : max(w->x0,w->x1);
        int y2=w->mode==INSPECT ? y : max(w->y0,w->y1);
        int saved=SaveDC(dc);
        HBRUSH brush=CreateSolidBrush(RGB(38,255,193));
        IntersectClipRect(dc,r.left,r.top,r.right,r.bottom);
        SetRect(&mark,dst.left+MulDiv(x,dst.right-dst.left,a->width),
                dst.top+MulDiv(y,dst.bottom-dst.top,a->height),
                dst.left+MulDiv(x2+1,dst.right-dst.left,a->width),
                dst.top+MulDiv(y2+1,dst.bottom-dst.top,a->height));
        if (w->mode==INSPECT) InflateRect(&mark,u(w,4),u(w,4));
        mark.right=max(mark.left+1,mark.right);
        mark.bottom=max(mark.top+1,mark.bottom);
        FrameRect(dc,&mark,brush);
        InflateRect(&mark,1,1);
        FrameRect(dc,&mark,(HBRUSH)GetStockObject(BLACK_BRUSH));
        DeleteObject(brush);
        RestoreDC(dc,saved);
    }
}

static void draw_lab(LabWindow *w, HDC dc, RECT body)
{
    static const char *const stages[] = {"Input","1   Gaussian","2   Gradient magnitude",
        "3   Non-maximum suppression","4   Weak / strong","5   Hysteresis"};
    static const char *const textures[] = {"A   Current","A   LBP","B   Reference","B   LBP"};
    int cols = w->mode == EDGES ? 3 : 4, gap = u(w,9), i, width, height;
    fill(dc,body,PAPER);
    body.top += u(w,92);
    body.bottom -= u(w,38);
    if (!w->valid) {
        title(w,dc,body,w->status,ORANGE,1);
        return;
    }
    if (w->mode==DASH) { trial_panel(w,dc,body); return; }
    if (w->mode>=INSPECT) { detail_view(w,dc,body); return; }
    if (w->mode == WIPE) {
        RECT clip;
        int split;
        InflateRect(&body,-gap,0);
        w->tile[0] = w->tile[1] = body;
        fill(dc,body,INK);
        clip = body;
        split = body.left+(body.right-body.left)*slider(w,SPLIT)/100;
        if (!w->heat) {
            clip.right = split;
            draw_image(w,dc,0,clip);
            clip.left = split;
            clip.right = body.right;
        }
        draw_image(w,dc,1,clip);
        if (!w->heat) {
            clip.left = split-1;
            clip.right = split+2;
            fill(dc,clip,RGB(56,238,203));
        }
        return;
    }
    if (w->mode == TEXTURE) {
        RECT detail = body;
        detail.top = body.bottom-u(w,155);
        InflateRect(&detail,-gap,0);
        texture_detail(w,dc,detail);
        body.bottom = detail.top-gap;
    }
    width = (body.right-gap)/cols;
    height = (body.bottom-body.top+gap)/(w->count/cols);
    for (i = 0; i < w->count; i++) {
        RECT r, label;
        const char *name;
        int x = gap+(i%cols)*width, y = body.top+(i/cols)*height;
        int selected = w->mode == FILTERS && i == choice(w,CHOICE)+2;
        SetRect(&r,x,y,x+width-gap,y+height-gap);
        fill(dc,r,selected ? ACCENT : RGB(255,255,255));
        InflateRect(&r,-u(w,2),-u(w,2));
        fill(dc,r,RGB(255,255,255));
        label = r;
        label.bottom = r.top+u(w,26);
        name = w->mode == EDGES ? stages[i] : w->mode == TEXTURE ? textures[i] :
               i == 0 ? "Clean reference" : i == 1 ? "Shared noisy input" : lab_filter_name(i-2);
        title(w,dc,label,name,selected ? ACCENT : INK,1);
        r.top = label.bottom;
        InflateRect(&r,-u(w,4),-u(w,2));
        if (w->mode == FILTERS) r.bottom -= u(w,77);
        w->tile[i] = r;
        fill(dc,r,INK);
        draw_image(w,dc,i,r);
        if (w->mode == FILTERS) {
            if (i >= 2) filter_scores(w,dc,r,i-2);
            else {
                char msg[100];
                r.top = r.bottom;
                r.bottom += u(w,66);
                if (i == 0) snprintf(msg,sizeof msg,"%d x %d   |   max %d",w->src[i]->width,w->src[i]->height,w->src[i]->maxval);
                else snprintf(msg,sizeof msg,"%.0f%% impulses   |   seed %.0f",w->filters.noise.p[0]*100,w->filters.noise.p[1]);
                title(w,dc,r,msg,INK,0);
            }
        }
    }
}

static void paint_lab(LabWindow *w)
{
    PAINTSTRUCT ps;
    RECT r;
    HDC dc = BeginPaint(w->win,&ps), mem = CreateCompatibleDC(dc);
    HBITMAP bmp;
    GetClientRect(w->win,&r);
    bmp = CreateCompatibleBitmap(dc,r.right,r.bottom);
    if (mem && bmp) {
        HGDIOBJ old = SelectObject(mem,bmp);
        draw_lab(w,mem,r);
        BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);
        SelectObject(mem,old);
    } else draw_lab(w,dc,r);
    if (bmp) DeleteObject(bmp);
    if (mem) DeleteDC(mem);
    EndPaint(w->win,&ps);
}

static void mouse_lab(LabWindow *w, int x, int y, int down)
{
    POINT p = {x,y};
    int i;
    if (!w->valid) return;
    if ((w->mode==REGION || w->mode==INSPECT) && (down==1 || w->selecting)) {
        RECT dst=w->dest[0], hit;
        const Image *a=w->src[0];
        int sx,sy;
        if (!IntersectRect(&hit,&dst,&w->tile[0]) || (down && !PtInRect(&hit,p))) return;
        sx=(int)(((long long)clamp_int(x,hit.left,hit.right-1)-dst.left)*a->width/(dst.right-dst.left));
        sy=(int)(((long long)clamp_int(y,hit.top,hit.bottom-1)-dst.top)*a->height/(dst.bottom-dst.top));
        if (w->mode==INSPECT) {
            w->sample_x=sx; w->sample_y=sy;
        } else {
            if (down) {
                w->x0=sx; w->y0=sy;
                w->selecting=1;
                SetCapture(w->win);
            }
            w->x1=sx; w->y1=sy;
        }
        InvalidateRect(w->win,NULL,FALSE);
        return;
    }
    if (down) {
        w->drag = (down == 1 && w->mode == WIPE && !w->heat) ? 2 : 1;
        w->px = x;
        w->py = y;
        SetCapture(w->win);
    }
    if (w->drag == 2) {
        RECT r = w->tile[1];
        if (r.right > r.left)
            SendMessageA(ctl(w,SPLIT),TBM_SETPOS,TRUE,clamp_int(100*(x-r.left)/(r.right-r.left),0,100));
        InvalidateRect(w->win,NULL,FALSE);
    } else if (w->drag == 1 && !down) {
        int dx = (int)((w->tile[0].right-w->tile[0].left)*(w->zoom-1)/2);
        int dy = (int)((w->tile[0].bottom-w->tile[0].top)*(w->zoom-1)/2);
        w->pan_x = clamp_int(w->pan_x+x-w->px,-dx,dx);
        w->pan_y = clamp_int(w->pan_y+y-w->py,-dy,dy);
        w->px = x;
        w->py = y;
        InvalidateRect(w->win,NULL,FALSE);
    }
    for (i = (w->mode == WIPE ? 1 : 0); i < w->count; i++) {
        RECT dest = w->dest[i];
        const Image *a = w->src[i];
        int sx, sy;
        char text[220];
        if (!PtInRect(&w->tile[i],p)) continue;
        if (down == 1 && w->mode == FILTERS && i >= 2) {
            SendMessageA(ctl(w,CHOICE),CB_SETCURSEL,i-2,0);
            InvalidateRect(w->win,NULL,FALSE);
        }
        if (!PtInRect(&dest,p)) break;
        sx = (int)(((long long)x-dest.left)*a->width/(dest.right-dest.left));
        sy = (int)(((long long)y-dest.top)*a->height/(dest.bottom-dest.top));
        if (w->mode == TEXTURE && i < 2 && sx && sy && sx < a->width-1 && sy < a->height-1) {
            w->sample_x = sx;
            w->sample_y = sy;
            InvalidateRect(w->win,NULL,FALSE);
        } else if (w->mode == WIPE) {
            const Image *original = w->s->original, *current = w->s->current;
            int range = original->maxval == current->maxval ? original->maxval : 255;
            size_t pos = (size_t)sy*a->width+sx;
            int d = abs(image_sample(original,pos,range)-image_sample(current,pos,range));
            snprintf(text,sizeof text,"(%d, %d)    Original %d / %d    Current %d / %d    Absolute difference %d / %d    |    %.2fx fit",
                     sx,sy,original->pixels[pos],original->maxval,current->pixels[pos],current->maxval,d,range,w->zoom);
            note(w,text);
            return;
        }
        break;
    }
    note(w,w->status);
}

static void lab_command(LabWindow *w, int id, int code)
{
    if (w->initializing) return;
    if (id >= TAB && id < TAB+4) { switch_lab(w,id-TAB); return; }
    if (id>=EXTRA_TAB && id<EXTRA_TAB+4) { switch_lab(w,INSPECT+id-EXTRA_TAB); return; }
    switch (id) {
    case DATASET:
        if (code==CBN_SELCHANGE) refresh_lab(w);
        return;
    case DENSITIES: case METHOD: case KSIZE: case METRIC:
        if (code==CBN_SELCHANGE && w->valid && w->mode==DASH) {
            if (id!=METRIC && !select_trial(w)) {
                w->valid=0;
                snprintf(w->status,sizeof w->status,"Insufficient memory. Run trials again.");
                note(w,w->status);
            }
            InvalidateRect(w->win,NULL,FALSE);
        }
        return;
    case TRIAL_SEED:
        if (code==EN_CHANGE && w->mode==DASH) schedule(w);
        return;
    case RERUN: case RESET_WALK: case REGION_RESET: refresh_lab(w); return;
    case NEXT_WAVE:
        if (w->valid && w->mode==WALK) { walk_step(&w->walk); walk_update(w); }
        return;
    case PLAY_WALK:
        if (w->valid && w->mode==WALK) {
            if (w->playing) { KillTimer(w->win,2); w->playing=0; }
            else w->playing=SetTimer(w->win,2,170,NULL)!=0;
            walk_update(w);
        }
        return;
    case IDCANCEL: case CLOSE_LAB: DestroyWindow(w->win); return;
    case APPLY: apply_lab(w); return;
    case FIT:
        w->zoom = 1; w->pan_x = w->pan_y = 0;
        InvalidateRect(w->win,NULL,FALSE);
        break;
    case SEED: if (code == EN_CHANGE && w->mode == FILTERS) schedule(w); break;
    case IDOK: case RUN: refresh_lab(w); break;
    case CSV: lab_file(w,1); break;
    case SECOND: lab_file(w,0); break;
    case CHOICE: InvalidateRect(w->win,NULL,FALSE); break;
    case MODE: if (code == CBN_SELCHANGE) refresh_lab(w); break;
    case PRESET:
        if (code == CBN_SELCHANGE) {
            static const int values[][3] = {{14,3,8},{14,10,25},{14,25,50},{25,10,25}};
            int k = choice(w,PRESET), i;
            if (k < 0 || k >= 4) break;
            for (i = 0; i < 3; i++) SendMessageA(ctl(w,SIGMA+i),TBM_SETPOS,TRUE,values[k][i]);
            refresh_lab(w);
        }
        break;
    case ROTATE_B: {
        char err[ERR_LEN];
        Image *b = transform_rotate(w->s->current,90,err,sizeof err);
        if (!b) { note(w,err); break; }
        image_free(w->other);
        w->other = b;
        snprintf(w->other_name,sizeof w->other_name,"B = A rotated 90 degrees");
        refresh_lab(w);
        break;
    }
    case ORIGINAL_B:
        image_free(w->other);
        w->other = NULL;
        refresh_lab(w);
        break;
    case HEAT:
        w->heat = IsDlgButtonChecked(w->win,HEAT) == BST_CHECKED;
        EnableWindow(ctl(w,SPLIT),!w->heat);
        refresh_lab(w);
        break;
    default: break;
    }
}

static LRESULT CALLBACK lab_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    LabWindow *w = (LabWindow *)GetWindowLongPtrA(hwnd,GWLP_USERDATA);
    if (msg == WM_CREATE) {
        w = (LabWindow *)((CREATESTRUCTA *)lp)->lpCreateParams;
        SetWindowLongPtrA(hwnd,GWLP_USERDATA,(LONG_PTR)w);
        w->win = hwnd;
        w->initializing = 1;
        controls(w);
        w->initializing = 0;
        switch_lab(w,FILTERS);
        return 0;
    }
    if (!w) return DefWindowProcA(hwnd,msg,wp,lp);
    switch (msg) {
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lp)->ptMinTrackSize.x = u(w,900);
        ((MINMAXINFO *)lp)->ptMinTrackSize.y = u(w,570);
        return 0;
    case WM_SIZE:
        MoveWindow(ctl(w,STATUS),u(w,12),HIWORD(lp)-u(w,33),LOWORD(lp)-u(w,24),u(w,28),TRUE);
        InvalidateRect(hwnd,NULL,FALSE);
        return 0;
    case WM_COMMAND: lab_command(w,LOWORD(wp),HIWORD(wp)); return 0;
    case WM_HSCROLL:
        if (w->mode == WIPE) InvalidateRect(hwnd,NULL,FALSE);
        else {
            if (w->mode == EDGES || w->mode==INSPECT) SendMessageA(ctl(w,PRESET),CB_SETCURSEL,4,0);
            schedule(w);
        }
        return 0;
    case WM_TIMER:
        if (wp==1) refresh_lab(w);
        if (wp==2 && w->playing && w->valid && w->mode==WALK) {
            walk_step(&w->walk);
            walk_update(w);
        }
        return 0;
    case WM_MOUSEWHEEL:
        w->zoom = fmin(16,fmax(1,w->zoom*(GET_WHEEL_DELTA_WPARAM(wp)>0 ? 1.25 : 0.8)));
        w->pan_x = w->pan_y = 0;
        InvalidateRect(hwnd,NULL,FALSE);
        return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MOUSEMOVE:
        mouse_lab(w,GET_X_LPARAM(lp),GET_Y_LPARAM(lp),msg == WM_MOUSEMOVE ? 0 : msg == WM_LBUTTONDOWN ? 1 : 2);
        return 0;
    case WM_LBUTTONUP: case WM_RBUTTONUP:
        if (w->selecting) {
            char err[ERR_LEN];
            mouse_lab(w,GET_X_LPARAM(lp),GET_Y_LPARAM(lp),0);
            w->selecting=0;
            if (!region_update(w,err,sizeof err)) {
                w->valid=0;
                snprintf(w->status,sizeof w->status,"%s",err);
                note(w,err);
            }
            InvalidateRect(hwnd,NULL,FALSE);
        }
        if (GetCapture() == hwnd) ReleaseCapture();
        w->drag = 0;
        return 0;
    case WM_CAPTURECHANGED:
        w->drag=0;
        if (w->selecting) refresh_lab(w);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: paint_lab(w); return 0;
    case WM_CTLCOLORSTATIC:
        SetTextColor((HDC)wp,INK);
        SetBkColor((HDC)wp,PAPER);
        SetDCBrushColor((HDC)wp,PAPER);
        return (LRESULT)GetStockObject(DC_BRUSH);
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    case WM_DESTROY: KillTimer(hwnd,1); PostMessageA(GetWindow(hwnd,GW_OWNER),WM_NULL,0,0); return 0;
    default: return DefWindowProcA(hwnd,msg,wp,lp);
    }
}

int lab_window(void *owner, void *font, void *bold, int dpi, Session *session)
{
    WNDCLASSA wc = {0};
    LabWindow w = {0};
    RECT work;
    HWND hwnd;
    MSG msg;
    int width, height;
    w.dpi = dpi;
    w.font = (HFONT)font;
    w.bold = (HFONT)bold;
    w.s = session;
    w.sample_x = session->current->width/2;
    w.sample_y = session->current->height/2;
    wc.lpfnWndProc = lab_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "ImgprocAnalysis";
    wc.hCursor = LoadCursor(NULL,IDC_ARROW);
    if (!RegisterClassA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return 0;
    SystemParametersInfoA(SPI_GETWORKAREA,0,&work,0);
    width = min(u(&w,1220),work.right-work.left);
    height = min(u(&w,820),work.bottom-work.top);
    hwnd = CreateWindowExA(0,wc.lpszClassName,"Analysis lab  |  imgproc",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
                            (work.left+work.right-width)/2,(work.top+work.bottom-height)/2,width,height,
                            (HWND)owner,NULL,wc.hInstance,&w);
    if (hwnd) {
        EnableWindow((HWND)owner,FALSE);
        ShowWindow(hwnd,SW_SHOW);
        while (IsWindow(hwnd)) {
            int rc = (int)GetMessageA(&msg,NULL,0,0);
            if (rc <= 0) {
                if (!rc) PostQuitMessage((int)msg.wParam);
                DestroyWindow(hwnd);
                break;
            }
            if (!IsDialogMessageA(hwnd,&msg)) {
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
        }
        EnableWindow((HWND)owner,TRUE);
        SetActiveWindow((HWND)owner);
    }
    clear_preview(&w);
    image_free(w.other);
    return w.applied;
}
#endif
