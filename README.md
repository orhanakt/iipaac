# imgproc — Interactive Image Processing and Analysis Application in C

[![build-and-test](https://github.com/orhanakt/iipaac/actions/workflows/ci.yml/badge.svg)](https://github.com/orhanakt/iipaac/actions/workflows/ci.yml)

CS3005 Term Project 1. A console application that loads grayscale PGM images, applies a
sequence of image-processing operations (with undo/redo), analyses them, and saves the
results. It includes the required noise-removal experiment and an automated test suite.
On Windows the same operations are also available in an optional graphical interface
(`imgproc --gui`). All algorithms are implemented in plain C99/C11 with no external libraries.

---

## 1. Building

### Windows (MSVC, as used for development)
Requires *Visual Studio Build Tools* with the C++ workload. `build.bat` locates `cl.exe`
automatically via `vswhere`.

```powershell
.\build.bat          # builds imgproc.exe and test_runner.exe (/W4 /WX: warnings are errors)
.\build.bat test     # builds and runs all tests, writes docs\TEST_RESULTS.md
.\build.bat clean
```

### Linux / macOS / MinGW (gcc or clang)
```sh
make                 # -std=c99 -Wall -Wextra -Wpedantic -Wshadow
make test
make experiment
```

**Dependencies:** a C compiler and the C standard library (`-lm`). Charts only: Python 3
with matplotlib (`tools/plot_results.py`). On Windows the optional
graphical viewer and graphical interface use `user32`, `gdi32`, `comdlg32` and `comctl32`, which
are part of Windows. Nothing else.

---

## 2. Running

```powershell
.\imgproc.exe                                   # interactive menu
.\imgproc.exe data\scene.pgm                    # menu with an image preloaded
.\imgproc.exe --gui data\scene.pgm              # graphical interface (Windows)
.\imgproc.exe --generate-samples data           # (re)create the sample images
.\imgproc.exe --script scripts\demo_pipeline.txt
.\imgproc.exe --batch scripts\batch_denoise.txt output\batch data\smooth.pgm data\edges.pgm data\texture.pgm
.\imgproc.exe --experiment results              # required experiment + Canny study
.\imgproc.exe --experiment results2 a.pgm b.pgm c.pgm   # experiment on your own images
.\imgproc.exe --canny-study data\scene.pgm results\canny
.\imgproc.exe --ops                             # list every operation / command
```

### Analysis lab and additional experiment

Start `.\imgproc.exe --gui data\scene.pgm` on Windows. **Analysis lab** opens a separate preview.
Closing the window discards the preview. Apply records one undo action and replayable commands.
Mouse wheel zooms the panels together. Drag to pan. Fit resets the viewport.

| View | Controls and interpretation |
|---|---|
| Filters | Treat the current image as the clean reference. Adjust noise and seed. Six filters use one noisy copy. Green marks best scores and fastest time. Click an output or use the selector, then apply or export all six rows to CSV. |
| Canny | Adjust sigma, low and high or choose a preset. The preview shows the five stages and final edge count. Low must be below high. |
| LBP | A is the current image. Open another PGM as B, rotate A into B, or use the original. Choose Basic, rotation invariant or uniform. Hover inside A to inspect the 3×3 neighbourhood and code. L1 and chi-square measure descriptor differences. |
| Compare | Original on the left and current on the right. Drag the divider or use its slider, right-drag to pan. Hover for pixel values. Difference heatmap uses dark blue through red to yellow. Matching dimensions are required. |

| Pixel | Click any point for its replicated 3×3 neighbourhood, mean, sorted median, Gaussian weights, Sobel components and Canny decision. The sigma slider also changes Canny smoothing. |
| Region | Drag with the left mouse button to measure a rectangle. Right drag pans. The histogram and Sobel edge density use the current crop. Quality metrics compare the same rectangle in the original when sizes match. |
| Tracking | Set thresholds in Canny. Next step follows one more layer of weak neighbours. Play, Pause and Reset control the demonstration. Red marks strong edges, yellow pending pixels and green connected weak pixels. |
| Trials | Pick Current (including your own PGM), Smooth, Edges or Texture. Choose the seed, density, filter, size and metric. The 18 results share one noisy input per density. Use the full experiment for repeated timing measurements. |

The last four views only inspect the image. Close returns to the editor without changing its history.

![Seeded trials across densities](docs/images/lab_trials.png)

![Shared noise and six outputs](docs/images/lab_filters.png)

**Edit a pipeline.** Select a numbered operation on the right. Replace uses the form values. Delete,
Up, Down and On/off rebuild the sequence from the original. Apply appends a new step. A failure
leaves the current image and both stacks intact. Export history saves the effective script. Disabled
lines appear as comments and stay inactive on replay. A saved, unchanged image includes its save command,
so check the target before replaying. If the source has changed or disappeared at export,
keep the generated .sourceN.pgm beside the script and replay from the same working directory.
For an unchanged source, keep the original input file available. Quote file names containing `#`.

**Console equivalents.** Use menu 6 for the two new medians or menu 16 for the commands below.
The photo study is additional to the required experiment, which remains unchanged.

```powershell
.\imgproc.exe --script scripts\lab_demo.txt
.\imgproc.exe --photo-study build\photo-replay
```

The second command reads three bundled photographs and writes a plan, 900 measurements and 27 speed
trials. See [the supplementary analysis](results/photos/README.md) and [image credits](data/photos/README.md).
Use an empty destination for a new run to keep the recorded CSV files.

### Interactive menu
```
   1. Load image               2. Save current image
   3. Info, statistics & histogram
   4. Geometric transforms >   5. Intensity & histogram >
   6. Spatial filters >        7. Edge detection >
   8. Texture (LBP) >          9. Noise & quality metrics >
  10. Undo                    11. Redo
  12. Restore original        13. Operation history (show/export)
  14. Compare with original   15. View image (ASCII / window)
  16. Command prompt / run script
  17. Experiments >           18. Generate sample images
  19. Batch processing        20. Help (all operations)
   0. Exit
```
The header always shows the file, size, maxval, number of applied operations,
undo/redo depth and whether there are unsaved changes.

Example session:
```
Choice: 1   ->  data/edges.pgm         (load)
Choice: 6   ->  3 (median), K = 3       OK: median 3  (256x256 -> 256x256, 2.1 ms)
Choice: 5   ->  3 (contrast stretch)    OK: contrast
Choice: 7   ->  1 (Sobel), 2 (binary), threshold 40
Choice: 10                              Undone: sobel 40
Choice: 13  ->  export history.txt      (replayable script)
Choice: 2   ->  result.pgm, P2
Choice: 0
```

### Graphical interface (Windows, optional)

```powershell
.\imgproc.exe --gui                  # empty window: File > Open (Ctrl+O)
.\imgproc.exe --gui data\scene.pgm   # with an image loaded
```

![imgproc graphical interface](docs/images/gui_main_window.png)

* **Left:** choose a category and an operation. The parameter boxes are labelled from the
  operation's usage text and filled with example values. **Apply** (or Enter, or a double click)
  runs the operation.
* **Centre:** original and current result side by side (scaled to fit, zoom shown), and below
  them the histogram (bars: current result, orange line: original; bar height ∝ √count, so a
  single dominant bin cannot hide the rest).
* **Right:** the replayable pipeline (`1. median filter, 3x3 [median 3]` …) and the full session
  log.
* **Bottom:** the result of the last action (green: OK, red: failed, image unchanged) and a status
  bar with both sizes, min/max/mean/std.dev/median/entropy, undo/redo depth and the unsaved flag
  (also a `*` in the title).
* **Toolbar and menu:** Open, Save as (P2, P5 or BMP export), Undo (Ctrl+Z), Redo (Ctrl+Y),
  Restore original, Export history.

The GUI is only a shell: it contains no image processing. The parameter boxes go through the same
parser as script lines (`op_parse_tokens`), and every button calls the same session functions as
the menu (`session_apply`, `session_undo`, `session_redo`, `session_reset`, `session_load`,
`session_save`, `history_export`). The menu's rules are kept: unsaved changes trigger
*save / discard / cancel* before opening another image or closing, an existing file is replaced
only after asking, and a failed operation leaves the image unchanged. On Linux and macOS `--gui`
prints an error and the console menu is the interface. Design: `docs/DESIGN.md` §10.

### Command prompt / scripts
Menu option 16 and script files use the same command language: one command per line,
`#` starts a comment.

| Session commands | |
|---|---|
| `load PATH` · `save PATH [p2\|p5]` · `export_bmp PATH` · `mkdir DIR` | file handling |
| `undo` · `redo` · `reset` | history control |
| `step N edit OP [ARGS]` · `step N up` · `step N down` · `step N delete` · `step N toggle` | edit 1-based pipeline steps |
| `info` · `view [COLS]` · `histogram [CSV]` · `history [PATH]` | inspection / export |
| `compare REF.pgm` · `diff PATH [AMP]` | MSE / PSNR / SSIM, difference image |
| `lbp_hist CSV [MODE]` · `lbp_compare PATH [MODE] [l1\|chi2\|inter]` | texture |
| `canny_stages SIGMA LOW HIGH PREFIX` | save all Canny intermediate images |

| Operations | Syntax |
|---|---|
| geometry | `enlarge F` · `reduce D [discard\|reject]` · `resize W H` · `rotate 90\|180\|270` · `rotate_any DEG [EXPAND] [FILL]` · `flip h\|v` · `crop X Y W H` |
| intensity | `negative` · `brightness OFF` · `contrast [LOW% HIGH%]` · `gamma G` · `threshold T` · `otsu` · `adaptive K C` · `equalize` · `normalize` |
| filters | `mean K` · `gaussian K SIGMA` · `median K` · `median_fast K` · `amedian MAX_K` · `erode K` · `dilate K` · `unsharp K SIGMA AMOUNT` |
| edges | `sobel [T]` · `prewitt [T]` · `canny SIGMA LOW HIGH` |
| texture | `lbp [basic\|ri\|uniform]` |
| noise | `saltpepper DENSITY SEED` · `gnoise SIGMA SEED` |

In batch mode `$NAME`, `$IN` and `$OUT` are replaced by the input base name, the input
path and the output directory.

---

## 3. Design decisions (documented as required by the specification)

| Topic | Decision |
|---|---|
| **Image structure** | `Image { width, height, maxval, unsigned char *pixels }`, row-major, one `malloc`'d block (`src/image.h`). |
| **Size limits / overflow** | width, height ≤ 65535 and width·height ≤ 10⁸ are checked *before* allocation (`image_size_ok`); all products are computed in `size_t`/`unsigned long long`. |
| **maxval < 255** | The declared range is **preserved**: every operation clamps to `[0, maxval]`. Histograms always have 256 bins over 0–255; value `v` goes to bin `round(v·255/maxval)`. The `normalize` operation rescales to 0–255 explicitly. |
| **Reduction** | Block averaging with rounding. Both options of the specification are available: by default **incomplete edge blocks are discarded** (`reduce D`, result ⌊w/d⌋ × ⌊h/d⌋); `reduce D reject` instead **rejects** a divisor that does not divide both width and height, with an error message and the image unchanged. In both cases `d` larger than the width or height is rejected. |
| **Boundary policy** | **Replication** (clamp to the nearest border pixel) for every neighbourhood operation: mean, Gaussian, median, erosion/dilation, adaptive threshold, Sobel/Prewitt/Canny gradients. Works for images smaller than the window (even 1×1). |
| **No in-place filtering** | Every filter reads from the unchanged source and writes a newly allocated image (the mean filter's separable pass uses its own buffer). Test T42 verifies this. |
| **Intensity formulas** | negative `M−v`; brightness `clamp(v+o)`; contrast `(v−min)·M/(max−min)`, unchanged if `max = min`; threshold `v ≥ T → M`; equalization `round((cdf(v)−cdf_min)/(N−cdf_min)·M)`, unchanged if `N = cdf_min`. No division by zero is possible. |
| **Gaussian** | kernel `exp(−(i²+j²)/2σ²)` normalised to sum 1 (separable implementation, shown in the menu). |
| **Gradient scaling** | Input is mapped to 0–255. Sobel responses are divided by 4, Prewitt by 3, so magnitude = gray-level change per pixel (a 0→255 step gives 255). Thresholds for Sobel, Prewitt **and Canny** use this unit. Gradients are kept in `double`. |
| **Canny** | Gaussian smoothing (kernel 2⌈3σ⌉+1) → Sobel magnitude/direction → non-maximum suppression (4 directions) → double threshold (`low < high` enforced) → hysteresis by flood fill from strong pixels through 8-connected weak pixels, which follows chains of any length (test T53). |
| **LBP** | Neighbours visited clockwise from the top-left; top-left = bit 7 (MSB) … left = bit 0; bit = 1 if neighbour ≥ centre. Border pixels are 0 in the LBP image and **excluded** from the normalised 256-bin histogram. Distances: L1 (sum of absolute differences, 0–2), χ², 1 − intersection. A small distance means similar texture descriptors only, not the same object. |
| **Noise** | Own PRNG (splitmix64 + xorshift64*), so seeds reproduce across compilers. Exactly `round(density·N)` distinct pixels are chosen (partial Fisher–Yates), half pepper (0) and half salt (maxval). The clean image is never modified. |
| **Parameter units** | `contrast 2% 98%` equals `contrast 2 98`. `saltpepper 5% 20261128` uses density 0.05. Seed range is 0 to 2147483647. |
| **Mixed ranges** | For different maxval values, comparison and difference use rounded 0–255 samples. Equal ranges retain native units. |
| **PSNR** | `10·log10(M²/MSE)`; when MSE = 0 it is reported as `inf (perfect reconstruction)`. |
| **Failure safety** | Operations always produce a new image; the current image is replaced only on success. A failed load keeps the previous image. Unsaved changes trigger save / discard / cancel before loading or exiting. Menu dialogs ask before overwriting an existing file. |
| **Pixel data must match the header** | A P2 file with fewer *or more* values than width × height is rejected (trailing whitespace and comments are fine). In P5, bytes after the image are ignored, because Netpbm allows several images in one file. |
| **History** | Each undo entry stores the image **and** the pipeline, so undo, redo and reset (itself undoable) keep the history exact. The exported history is a runnable script (pipeline as commands, full log as comments); test T70 replays it and gets the identical image. A `save` line is exported only if the current image is the one that was saved. |

---

## 4. Source layout

User interaction, core processing and file handling live in separate modules:

| File | Responsibility |
|---|---|
| `src/main.c` | command-line options, starts the right mode |
| `src/ui.c/.h` | interactive menus (**user interaction**) |
| `src/gui.c/.h` | optional graphical interface (Windows, Win32 API): a shell around the session and the operation table; its form helpers are portable and tested |
| `src/input.c/.h` | validated console input: numbers in range, y/n, end of input |
| `src/image_io.c/.h` | PGM P2/P5 load/save, BMP export, histogram CSV (**file handling**) |
| `src/image.c/.h` | `Image` structure, allocation, copy, clamping |
| `src/transform.c/.h` | enlarge, reduce, bilinear resize, rotate, arbitrary rotation, flip, crop |
| `src/intensity.c/.h` | point operations, statistics, histograms, equalization, Otsu, adaptive |
| `src/filter.c/.h` | mean, Gaussian, median, erosion/dilation, unsharp mask |
| `src/lab.c/.h` | filter comparison, Canny and LBP previews, CSV, photographic study and speed tests |
| `src/lab_window.c/.h` | Windows controls, zoom, pixel inspection and comparison display |
| `src/edge.c/.h` | Sobel, Prewitt, complete Canny pipeline |
| `src/lbp.c/.h` | basic, rotation-invariant and uniform LBP, histograms, distances |
| `src/noise.c/.h` | reproducible PRNG, salt-and-pepper and Gaussian noise |
| `src/metrics.c/.h` | MSE, MAE, PSNR, SSIM, high-resolution timer |
| `src/ops.c/.h` | table of all operations: parse ↔ format ↔ apply, plus the expected result size for the run-time check (shared by menu, scripts, history) |
| `src/session.c/.h` | original/current image, 32-level undo/redo, unsaved flag |
| `src/history.c/.h` | effective pipeline + chronological log, export as script |
| `src/script.c/.h` | command interpreter, script runner, batch processing |
| `src/experiment.c/.h` | required experiment and Canny study |
| `src/stats.c/.h` | mean, standard deviation, Student-t confidence interval, hypothesis verdict |
| `src/samples.c/.h` | deterministic sample-image generator |
| `src/viewer.c/.h` | all screen output of results: ASCII preview, histogram chart, history listing, operation list, Win32 side-by-side image window, image drawing shared with the GUI |
| `src/memcheck.c/.h` | leak / heap-corruption report for `build.bat memcheck` builds |
| `tests/test_main.c` | 140 automated tests (incl. fuzz and end-to-end menu tests); `tests/data/` holds the test PGM files |
| `tools/gui_check.ps1` | drives the graphical interface automatically (see §5) |

---

## 5. Testing

`.\build.bat test` (or `make test`) runs **140 tests**: normal, boundary and invalid-input
cases. They cover every example the specification requires:

| Required test | Test IDs |
|---|---|
| missing file, invalid identifier | T01–T04 |
| comment lines, irregular whitespace | T05 |
| invalid dimensions, out-of-range pixels | T06–T11, T14–T15 |
| missing / malformed pixel data | T12–T13, T16, T20 |
| constant-intensity image | T35, T45, T49 |
| image smaller than the neighbourhood | T46, T59 |
| invalid crop coordinates | T29, T68 |
| four 90° rotations | T21 |
| negative twice | T32 |
| save and reload unchanged | T17–T19 |
| hand-calculated filtering | T40, T41 (+ T42 in-place check) |
| hand-calculated LBP | T54–T56 |
| weak-edge chain in Canny hysteresis | T53 |

`docs/TEST_RESULTS.md` is generated by the test program and lists input, expected result,
actual result and PASS/FAIL for every test.

**Robustness tests (T72–T77)**

| Test | What it shows |
|---|---|
| T72 | P2 files saved on Windows (CRLF line endings) load correctly |
| T73 | 3000 corrupted or random files (mutated P2/P5, random bytes): the loader never crashes; every file yields either a valid image or an error message |
| T74 | 4000 random commands with mostly invalid parameters, mixed with undo/redo/reset: the image is always valid and replaying the recorded history always reproduces it |
| T75 | the **completion standard** through the real menu: the program is started with piped input, loads an unseen P5 image, applies median → contrast → Sobel → threshold, undoes, tries an invalid crop, saves and exits; the saved file equals the result computed directly with the library |
| T76 | the history exported from that menu session replays to the same image |
| T77 | input that ends in the middle of a dialog (EOF) makes the program exit cleanly |
| T78–T82 | added after mutation testing: crop exactly at the border, LBP ties, redo cleared by a new operation, hand-calculated equalization, negative with maxval 15 |
| T83 | typing `load` or running a script that loads an image in the command prompt (menu 16) also asks save / discard / cancel first |
| T88–T95 | review fixes: nested output folders, extra P2 values rejected, overwrite question, statistics after loading, readable history, histogram CSV export, hand-checked statistics for the hypothesis tests |
| T96–T105 | the extras beyond the specification, each hand-calculated: gamma, normalisation, erosion/dilation, unsharp masking, Gaussian noise, SSIM, BMP layout, LBP distances and uniform LBP, difference image, percentile stretch, 45° rotation canvas |
| T84–T87 | optional extensions and run-time checks: hand-calculated bilinear resize, hand-calculated adaptive threshold (incl. the tie case), the run-time size check for every operation, batch processing of two images and a missing one through the real program |
| T106–T107 | `reduce D reject`: hand example (same result as discard when divisible), non-divisible width or height rejected, parsing and canonical form, a failed reject leaves image, pipeline and undo stack unchanged |
| T108–T109 | the GUI's operation form: every operation gets one box per parameter and its example values apply; the boxes give exactly the operation a script line gives (empty optional boxes, a gap, a missing parameter, a non-number) |
| T110–T114 | history precision, mixed ranges, seed validation, percentages and tiny sigma |
| T115–T127 | median algorithms, CSV and comparison, pipeline changes and rollback, stage previews |
| T128–T129 | malformed PGM input and replay after overwriting the source |
| T130–T136 | pixel arithmetic, region selection, tracking and seeded comparisons |
| T137–T138 | duplicate image names and perfect reconstructions |
| T139–T140 | allocation failures during Canny, history updates and loading |

### Mutation testing (how good are the tests?)

`python tools/mutation_test.py` inserts 39 realistic bugs one at a time (off-by-one bounds, `>`
instead of `>=`, a forgotten line, a missing normalisation, …), rebuilds and runs the tests. The
first run found four bugs that no test detected; tests T78–T82 were written for them, and the
current result is **39 of 39 bugs detected**, including a user-interface bug that only the
end-to-end menu test T83 can see and three window bugs in the GUI (no question before closing
with unsaved changes, Undo calling redo, overwriting without asking) that only
`tools/gui_check.ps1` can see; the tool runs that check for every mutant in `src/gui.c`
(`docs/MUTATION_TESTING.md`).

### Memory check

The specification requires that all dynamically allocated memory is released. This is
verified, not only claimed:

```powershell
.\build.bat memcheck
```

builds debug versions with the MSVC debug heap (`src/memcheck.c`) and runs every program mode:
all tests, a script, a script that stops with an error, batch mode with a missing input, the
full experiment, sample generation, the menu sessions, and the graphical interface (driven by
`tools/gui_check.ps1`). At exit each run reports leaked
blocks and checks the guard bytes around every block for buffer overruns. The result table is
written to `docs/MEMORY_CHECK.md`; all scenarios report **0 leaked blocks, heap intact**.

The checker itself was validated with a deliberately broken program: a `malloc` without
`free` is reported as `FAIL - 1 block(s), 100 bytes never freed`, and a write 4 bytes past the
end of a buffer as `FAIL - heap corruption detected`.

`build.bat asan` builds with AddressSanitizer (also detects out-of-bounds reads and
use-after-free). It needs the optional Visual Studio component "C++ AddressSanitizer";
on Linux/macOS use `make asan`.

### Graphical viewer check (Windows)

```powershell
powershell -ExecutionPolicy Bypass -File tools\viewer_check.ps1
```

starts `imgproc.exe` through its menu, opens the original-vs-current window, captures it to
`docs/images/viewer_original_vs_current.png`, closes it and checks that the window really shows
image content and that the program then exits normally.

### Graphical interface check (Windows)

```powershell
powershell -ExecutionPolicy Bypass -File tools\gui_check.ps1
```

starts `imgproc --gui data/scene.pgm` and operates the window the way a user would, by sending the
controls the same messages a click sends (the controls are found by their IDs from `src/gui.c`):

1. median 3 → contrast → Sobel → threshold 60 through the form, then Undo;
2. `crop 500 0 10 10` and `reduce 3 reject` must fail and leave image, pipeline and statistics
   unchanged; an empty required box is reported;
3. Restore original, then Undo (the reset is undoable);
4. screenshot `docs/images/gui_main_window.png`, which must show image content;
5. closing must ask about the unsaved changes (Cancel keeps the window);
6. Save through the real Save dialog; the file must be **byte-identical** to the same pipeline
   run with `imgproc --script`; saving again to the same file must ask before overwriting;
7. closing now needs no question, and the program must exit with code 0.

`build.bat memcheck` runs the same check against the debug-heap build (scenario `gui`).

### Continuous integration

`.github/workflows/ci.yml` runs on GitHub for every push: a gcc and a clang build with all
warnings treated as errors (`-Wall -Wextra -Wpedantic -Wshadow -Werror`), all tests,
one experiment run and an AddressSanitizer + UndefinedBehaviorSanitizer run on Linux, and the
MSVC `/W4 /WX` build, all tests and the debug-heap memory check (including the GUI check) on
Windows, the Win32 GUI code cross-compiled with MinGW gcc (warnings as errors), and a line-coverage
measurement (`make coverage`, gcov) whose per-file table appears in the run summary. The result of each
commit is shown in the repository's *Actions* tab and by the badge at the top of this file.

---

## 6. Experiment

Run **.\imgproc.exe --verify-experiment** from the project root to check the supplied default experiment without writing files.
An optional directory argument selects a different run of the default configuration.
The verifier regenerates noise twice per seed and compares the six-decimal quality fields, the 66 representative
PGM images and four Canny outputs. It checks timing row identities and valid timing values. Exact clock readings vary.
It also checks the presence of the plan and summary files. A mismatch returns a nonzero exit code.

Use a fresh directory when collecting new measurements. The command below replaces the measurements under results.

```powershell
.\imgproc.exe --experiment results      # measurements (about 6 s)
python tools\plot_results.py            # charts -> results\plots
```

**Design**

* Clean images: `data/smooth.pgm` (smooth regions), `data/edges.pgm` (sharp boundaries,
  thin bars), `data/texture.pgm` (fine texture). All are generated deterministically.
  `--experiment OUTDIR a.pgm b.pgm ...` runs the same experiment on your own images.
  Custom IDs start with the input position (001, 002, ...). The configuration maps IDs to paths.
* A perfect reconstruction is recorded as inf. New summaries list perfect_count, average finite PSNR values
  and use only pairs with both values finite. All-perfect groups show inf with no standard deviation.
  The supplied original experiment has no perfect rows. Its original raw data and timing records are retained.
* Noise densities 5%, 10%, 20%. For every image and density the measurement is repeated with
  **10 independent noise seeds** (seed = base + 1000·image + 100·density + s, recorded). Each
  noisy image is filtered by every configuration, so comparisons are **paired**.
* Filters: mean and median, 3×3 and 5×5, plus a Gaussian (σ = 1) as an extension.
* Measurements: MSE, PSNR, SSIM, MAE, **edge-region MSE** and flat-region MSE (detail
  preservation: error on the pixels that are edges in the clean image), and time
  (3 timing runs per measurement).
* Hypotheses H1–H3 are written to `experiment_config.txt` before the run and tested with
  paired differences and 95% confidence intervals (Student t). A hypothesis counts as
  *supported* only when the whole interval lies on the predicted side of zero.

**Outputs** (in `results/`)

| File | Content |
|---|---|
| `experiment_config.txt` | question, hypotheses, variables, seeds, settings |
| `experiment_results.csv` | raw data: one row per (image, density, seed, filter, size) |
| `experiment_timings_raw.csv` | every individual timing run |
| `experiment_summary.csv` / `.md` | mean ± sd per image and over all images |
| `experiment_hypotheses.csv` | paired differences, 95% CI, verdict for H1–H3 |
| `images/` | clean, noisy and filtered images (PGM + BMP, seed index 0) |
| `canny/` | Canny with four settings on `data/scene.pgm`, plus intermediate stages |
| `plots/` | report figures from `tools/plot_results.py` (see below) |

**Charts** (`tools/plot_results.py`, needs Python 3 with matplotlib; the specification allows
external tools for charts, while all processing and measuring is done in C):
`1_psnr_vs_density`, `2_edge_mse_vs_density`, `3_tradeoff` (noise left vs. detail lost),
`4_time`, `5_hypotheses` (confidence-interval plot), `6_visual_comparison`,
`7_canny_thresholds`.

**Results of the current run** (`results/experiment_summary.md`): H1 (median beats mean) is
supported at every density and size. H2 is supported: 3×3 median is better at 5%, 5×5
median at 20%, with no clear difference at 10%. H3 (5×5 median loses more detail) is
supported at every density. Best configuration: median 3×3 at 5%, median 5×5 at 10% and 20%.

---

## 7. Optional extensions implemented

| Extension (from the specification) | Where | Verified by |
|---|---|---|
| Binary PGM (P5) load and save | `image_io.c`, `save PATH p5` | T18, T20, T73 (fuzzing), T75 (menu loads a P5 file) |
| Bilinear interpolation | `resize W H`, `rotate_any` | T31, T84 (hand-calculated) |
| Adaptive thresholding | `adaptive K C` (plus Otsu automatic threshold) | T85 (hand-calculated), T39 (Otsu) |
| Batch processing from an operation script | `--script`, `--batch`, menu 16/19 | T70, T76 (scripts), T87 (batch through the real program) |
| Graphical viewer | ASCII preview everywhere; Win32 window with original/current side by side | `tools/viewer_check.ps1` (screenshot in `docs/images/`) |
| Graphical interface (§1: "a graphical interface is optional") | `imgproc --gui`, `src/gui.c` | `tools/gui_check.ps1`, T108–T109, memcheck scenario `gui`, mutants M36–M39 |
| Rotation-invariant LBP | `lbp ri`, plus uniform (riu2) LBP and χ²/intersection distances | T56, T58 |

Additional extras: multi-level undo **and redo**, undoable reset, replayable history,
arbitrary-angle rotation, gamma correction, normalisation, erosion/dilation, unsharp masking,
Gaussian noise, SSIM/MAE metrics, difference images, BMP export, Canny stage export,
statistics (median, entropy), ASCII histogram, sample-image generator.

---

## 8. Design document and demonstration practice

* `docs/DESIGN.md` — module map, data structures, memory ownership rules, step-by-step traces
  of a menu action, a script line, undo and loading, every algorithm, and the graphical
  interface (§10).
* `docs/LIVE_TASK_PRACTICE.md` — explain/trace questions with answers, eight small modification
  tasks and a bug-hunting exercise for the individual demonstration.

---

## 9. Report, contributions and submission

Group: **Orhan Aktürk** (240201009) and **Havana Sinem Mülayim** (230201023).

| Deliverable | File |
|---|---|
| Technical report | `CS3005_Project1_Report.pdf` (source: `report/CS3005_Project1_Report.html`) |
| Test document | `CS3005_Project1_Test_Document.pdf` (from `docs/TEST_RESULTS.md`, `docs/MEMORY_CHECK.md`, `docs/MUTATION_TESTING.md`) |
| Contribution table and AI-use statement | `CS3005_Project1_Contributions_and_AI_Use.pdf` (from `docs/CONTRIBUTIONS.md`, `docs/AI_USE_STATEMENT.md`) |
| Demonstration video | submitted separately (video link) |

To regenerate the documents from a repository checkout, run `python tools/make_submission.py`
with Microsoft Edge or Chrome installed. This refreshes the report PDF and the
submission folder `submission/CS3005_Project1_240201009_230201023/`.

After committing the reviewed report and sources, run `python tools/make_submission.py --final`.
This keeps the exact report PDF from Git and writes a separate verified `_Final.zip` under
`submission/`. The revision and history are in `docs/COMMIT_HISTORY.txt` inside the ZIP.
The C build and tests run directly from the extracted folder without Git or Python.
