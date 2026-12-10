# Submission checklist (CS3005 common deliverables)

| # | Deliverable | Status / location |
|---|---|---|
| 1 | All C source and header files | `src/`, `tests/test_main.c` |
| 2 | README (compile, run, dependencies, examples) | `README.md` |
| 3 | Sample input files and test data | `data/` (run `imgproc --generate-samples data`), `tests/data/` |
| 4 | Test document (input, expected, actual, pass/fail) | `docs/TEST_RESULTS.md` (`build.bat test`), `docs/MEMORY_CHECK.md` (`build.bat memcheck`), `docs/MUTATION_TESTING.md` (`python tools/mutation_test.py`), GUI check output (`tools/gui_check.ps1`) |
| 5 | Experiment configurations and raw results | `results/experiment_config.txt`, `results/*.csv`, `results/canny/`, charts in `results/plots/` |
| 6 | Technical report (10–15 pages) | **to write**: see outline below |
| 7 | Contribution table and AI-use statement | **to fill in**: templates below |
| 8 | Demonstration video (15–20 min) | **to record**: suggested script below |

Also required: a version-control repository showing development over time
(`git init`, then commit module by module with tests).

---

## Contribution table (template)

| Task or module | Main contributor | Reviewer | Evidence (source file, commit, tests) |
|---|---|---|---|
| Image structure, PGM loading/saving | Student A | Student B | `image.c`, `image_io.c`, tests T01–T20 |
| Geometric transformations | Student A | Student B | `transform.c`, tests T21–T31 |
| Intensity operations, histogram | Student A | Student B | `intensity.c`, tests T32–T39 |
| Session, undo/redo, history | Student A | Student B | `session.c`, `history.c`, tests T65–T71 |
| Spatial filters | Student B | Student A | `filter.c`, tests T40–T47 |
| Edge detection (Sobel/Prewitt/Canny) | Student B | Student A | `edge.c`, tests T48–T53 |
| LBP and texture comparison | Student B | Student A | `lbp.c`, tests T54–T59 |
| Noise, quality metrics | Student B | Student A | `noise.c`, `metrics.c`, tests T60–T64 |
| User interface, scripts, batch | both | both | `ui.c`, `script.c`, `ops.c` |
| Graphical interface (optional) | both | both | `gui.c`, `tools/gui_check.ps1`, tests T108–T109 |
| Experiment and report | both | both | `experiment.c`, `results/` |

## AI-use statement (template)

> Tools used: …
> Main purposes: generating initial module code, explaining algorithms (Canny hysteresis,
> LBP), writing tests, improving documentation.
> Verification: every function was compiled with warnings as errors; we checked the
> hand-calculated examples (3×3 mean/median filter, LBP code 180) on paper and compared them
> with tests T40, T41, T54; we checked the Canny hysteresis with a constructed weak-edge chain
> (T53); we inspected the generated images visually; corrections we made: …

## Report outline (suggested)

1. Introduction and requirements
2. Architecture (module diagram: ui / gui / script → ops/session → processing modules → image_io;
   the GUI as a shell around the same session, `docs/DESIGN.md` §10)
3. Data structures (`Image`, `Session`/`UndoEntry`, `History`, `Op`)
4. Algorithms: transformations, intensity operations, filters, Sobel/Prewitt/Canny, LBP
   (use the design-decision table in the README)
5. Testing (summary of `docs/TEST_RESULTS.md`)
6. Experiment: question, hypotheses H1-H3 and variables (`results/experiment_config.txt`),
   method (10 seeds, paired comparisons), results table with mean ± sd
   (`results/experiment_summary.md`), charts `results/plots/1_psnr_vs_density.png`,
   `2_edge_mse_vs_density.png`, `3_tradeoff.png`, `4_time.png`, representative images
   `6_visual_comparison.png`, discussion of the noise-removal vs. detail-preservation tradeoff
   (edge MSE, the thin bars in the edges image, the texture image under median 5x5), and
   whether each hypothesis is supported (`5_hypotheses.png`, `experiment_hypotheses.csv`)
7. Canny threshold comparison (`results/plots/7_canny_thresholds.png`, `results/canny/`)
8. Limitations and future work
9. Individual contributions, AI use

## Demonstration video (suggested flow)

1. Build with `build.bat test` (show 109/109 passing) and `build.bat memcheck` (0 leaks, GUI included).
2. Load an unfamiliar valid image, show statistics and histogram, export the CSV.
3. Apply median 3×3 → contrast → Sobel → threshold; undo; redo; restore original.
4. Show a failed operation (invalid crop) leaving the image unchanged.
5. Canny with intermediate stages; LBP image and texture comparison.
6. Export the history and replay it with `--script`.
6a. Repeat steps 3–4 in the GUI (`imgproc --gui`): pipeline list, histogram, status bar, a failed
    operation in red, Undo/Redo, closing with unsaved changes.
7. Run `--experiment` and walk through the results table and images.
8. Each student explains one module and traces one function.
