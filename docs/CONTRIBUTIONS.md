# Contribution table

CS3005 Term Project 1 — Interactive Image Processing and Analysis Application in C

| Student | Student ID |
|---|---|
| Orhan Aktürk | 240201009 |
| Havana Sinem Mülayim | 230201023 |

We divided the main responsibility by module, following the division suggested in the
specification. Each module was reviewed by the other student, and we did integration,
testing, the experiment, the report and the demonstration together. Both of us know the
complete program: `docs/DESIGN.md` explains every module and `docs/LIVE_TASK_PRACTICE.md`
contains the explain, trace and modify exercises we used to prepare for the demonstration.
Development was recorded in the Git repository https://github.com/orhanakt/iipaac.

| Task or module | Main contributor | Reviewer | Evidence (source files, tests, results) |
|---|---|---|---|
| Image structure, PGM P2/P5 loading and saving, BMP/CSV export | Orhan Aktürk | Havana Sinem Mülayim | `src/image.c`, `src/image_io.c`; tests T01–T20, T72–T73, T88–T89, T93, T102 |
| Geometric transformations (enlarge, reduce, rotate, flip, crop, bilinear resize, arbitrary rotation) | Orhan Aktürk | Havana Sinem Mülayim | `src/transform.c`; T21–T31, T78, T84, T105–T107 |
| Intensity operations, histogram, statistics (incl. Otsu and adaptive threshold) | Orhan Aktürk | Havana Sinem Mülayim | `src/intensity.c`; T32–T39, T81–T82, T85, T96–T97, T104 |
| Session, undo/redo, history export | Orhan Aktürk | Havana Sinem Mülayim | `src/session.c`, `src/history.c`; T65–T71, T80, T92 |
| Console menu and validated input | Orhan Aktürk | Havana Sinem Mülayim | `src/ui.c`, `src/input.c`; T75–T77, T83, T90–T91 |
| Optional graphical interface and viewer | Orhan Aktürk | Havana Sinem Mülayim | `src/gui.c`, `src/viewer.c`, `tools/gui_check.ps1`, `tools/viewer_check.ps1`; T108–T109 |
| Spatial filters (mean, Gaussian, median, erosion/dilation, unsharp) | Havana Sinem Mülayim | Orhan Aktürk | `src/filter.c`; T40–T47, T98–T99 |
| Edge detection (Sobel, Prewitt, Canny) | Havana Sinem Mülayim | Orhan Aktürk | `src/edge.c`; T48–T53; `results/canny/` |
| LBP and texture comparison | Havana Sinem Mülayim | Orhan Aktürk | `src/lbp.c`; T54–T59, T79, T103 |
| Noise generation and quality metrics | Havana Sinem Mülayim | Orhan Aktürk | `src/noise.c`, `src/metrics.c`; T60–T64, T100–T101 |
| Experiment design, statistics and charts | Havana Sinem Mülayim | Orhan Aktürk | `src/experiment.c`, `src/stats.c`, `tools/plot_results.py`; T94–T95; `results/` |
| Operation table, scripts, batch processing, sample images | Both | Both | `src/ops.c`, `src/script.c`, `src/samples.c`; T70, T74, T86–T87 |
| Test runner, memory check, mutation testing, CI | Both | Both | `tests/test_main.c`, `src/memcheck.c`, `tools/mutation_test.py`, `.github/workflows/ci.yml` |
| Report, README, design document, demonstration video | Both | Both | `CS3005_Project1_Report.pdf`, `README.md`, `docs/` |

The same table is Section 10 of the technical report (`CS3005_Project1_Report.pdf`).
