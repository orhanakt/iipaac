# imgproc — Design document

This document explains **how the program is built and why**: the module structure, the data
structures, who owns which memory, how a user action travels through the code, and how each
algorithm works. It is written so that either team member can explain any part of the program,
trace an execution, or make a small change during the demonstration. For build/run
instructions see `README.md`; for practice tasks see `docs/LIVE_TASK_PRACTICE.md`.

---

## 1. Layers and modules

```
                 ┌──────────────────────────── main.c ────────────────────────────┐
                 │  command-line options → interactive menu, GUI, script, batch,   │
                 │  experiment, sample generation                                  │
                 └────────┬───────────────────────┬───────────────────────┬────────┘
   USER INTERACTION       │                       │                       │
                 ┌────────▼────────┐     ┌────────▼─────────┐    ┌────────▼────────┐
                 │ ui.c     menus  │     │ script.c command │    │ experiment.c    │
                 │ input.c  input  │────►│ language, batch  │    │ stats.c samples │
                 │ viewer.c display│     └────────┬─────────┘    └────────┬────────┘
                 │ gui.c   (--gui) │              │                       │
                 └────────┬────────┘              │                       │
   SESSION                │      ┌────────────────▼──────────┐            │
                 ┌────────▼──────▼──┐   ┌─────────────────┐   │            │
                 │ session.c        │──►│ history.c        │   │            │
                 │ original/current │   │ pipeline + log   │   │            │
                 │ undo/redo stacks │   └─────────────────┘   │            │
                 └────────┬─────────┘                          │            │
                 ┌────────▼─────────────────────────────────────┘            │
                 │ ops.c   text ⇄ Op ⇄ function   (one table for all operations)
                 └────────┬──────────────────────────────────────────────────┤
   PROCESSING             │                                                  │
     ┌──────────┬─────────┼──────────┬─────────┬─────────┬──────────┐        │
 transform.c intensity.c filter.c  edge.c    lbp.c    noise.c   metrics.c ◄──┘
     └──────────┴─────────┴──────────┴─────────┴─────────┴──────────┘
                                   │
   DATA / FILES          image.c (Image struct)      image_io.c (PGM, BMP, CSV)
                                   │
   HELPERS               util.c (errors, strings, paths)      memcheck.c (debug builds)
```

Rules the structure follows (all required by the specification):

* **User interaction** lives in `ui.c` (menus, prompts) and `viewer.c` (everything shown on the
  screen: ASCII preview, window, histogram bar chart, history listing, operation list).
  `script.c` is a second front end that reads commands from text instead of menus.
* **Core processing** modules (`transform`, `intensity`, `filter`, `edge`, `lbp`, `noise`,
  `metrics`) and the data modules (`image`, `image_io`, `history`, `session`, `ops`, `samples`)
  **never print to the console and never read input**. This can be checked with
  `grep -n "printf(" src/...` — only `snprintf` (into a string) and `fprintf` (into a file) appear.
  Each processing function takes a `const Image *` and returns a new image or a number, so it can
  be tested without the menu (`tests/test_main.c` does exactly that).
* `gui.c` (Windows only, `imgproc --gui`) is a third front end: a window with the same
  operations. It contains no processing and calls the same session functions and the same
  parser as the menu and scripts (§10).
* `experiment.c` is a *driver* like `script.c`: it runs processing functions, writes its result
  files and prints its progress. It contains no image-processing algorithm itself.
* **File handling** for images is only in `image_io.c`. The history and experiment modules write
  their own text/CSV reports.
* `ops.c` is the bridge: one table describes every operation once (name, parameters, category,
  description). The menu, the command prompt, scripts, batch mode and the history all use it, so
  `median 3` means the same thing everywhere and a recorded history can always be replayed.

### Module dependencies (from the `#include` lines)

| Module | Uses |
|---|---|
| `image.c` | — |
| `util.c`, `memcheck.c`, `stats.c` | — |
| `input.c` | `util` |
| `viewer.c` | `image`, `intensity` (histogram type), `history`, `ops` (operation table) |
| `image_io.c`, `transform.c`, `lbp.c`, `noise.c`, `metrics.c`, `filter.c` | `util` |
| `history.c` | `ops` (readable step descriptions), `util` |
| `intensity.c`, `edge.c` | `filter`, `util` |
| `ops.c` | `transform`, `intensity`, `filter`, `edge`, `lbp`, `noise`, `util` |
| `session.c` | `ops`, `history`, `image_io`, `metrics`, `util` |
| `script.c` | `session`, `image_io`, `intensity`, `edge`, `lbp`, `metrics`, `viewer`, `util` |
| `experiment.c` | `filter`, `edge`, `noise`, `metrics`, `stats`, `image_io`, `util` |
| `samples.c` | `noise`, `image_io`, `util` |
| `ui.c` | `input` and everything it offers in its menus |
| `gui.c` | `session`, `ops`, `history`, `image_io`, `intensity` (histogram, statistics), `viewer` (image drawing), `util` |
| `main.c` | `ui`, `gui`, `script`, `session`, `experiment`, `samples`, `memcheck`, `util` |

There are no cycles: lower layers never include higher ones.

---

## 2. Data structures

### `Image` — `src/image.h`
```c
typedef struct {
    int width, height;        /* > 0, at most 65535 each, width*height <= 10^8 */
    int maxval;               /* 1..255, preserved from the file              */
    unsigned char *pixels;    /* width*height values, row-major                */
} Image;
#define IMG_AT(img, x, y) ((img)->pixels[(size_t)(y) * (size_t)(img)->width + (size_t)(x)])
```
One `malloc` for the struct, one `calloc` for the pixels. Row-major means pixel `(x, y)` is at
index `y * width + x`; the cast to `size_t` prevents `int` overflow for large images.
`unsigned char` is enough because `maxval ≤ 255`. Intermediate results that need sign or
fractions (gradients, Gaussian smoothing, SSIM sums) use separate `double` buffers.

### `Op` and `OpInfo` — `src/ops.h`
```c
typedef struct { OpType type; int nparams; double p[5]; } Op;              /* one operation   */
typedef struct { const char *name; int min_params, max_params; const char *kinds;
                 const char *usage, *category, *description; } OpInfo;      /* its description */
```
`OP_TABLE[]` in `ops.c` has one `OpInfo` per `OpType`, **in the same order as the enum**.
`kinds` says how to parse each parameter: `i` integer, `d` real, `f` flip direction (`h`/`v`),
`l` LBP mode. All parameters are stored as `double`; integers are rounded back with `as_int`.

### `Session` and `UndoEntry` — `src/session.h`
```c
typedef struct { Image *image; StringList pipeline; char label[128]; } UndoEntry;
typedef struct {
    Image *original, *current;          /* original is never modified          */
    char filename[1024], last_saved[1024];
    PgmFormat format; int dirty;        /* dirty = unsaved changes             */
    UndoEntry undo[32]; int undo_count; /* fixed-size stacks, oldest dropped   */
    UndoEntry redo[32]; int redo_count;
    History history; double last_op_seconds;
} Session;
```
An undo entry stores **the image and the pipeline as they were before the action**. Restoring
both is what keeps the history exact after undo, redo and reset.

### `History` and `StringList` — `src/history.h`
`StringList` is a growable array of `malloc`'d strings (`sl_push` copies the text,
`sl_free` releases everything). `History` holds two lists:
* `pipeline` — the operations that turn the original into the current image (changes with
  undo/redo/reset, replayable);
* `log` — everything that happened, in order (never shrinks).

### Other structures
| Structure | File | Purpose |
|---|---|---|
| `Histogram` | `intensity.h` | 256 counts over the normalised 0..255 range + total |
| `Stat` | `stats.h` | n, mean and sample standard deviation of a set of measurements |
| `ImageStats` | `intensity.h` | min, max, mean, std. dev., median, entropy, distinct values |
| `CannyStages` | `edge.h` | optional copies of every Canny stage (smoothed, magnitude, direction, NMS, classes) |
| `QualityMetrics` | `metrics.h` | MSE, MAE, PSNR, SSIM, `perfect` flag |
| `Rng` | `noise.h` | 64-bit state of the reproducible random generator |
| `ExperimentConfig` | `experiment.h` | densities, sizes, seeds, repetitions … |
| `Results` / `Measure` | `experiment.c` | one `Measure` per (image, density, filter, size, seed) in one flat array |
| `ScriptContext` | `script.h` | batch flag and the `$NAME`, `$IN`, `$OUT` substitutions |

---

## 3. Memory ownership rules

The debug heap checks the scenarios in `docs/MEMORY_CHECK.md`. In the implementation,
every allocation follows one of these rules:

| Rule | Examples |
|---|---|
| **A function that returns `Image *` returns a NEW image that the caller owns** and must free with `image_free`. On failure it returns `NULL`, writes a message into `err`, and has freed everything it allocated. | `pgm_load`, `image_create`, `image_clone`, every `transform_*`, `intensity_*`, `filter_*`, `edge_detect`, `edge_canny`, `lbp_image`, `noise_*`, `op_apply` |
| **Inputs are `const Image *` and are never modified.** | all processing functions |
| `image_free(NULL)` is allowed, so cleanup code does not need `if`s. | everywhere |
| **Handing an image to the session transfers ownership.** | `session_set_image` (frees it even on failure); `session_apply` puts the result into `current` and moves the old `current` into the undo stack (`stack_push` owns it from then on) |
| Undo/redo **move** pointers between `current` and the stacks; nothing is copied, nothing is lost. A full stack frees its oldest entry. | `session_undo`, `session_redo`, `stack_push` |
| `session_free` frees `original`, `current`, every stack entry and the history. | end of `ui_run`, `--script`, every batch file |
| Strings stored in a `StringList` are private copies (`util_strdup`). | `sl_push`, `sl_copy` |
| Functions with many buffers use **one cleanup label**: every pointer starts as `NULL`, and both the error path and the normal path free all of them. | `edge_canny` (`fail:`), `experiment_run` (`done:`) |
| Optional outputs are owned by the caller and have their own free function. | `CannyStages` → `canny_stages_free` |

## 4. Error-handling convention

* Functions report errors through a caller-supplied buffer: `char *err, size_t errlen`
  (`ERR_LEN` = 256), filled with `set_error(err, errlen, "format", ...)`.
* Return value: `NULL` for `Image *` functions, `0` for `int` functions; success is non-NULL / `1`.
* Every `malloc`, `calloc`, `fopen` and `fwrite` result is checked. Files that are written are
  closed with `util_close_checked`, which also reports any earlier failed write (`ferror`), so a
  full disk cannot silently truncate an image, a history file or an experiment result.
* Every operation's result is checked at run time against the size it must have
  (`op_expected_size` in `ops.c`, called by `session_apply`): enlarge f → w·f × h·f, reduce d →
  ⌊w/d⌋ × ⌊h/d⌋, rotate 90/270 → h × w, crop/resize → the requested size, all others →
  unchanged. A wrong size is reported as an internal error and the result is discarded (T86).
* Size arithmetic happens **before** allocation: `image_size_ok` rejects sizes whose product
  would overflow or exceed the limit, so `calloc` is never called with a wrapped-around size.
* The user interface prints the message and keeps going; nothing calls `exit()` on an error.
  The GUI shows the same message in its message line (red for errors).
* Writing never destroys a file by accident: every menu dialog that writes a file asks before
  replacing an existing one (`confirm_overwrite` in `ui.c`, test T90). Scripts and batch jobs
  overwrite without asking, because replaying a history must reproduce its outputs.
* Output folders are created together with any missing parent folders (`util_mkdir`, T88).
* End of input (EOF) is treated as "quit": `input_line` (`input.c`) sets a flag, every prompt returns 0,
  and `ui_run` leaves its loop and frees the session (test T77).

---

## 5. How a user action travels through the code

### 5.1 Menu: "6 → 3 → K = 3" (median filter)

1. `ui_run` (`ui.c`) reads the choice with `input_int("Choice: ", 0, 20, …)` (`input.c`), which loops until
   the input is a whole number in range. `6` → `filter_menu(&s)`.
2. `filter_menu` reads `3` (median) and the size `K` with `input_int_default`, re-asking until
   `K` is odd, then builds the operation: `make_op(OP_MEDIAN, 1, 3, …)` → `Op{OP_MEDIAN, 1, {3}}`.
3. `apply_op(s, &op)` (`ui.c`) remembers the old size and calls `session_apply`.
4. `session_apply` (`session.c`):
   * starts the timer, calls `op_apply(s->current, op, err, …)`;
   * `op_apply` (`ops.c`) switches on `op->type`: `case OP_MEDIAN: return filter_median(src, 3, …)`;
   * `filter_median` → `rank_filter(src, 3, RANK_MEDIAN, …)` (`filter.c`): checks the size,
     allocates the result with `new_like`, and for every pixel copies the 3×3 neighbourhood
     (borders replicated with `clamp_int`) into `window[]`, sorts it with insertion sort and writes
     `window[4]` into the **new** image;
   * back in `session_apply`: if the result is `NULL`, return 0 — `current` was never touched.
     The result's size is compared with `op_expected_size` (for a median: unchanged); a mismatch
     would be reported and the result freed. Otherwise `op_format` produces `"median 3"`.
     The function copies the current pipeline, appends the new command and records the log
     entry before committing. If any allocation fails it discards the candidate result.
     `commit` moves the original pipeline and current image to the undo stack, installs
     the prepared pair, clears redo and marks the session dirty.
5. `apply_op` prints `OK: median 3 (256x256 -> 256x256, 2.1 ms)`.

### 5.2 The same operation from a script line

`command_execute(s, "median 3", …)` (`script.c`) removes comments, splits the line with
`script_tokenize`, sees that `median` is not a session command, and calls
`op_parse_tokens(tokens, …)`. That looks `median` up in `OP_TABLE`, checks the parameter count
(1..1) and type (`i`), and fills the same `Op{OP_MEDIAN, 1, {3}}`. From here it is **the same
call** `session_apply` as in 5.1. This is why an exported history (which contains these lines)
replays to the identical image (tests T70, T74, T76).

### 5.3 Undo

`session_undo` (`session.c`) takes the top undo entry `e`, pushes the **current** state onto the
redo stack with the same label, then sets `current = e->image` and moves `e->pipeline` back into
the history; it logs `undo (reverted: median 3)` and clears the entry. No image is copied:
pointers move between `current` and the two stacks. `session_redo` is the mirror image.
`session_reset` is undoable because it pushes the current state like any operation.

### 5.4 Loading a file

Before anything is replaced, the user interface protects unsaved work: `confirm_discard`
(`ui.c`) asks *save / discard / cancel* when `dirty` is set. It is called from the Load menu
(`load_dialog`), on exit, and in the command prompt before a `load` line or a script that
contains one (`script_line_is_load`, `script_file_loads_image`; test T83).

`session_load` → `pgm_load` (`image_io.c`):
1. `fopen` (missing file → message), read 2 bytes: `P2` or `P5`, anything else is described
   (`describe_magic`: "P3 is an ASCII PPM (colour image)" …).
2. `read_header_value` three times (width, height, maxval). `read_token` skips whitespace and
   `#` comments; `parse_unsigned` accepts digits only and stops at the limit, so huge numbers
   cannot overflow.
3. Check `width, height > 0`, `image_size_ok` (overflow/limit), `1 ≤ maxval ≤ 255`.
4. `image_create`, then read the pixels: P2 token by token (missing / malformed / out-of-range
   values are reported with row and column, and anything but whitespace or comments after the
   last pixel is reported as extra data, T89); P5 with one `fread` and a range check.
5. Any failure frees the half-built image and returns `NULL`; `session_load` then returns 0 and
   **the previous session is untouched**. On success `session_set_image` stores the image as
   `original`, a clone as `current`, clears both stacks and starts a new history. The menu then
   prints the size and basic statistics (min, max, mean, standard deviation …), T91.

### 5.5 A failing operation ("crop 500 0 10 10" on a 256×256 image)

`transform_crop` sees `x ≥ width`, writes "crop rectangle … lies outside the 256x256 image" into
`err` and returns `NULL` **before allocating anything**. `session_apply` returns 0 without
touching `current`, the stacks or the history; `apply_op` prints `FAILED … The current image was
not changed.` (tests T29, T68, T75).

---

## 6. Algorithms

N = number of pixels, k = neighbourhood size, M = `maxval`.

### Geometry (`transform.c`)
| Operation | Method | Cost |
|---|---|---|
| `transform_enlarge` | nearest neighbour: `dst(x,y) = src(x/f, y/f)` (integer division) | O(N f²) |
| `transform_reduce` | average of each d×d block, rounded `(sum + d²/2) / d²`. `REDUCE_DISCARD` (default): incomplete edge blocks discarded → ⌊w/d⌋×⌊h/d⌋; `REDUCE_REJECT` (`reduce D reject`): error unless d divides w and h | O(N) |
| `transform_rotate` | index mapping; 90° clockwise: `dst(h−1−y, x) = src(x, y)`, width and height swap | O(N) |
| `transform_flip` | `dst(w−1−x, y)` (horizontal) or `dst(x, h−1−y)` (vertical) | O(N) |
| `transform_crop` | validate, then `memcpy` each row | O(w·h) |
| `transform_resize_bilinear` | pixel-centre mapping `sx = (x+0.5)·W/w − 0.5`, weighted average of 4 neighbours | O(N) |
| `transform_rotate_any` | inverse mapping: for every destination pixel rotate back into the source and sample bilinearly | O(N) |

### Intensity (`intensity.c`)
* **Negative** `M − v`; **brightness** `clamp(v + o, 0, M)`.
* **Contrast stretch** `round((v − lo)·M / (hi − lo))` with `lo, hi` = min/max (or percentiles);
  returns an unchanged copy if `hi ≤ lo` (constant image, no division by zero). Implemented with a
  256-entry look-up table, so the cost is O(N).
* **Threshold** `v ≥ T → M, else 0`. **Otsu** tries every T and keeps the one with the largest
  between-class variance `w₀·w₁·(μ₀ − μ₁)²`. **Adaptive**: `v > mean_k(x,y) − C`, local mean from
  `filter_box_mean_double`.
* **Equalization** `round((cdf(v) − cdf_min)·M / (N − cdf_min))`; unchanged if `N = cdf_min`.
  Hand example in test T81.
* **Histogram** for display/CSV: value `v` goes to bin `round(v·255/M)`, so images with
  `maxval < 255` still use 256 bins over 0..255. **Statistics** from the raw histogram: mean,
  population standard deviation, median, Shannon entropy.

### Filters (`filter.c`) — boundary policy: replication (`clamp_int` on coordinates)
* **Mean**: separable exact integer sums — first k values along each row into a `long` buffer,
  then k of those down each column; divide by k² with rounding. O(N k) instead of O(N k²), and it
  never writes into the image it reads (test T42).
* **Gaussian**: 1-D kernel `exp(−i²/2σ²)` normalised to sum 1; applied along rows then columns in
  `double`. The product of two normalised 1-D kernels is the normalised 2-D kernel
  (`filter_gaussian_kernel` builds it for display; test T44).
* **Median**: copy the k² neighbours into a small array, insertion sort, take the middle.
  O(N k⁴) in the worst case — fine for k ≤ 5, which is why the median is the slowest filter in
  the timing results (~3 ms for 3×3, ~11 ms for 5×5 on 256×256).
* **Erode/dilate**: same window, minimum or maximum. **Unsharp**: `v + a·(v − gaussian(v))`.

### Edges (`edge.c`)
* The image is first scaled to 0..255 (`image_to_255`).
* **Sobel / Prewitt** in one function, `edge_gradients_double`: `Gx = (right column − left
  column)/norm`, `Gy = (bottom row − top row)/norm`, with centre weight 2 and norm 4 for Sobel,
  weight 1 and norm 3 for Prewitt. Magnitude `√(Gx² + Gy²)` = gray-level change per pixel, so a
  0→255 step gives 255 (test T48). Output: clamped strength, or binary map if a threshold is given.
* **Canny** (`edge_canny`):
  1. Gaussian smoothing, kernel size `2⌈3σ⌉ + 1`, in `double`;
  2. Sobel gradient magnitude and direction `atan2(Gy, Gx)`;
  3. **non-maximum suppression** (`canny_nonmax_suppression`): the direction is rounded to
     0°, 45°, 90° or 135° and a pixel survives only if it is ≥ the neighbour in front of it and
     > the neighbour behind it along the gradient (the asymmetry keeps one pixel of a flat ridge,
     giving one-pixel-thin edges, test T52);
  4. **double threshold**: `≥ high` strong, `≥ low` weak, else none (`low < high` enforced);
  5. **hysteresis** (`canny_hysteresis`): every strong pixel is pushed on a stack; popping a pixel
     marks its 8 neighbours that are weak and not yet marked, and pushes them too. This is a
     flood fill, so a weak pixel survives if it is connected to a strong pixel through **any
     chain** of weak pixels, not just when it touches one (test T53). Each pixel is pushed at most
     once, so the cost is O(N).

### LBP (`lbp.c`)
Neighbours are visited clockwise from the top-left; the first one is bit 7 (value 128), the left
neighbour is bit 0; a bit is 1 when the neighbour ≥ the centre (ties count as 1, test T79). The
code of `[90 20 60; 10 50 80; 30 70 40]` is `1,0,1,1,0,1,0,0` = 180 (test T54). Border pixels are
0 in the LBP image and are not counted in the histogram, which is divided by the number of
interior pixels so it sums to 1. Rotation-invariant code = the smallest of the 8 circular bit
rotations (180 → 45); a 90° image rotation shifts the bits by 2, so the histogram is unchanged
(test T58). Distance: sum of absolute differences, between 0 (identical histograms) and 2.

### Noise and metrics
* `rng_seed` scrambles the seed with splitmix64; `rng_next` is xorshift64*. Being our own code, the
  same seed gives the same noise with every compiler (unlike `rand()`).
* Salt-and-pepper picks **exactly** `round(density·N)` different pixels with a partial
  Fisher–Yates shuffle of the index array; the first half become 0, the rest M (test T60). It works
  on a clone, so the clean image is untouched (test T61).
* When maximum gray values differ, comparisons and difference images put both inputs on a common 0–255 scale. Equal ranges keep their native units.
* `metrics_psnr` returns `HUGE_VAL` (infinity) when MSE = 0; it is printed as
  "inf (perfect reconstruction)". SSIM uses 7×7 windows whose sums come from integral images
  (O(N)).

### Experiment (`experiment.c`)
For every image, density and seed one noisy image is made, and **every filter is applied to that
same noisy image**. Differences such as "median 3×3 minus mean 3×3" are therefore paired: the
noise is identical, only the filter differs. The mean and sample standard deviation of the paired
differences give a 95% confidence interval `mean ± t·sd/√n`. These formulas live in their own
module, `stats.c` (`stats_describe`, `stats_t_critical95`, `stats_ci95`, `stats_verdict`), and
are checked with hand-calculated tests (T94, T95).
A hypothesis is "supported" only when the whole interval is on the predicted side of zero.

---

## 7. Design decisions and alternatives

| Decision | Alternative considered | Why this one |
|---|---|---|
| Keep the file's `maxval` | rescale everything to 0..255 on load | saving and reloading never changes pixels; nothing is hidden from the user. `normalize` is available when 0..255 is wanted |
| Replicate borders | reflect, zero padding | zero padding darkens borders; replication is simple, works for 1×1 images, and is used consistently by every filter and edge detector |
| Discard incomplete blocks in `reduce` by default, `reject` on request | only one of the two | the specification names both options. Discarding makes every divisor up to the image size work (the lost border is < d pixels); `reject` is for users who must not lose any pixel. The policy is a second parameter (`reduce 3 reject`), so scripts and the history record it |
| GUI with the plain Win32 API | a toolkit (GTK, Qt) | no external library (a requirement); only Windows has a built-in window system API in C. Linux keeps the console menu |
| GUI form fills a token list for `op_parse_tokens` | build `Op` structures in the GUI | one parser for menu, scripts and GUI: the GUI cannot accept a value a script would reject, and its pipeline replays as a script (checked byte for byte by `tools/gui_check.ps1`) |
| Every operation returns a new image | modify in place | a failed operation cannot damage the current image; undo becomes a pointer swap; in-place filtering would read already filtered values |
| One operation table (`ops.c`) | separate code for menu and scripts | the history is guaranteed to be replayable, and adding an operation means one table row + one `case` |
| Undo entries store the pipeline | recompute the pipeline on undo | simple and always correct, also for reset and redo |
| Fixed undo depth (32) | unlimited | bounded memory: at most 32 + 32 + 2 images per session |
| Own random generator | `rand()` | `rand()` differs between compilers, so seeds would not be reproducible |
| Mean filter with separable sums | direct k×k sums | identical exact integer result, faster |
| Sorting median as a reference | sliding histogram in `median_fast` | both use replicated borders. The photo study checks pixel equality before comparing times |

## 8. Known limitations

* 16-bit PGM (`maxval > 255`) and colour images are rejected with a message, not supported.
* The median filter is O(k⁴) per pixel: large windows (11×11 and up) on big images are slow.
* The graphical viewer and the graphical interface exist only on Windows (the ASCII preview and
  the console menu work everywhere). The GUI uses the ANSI ("A") Windows functions like the rest of
  the program uses `fopen`, so file names must be representable in the Windows code page.
* In scripts, an unquoted `#` starts a comment. Quote file names such as `"images/frame#2.pgm"`.
* AddressSanitizer is not installed on the development machine; locally, leaks and buffer
  overruns are checked with the debug heap (`build.bat memcheck`). The gcc and clang builds
  (warnings as errors) and the AddressSanitizer/UBSan run happen in the CI workflow on every
  push; see the repository's Actions tab for each commit's result.

## 9. Verification artefacts

| What | Where | How to regenerate |
|---|---|---|
| 140 correctness / robustness / end-to-end tests | `docs/TEST_RESULTS.md` | `build.bat test` |
| Memory: 0 leaks in every program mode, including the GUI | `docs/MEMORY_CHECK.md` | `build.bat memcheck` |
| Test-suite strength: 39 deliberate bugs, all detected | `docs/MUTATION_TESTING.md` | `python tools/mutation_test.py` |
| Graphical viewer shows both images, program exits normally | `docs/images/viewer_original_vs_current.png` | `powershell -File tools\viewer_check.ps1` |
| GUI: operations, undo, failures, unsaved-changes and overwrite questions, save = script result | `docs/images/gui_main_window.png` | `powershell -File tools\gui_check.ps1` |
| gcc/clang/MSVC builds without warnings, sanitizers, tests | GitHub *Actions* tab | `.github/workflows/ci.yml` (every push) |
| Line coverage of all tests, per file | run summary of the CI *Line coverage* job | `make coverage` (Linux/MinGW with gcc) |
| Experiment raw data, statistics, charts | `results/` | `imgproc --experiment results`, `python tools/plot_results.py` |

---

## 10. Graphical interface (`src/gui.c`, optional, Windows)

The specification says a graphical interface is optional and does not replace any required
functionality. `imgproc --gui [IMAGE]` opens one; the console menu is unchanged and remains the
reference interface (and the only one on Linux/macOS, where `--gui` prints an error).

### 10.1 What is on the screen, and what each part calls

```
 [Open...][Save as...][Undo][Redo][Restore original][Export history...]     File / Edit menus
 Category  v       +- Original --------+ +- Current result --+     Pipeline (replayable)
 Operation list    |                   | |                   |     0. Load image (scene.pgm)
 description       +-------------------+ +-------------------+     1. median filter, 3x3 [median 3]
 PARAM 1 [    ]    +- Histogram: bars = current, line = original -+ Session log
 PARAM 2 [    ]    |                                              | 1. load data/scene.pgm ...
 [    Apply    ]   +----------------------------------------------+
 OK: median 3  (320x240 -> 320x240, 3.05 ms)                      <- message line
 Original 320x240 | Current 320x240, maxval 255: min .. max .. mean .. | undo 1, redo 0 | ...
```

| Part | Calls (existing code) |
|---|---|
| Category list | built from `op_info(i)->category` in table order, so a new operation appears automatically |
| Parameter boxes | labels from `gui_param_labels` (the usage text), example values from `gui_default_params` |
| Apply / Enter / double click | `gui_build_op` → `op_parse_tokens` → `session_apply` |
| Undo, Redo, Restore original | `session_undo`, `session_redo`, `session_reset` |
| Open | `gui_confirm_discard`, file dialog, `session_load` |
| Save as | file dialog, `gui_confirm_overwrite`, `session_save` (P2/P5) or `bmp_save` |
| Export history | `history_export` (same call as menu 13) |
| Image panes | `viewer_dib_make`, `viewer_dib_paint` (shared with the viewer window) |
| Histogram | `histogram_compute` for both images; bar height ∝ √count |
| Pipeline / log lists | `History.pipeline` (described with `history_describe_step`) and `History.log` |
| Status bar | `image_stats` of the current image, `undo_count`, `redo_count`, `dirty` |

`gui.c` has two parts. The **form helpers** (`gui_param_labels`, `gui_default_params`,
`gui_build_op`) contain no Windows code and are tested on every platform (T108, T109). The
**Win32 shell** below `#ifdef _WIN32` creates the window and the controls and handles messages.

### 10.2 The menu's rules, kept in the GUI

| Rule | Console (`ui.c`) | GUI (`gui.c`) |
|---|---|---|
| Unsaved changes are never lost silently | `confirm_discard`: [s]ave / [d]iscard / [c]ancel | `gui_confirm_discard`: Yes = save / No = discard / Cancel, before Open and on closing the window |
| An existing file is replaced only after asking | `confirm_overwrite` | `gui_confirm_overwrite` (the Save dialog's own overwrite prompt is switched off, so the rule is ours) |
| A failed operation changes nothing | "FAILED … The current image was not changed." | the same text in the message line, in red |
| A BMP export does not count as saving | "the image is still marked unsaved as PGM" | the same |
| The history is replayable | `history_export` | the same call; the pipeline list shows the commands in brackets |

### 10.3 Trace: choosing "median", K = 3, pressing Apply

1. Choosing the category sends `CBN_SELCHANGE` → `gui_fill_operations` lists the operations whose
   `category` is "filter" and remembers the `OpType` of each row in `g->shown[]`.
2. Choosing `median K` sends `LBN_SELCHANGE` → `gui_select_operation`: one box (label "K") is
   shown with the example value "3"; the other boxes are hidden.
3. Apply sends `WM_COMMAND(ID_APPLY)` → `gui_command` → `gui_apply` reads the visible boxes →
   `gui_build_op(OP_MEDIAN, {"3"}, 1, …)` builds the tokens `median 3` and calls
   `op_parse_tokens`, **the function that parses script lines**, which gives `Op{OP_MEDIAN, 1, {3}}`.
4. `session_apply` — from here exactly §5.1 step 4.
5. `set_message` shows "OK: median 3 (…)"; `gui_refresh` rebuilds both display bitmaps and
   histograms, refills the pipeline and log lists, enables Undo, disables Redo, adds `*` to the
   title and rewrites the status bar; `InvalidateRect` makes Windows send `WM_PAINT`, which draws
   panes and histogram into an off-screen bitmap and copies it to the window (no flicker).

An empty box before a filled one ("LOW% empty, HIGH% = 98") is reported by `gui_build_op`;
everything else (wrong count, not a number) is reported by `op_parse_tokens` with the same text a
script gets.

### 10.4 Trace: closing the window with unsaved changes

`WM_CLOSE` → `gui_confirm_discard`: while the image is dirty a Yes/No/Cancel box is shown. *No*
returns 1, *Cancel* returns 0 (the window stays, "Close cancelled"), *Yes* calls `gui_save` and
asks again if the image is still unsaved (Save dialog cancelled, BMP export, write error). On 1,
`DestroyWindow` → `WM_DESTROY` → `PostQuitMessage` → `GetMessage` returns 0, the message loop in
`gui_run` ends, and `gui_run` frees everything.

### 10.5 Memory and resources

* The one `Session` lives in `gui_run`'s `Gui` structure (on its stack) and is freed with
  `session_free` after the message loop — the same ownership rules as the menu (§3).
* The two `ViewerDib` display copies are freed and rebuilt in every `gui_refresh` and freed at the
  end. Brushes, pens and the off-screen bitmap are created and deleted inside each paint; the two
  fonts are deleted at the end; the controls and the menu are destroyed with the window.
* `build.bat memcheck` runs the GUI check against the debug-heap build: 0 leaked blocks.

### 10.6 How it is tested

* **T108, T109** (all platforms): every operation gets one box per parameter and its example
  values apply; boxes give exactly the `Op` of the equivalent script line.
* **`tools/gui_check.ps1`** (Windows): operates the real window by sending its controls the
  messages a click sends (controls are found by the IDs in the enum at the top of the Win32 part).
  It applies operations, undoes, checks two failing operations, resets and undoes the reset,
  takes a screenshot, answers the unsaved-changes and overwrite questions, saves through the real
  Save dialog and compares the file byte for byte with `imgproc --script` running the same
  pipeline, then checks exit code 0. README §5 lists the steps.
* **Mutation testing**: M36–M39 change `gui.c`; `tools/mutation_test.py` runs the GUI check for
  them, and all are detected.
* **CI**: MSVC `/W4 /WX` and the memcheck GUI scenario on Windows; MinGW gcc
  `-Wall -Wextra -Wpedantic -Werror` compiles the Win32 code on Linux; gcc/clang compile the
  portable part on Linux.

### 10.7 Adding an operation

One table row and one `case` (§7) are still all the menu-independent code needs; the GUI lists the
new operation automatically. If it has required parameters, also add example values to
`GUI_DEFAULTS` in `gui.c` — otherwise T108 fails, because the form would offer the operation with
empty required boxes.

## 11. Analysis lab and editable pipeline

* `lab.c` owns the comparison calculations. The six filters share one noisy image, and
  quality is measured against the unchanged reference. The CSV and screen use the same
  results. The Canny preview collects five stages of the same detector used by scripts.
  LBP compares normalized histograms after excluding the outer border.
* `lab_window.c` owns the Windows controls and the temporary preview. Closing the lab
  frees the preview. Applying noise and a selected filter records two commands together
  so that one Undo restores the input. Before/after comparison requires matching dimensions.
* `session_edit` changes a candidate list. `rebuild` replays it on a clone of the original
  and skips disabled lines prefixed with `# off `. Only a successful replay replaces the
  current result. An invalid downstream crop, for example, leaves both stacks unchanged.
  Exported disabled steps are comments, so scripts also skip them.
* `median_fast K` removes the outgoing column and adds the incoming column to a histogram.
  Sixteen groups of sixteen bins locate the middle rank. `amedian MAX_K` starts at 3×3,
  expanding by one ring until the median lies strictly between the extremes. It keeps
  a non-extreme centre or substitutes the median. At the size limit it can fall back to
  the median. Both filters replicate borders and read an unchanged source.
* T110–T127 cover the fixes, algorithms, comparisons, replay and failed edits.
  `tools/gui_check.ps1` exercises the four lab tabs and the pipeline controls.
  `scripts/lab_demo.txt` exercises the portable commands. See `results/photos/README.md`
  for the separate photo study and the speed comparison.

## Inspecting pixels and regions

Pixel samples the replicated 3×3 neighbourhood. The Gaussian example uses this fixed window.
Canny uses its own sigma-dependent window and thresholded non-maximum suppression values.
Region crops before calculating the histogram, Sobel density and SSIM, so boundary replication occurs
at the crop boundary. Equal dimensions permit comparison at matching coordinates, without registration.

Tracking adds every strong pixel to a queue. Each step processes only the previous frontier.
It changes a weak pixel's state before enqueuing it, so each position enters the queue at most once.
The final reached set is compared pixel by pixel with the stack-based detector in T135.
Trials reuses the editor filters with one shared noisy input per density and a common seed.
All four inspection modes own only preview data and leave the session unchanged.

## Recovery and reproducibility

The history borrows the original image from the session. At export, changed or missing input is replaced
in the replay script by an exclusively created snapshot of that original. An existing identical snapshot
can be reused. Keep referenced inputs and paths intact after export.
The allocation hook defaults to disabled. T139 arms it for one allocation at a time and checks image
identity, log length, pipeline, undo and redo on failure. T140 repeats the check when replacing an image.
Windows menu tests redirect handles directly to a child process and check its exit code.
The default experiment verifier recomputes measurements and compares the published
six-decimal quality fields, representative pixels and Canny settings. It validates timing records
without requiring repeated wall-clock measurements to be identical.
