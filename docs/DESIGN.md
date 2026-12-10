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
                 │  command-line options → interactive menu, script, batch,        │
                 │  experiment, sample generation                                  │
                 └────────┬───────────────────────┬───────────────────────┬────────┘
   USER INTERACTION       │                       │                       │
                 ┌────────▼────────┐     ┌────────▼─────────┐    ┌────────▼────────┐
                 │ ui.c     menus  │     │ script.c command │    │ experiment.c    │
                 │ input.c  input  │────►│ language, batch  │    │ stats.c samples │
                 │ viewer.c display│     └────────┬─────────┘    └────────┬────────┘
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
| `main.c` | `ui`, `script`, `session`, `experiment`, `samples`, `memcheck`, `util` |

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

The program never leaks (verified by `build.bat memcheck`, see `docs/MEMORY_CHECK.md`) because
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
     would be reported and the result freed. Otherwise `op_format` turns the `Op` back into the text `"median 3"`; `stack_push` stores the
     old `current` **and a copy of the pipeline** on the undo stack; `sl_push` appends
     `"median 3"` to the pipeline; `current = result`; the redo stack is cleared; the log gets
     `"median 3"`; `dirty = 1`.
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
redo stack with the same label, then sets `current = e->image` and copies `e->pipeline` back into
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
| `transform_reduce` | average of each d×d block, rounded `(sum + d²/2) / d²`; incomplete edge blocks discarded → ⌊w/d⌋×⌊h/d⌋ | O(N) |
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
| Discard incomplete blocks in `reduce` | reject non-divisible divisors | every divisor up to the image size works; the lost border (< d pixels) is documented |
| Every operation returns a new image | modify in place | a failed operation cannot damage the current image; undo becomes a pointer swap; in-place filtering would read already filtered values |
| One operation table (`ops.c`) | separate code for menu and scripts | the history is guaranteed to be replayable, and adding an operation means one table row + one `case` |
| Undo entries store the pipeline | recompute the pipeline on undo | simple and always correct, also for reset and redo |
| Fixed undo depth (32) | unlimited | bounded memory: at most 32 + 32 + 2 images per session |
| Own random generator | `rand()` | `rand()` differs between compilers, so seeds would not be reproducible |
| Mean filter with separable sums | direct k×k sums | identical exact integer result, faster |
| Median with insertion sort | histogram (Huang) median | simplest correct method for k ≤ 15; speed is reported honestly in the experiment |

## 8. Known limitations

* 16-bit PGM (`maxval > 255`) and colour images are rejected with a message, not supported.
* The median filter is O(k⁴) per pixel: large windows (11×11 and up) on big images are slow.
* The graphical viewer exists only on Windows (the ASCII preview works everywhere).
* In scripts, `#` starts a comment, so file names containing `#` cannot be used there.
* AddressSanitizer is not installed on the development machine; locally, leaks and buffer
  overruns are checked with the debug heap (`build.bat memcheck`). The gcc and clang builds
  (warnings as errors) and the AddressSanitizer/UBSan run happen in the CI workflow on every
  push; see the repository's Actions tab for each commit's result.

## 9. Verification artefacts

| What | Where | How to regenerate |
|---|---|---|
| 105 correctness / robustness / end-to-end tests | `docs/TEST_RESULTS.md` | `build.bat test` |
| Memory: 0 leaks in every program mode | `docs/MEMORY_CHECK.md` | `build.bat memcheck` |
| Test-suite strength: 33 deliberate bugs, all detected | `docs/MUTATION_TESTING.md` | `python tools/mutation_test.py` |
| Graphical viewer shows both images, program exits normally | `docs/images/viewer_original_vs_current.png` | `powershell -File tools\viewer_check.ps1` |
| gcc/clang/MSVC builds without warnings, sanitizers, tests | GitHub *Actions* tab | `.github/workflows/ci.yml` (every push) |
| Line coverage of all tests, per file | run summary of the CI *Line coverage* job | `make coverage` (Linux/MinGW with gcc) |
| Experiment raw data, statistics, charts | `results/` | `imgproc --experiment results`, `python tools/plot_results.py` |
