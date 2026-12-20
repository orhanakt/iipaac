# Contribution table

CS3005 Term Project 1 — Interactive Image Processing and Analysis Application in C

| Student | Student ID |
|---|---|
| Orhan Aktürk | 240201009 |
| Havana Sinem Mülayim | 230201023 |

This table records the team's division of work by module. The Git author field
identifies the account that committed each change. The work is recorded under
`orhanakt`. Commit IDs locate the code and tests for each area. The packaged
`docs/COMMIT_HISTORY.txt` lists the revision and its history.

| Task or module | Main contributor | Reviewer | Commits | Evidence (source files, tests, results) |
|---|---|---|---|---|
| Image structure, PGM P2/P5 loading and saving, BMP/CSV export | Orhan Aktürk | Havana Sinem Mülayim | `ffae0d3`, `16ee9f8` | `src/image.c`, `src/image_io.c`; tests T01–T20, T72–T73, T88–T89, T93, T102 |
| Geometric transformations (enlarge, reduce, rotate, flip, crop, bilinear resize, arbitrary rotation) | Orhan Aktürk | Havana Sinem Mülayim | `ffae0d3`, `6a17890` | `src/transform.c`; T21–T31, T78, T84, T105–T107 |
| Intensity operations, histogram, statistics (incl. Otsu and adaptive threshold) | Orhan Aktürk | Havana Sinem Mülayim | `ffae0d3`, `82995e4` | `src/intensity.c`; T32–T39, T81–T82, T85, T96–T97, T104 |
| Session, undo/redo, history export | Orhan Aktürk | Havana Sinem Mülayim | `ffae0d3`, `700f8cc`, `16ee9f8` | `src/session.c`, `src/history.c`; T65–T71, T80, T92 |
| Console menu and validated input | Orhan Aktürk | Havana Sinem Mülayim | `ffae0d3`, `82995e4`, `16ee9f8` | `src/ui.c`, `src/input.c`; T75–T77, T83, T90–T91 |
| Optional graphical interface and viewer | Orhan Aktürk | Havana Sinem Mülayim | `700f8cc`, `6a17890` | `src/gui.c`, `src/viewer.c`, `tools/gui_check.ps1`, `tools/viewer_check.ps1`; T108–T109 |
| Spatial filters (mean, Gaussian, median, erosion/dilation, unsharp) | Havana Sinem Mülayim | Orhan Aktürk | `ffae0d3` | `src/filter.c`; T40–T47, T98–T99 |
| Edge detection (Sobel, Prewitt, Canny) | Havana Sinem Mülayim | Orhan Aktürk | `ffae0d3` | `src/edge.c`; T48–T53; `results/canny/` |
| LBP and texture comparison | Havana Sinem Mülayim | Orhan Aktürk | `ffae0d3` | `src/lbp.c`; T54–T59, T79, T103 |
| Noise generation and quality metrics | Havana Sinem Mülayim | Orhan Aktürk | `ffae0d3` | `src/noise.c`, `src/metrics.c`; T60–T64, T100–T101 |
| Experiment design, statistics and charts | Havana Sinem Mülayim | Orhan Aktürk | `ffae0d3`, `e97988d`, `16ee9f8` | `src/experiment.c`, `src/stats.c`, `tools/plot_results.py`; T94–T95; `results/` |
| Operation table, scripts, batch processing, sample images | Both | Both | `ffae0d3`, `82995e4`, `6a17890` | `src/ops.c`, `src/script.c`, `src/samples.c`; T70, T74, T86–T87 |
| Test runner, memory check, mutation testing, CI | Both | Both | `fb7184b`, `8c79611`, `700f8cc` | `tests/test_main.c`, `src/memcheck.c`, `tools/mutation_test.py`, `.github/workflows/ci.yml` |
| Report, README, design document, demonstration plan | Both | Both | `8c79611`, `efbac37` | `CS3005_Project1_Report.pdf`, `README.md`, `docs/` |

## Evidence for the additional work

The following changes were implemented with Codex. The tests and experiment files
document what was checked. Section 10 of the report summarizes the same evidence.

| Change | Commit | Source and checks |
|---|---|---|
| Mixed gray ranges and experiment error handling | `2f1e8d0` | `src/metrics.c`, `src/experiment.c`, T111 |
| Adaptive and sliding histogram medians | `e99cf8d` | `src/filter.c`, T114–T118 |
| Editable pipeline and parameter replay | `9c202fb` | `src/session.c`, `src/ops.c`, T110, T112–T113, T121–T124 |
| Analysis lab, Canny stages, LBP and comparisons | `9c202fb` | `src/lab.c`, `src/lab_window.c`, T119–T120, T125–T127 |
| Disabled step length checks | `f097952` | `src/session.c`, T122 at 153 and 154 bytes |
| Regression and GUI checks | `e64e480` | `tests/test_main.c`, `tools/gui_check.ps1`, T110–T127 |
| Photographic trials and median speed | `66ffa29` | `results/photos/photos.csv` (900 rows), `results/photos/speed.csv` (27 pairs) |

## Additional implementation and validation

Codex assisted with the implementation and validation recorded below.

| Commit | Change | Implementation | Evidence |
|---|---|---|---|
| `8193d03` | PGM validation and original-image recovery | src/image_io.c, src/history.c, src/session.c | T128–T129 |
| `8193d03` | Pixel, Region, Tracking and Trials | src/lab.c, src/lab_window.c | T130–T136, tools/gui_check.ps1 |
| `8193d03` | Experiment identifiers, perfect results and replay | src/experiment.c, src/main.c | T137–T138, --verify-experiment |
| `8193d03` | Allocation failure and Windows menu tests | src/memcheck.c, tests/test_main.c | T139–T140, docs/MEMORY_CHECK.md |
