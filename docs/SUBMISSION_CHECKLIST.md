# Submission checklist (CS3005 common deliverables)

Group: Orhan Aktürk (240201009), Havana Sinem Mülayim (230201023)

| # | Deliverable | Status / location |
|---|---|---|
| 1 | All C source and header files | ready: `src/` (25 `.c`, 24 `.h`), `tests/test_main.c`, `build.bat`, `Makefile` |
| 2 | README (compile, run, dependencies, examples) | ready: `README.md` |
| 3 | Sample input files and test data | ready: `data/` (run `imgproc --generate-samples data`), `tests/data/`, `scripts/` |
| 4 | Test document (input, expected, actual, pass/fail) | ready: `CS3005_Project1_Test_Document.pdf`, `docs/TEST_RESULTS.md` (`build.bat test`, 140/140 PASS), `docs/MEMORY_CHECK.md` (`build.bat memcheck`), `docs/MUTATION_TESTING.md` (`python tools/mutation_test.py`), GUI check (`tools/gui_check.ps1`) |
| 5 | Experiment configurations and raw results | ready: `results/experiment_config.txt`, `results/*.csv`, `results/images/`, `results/canny/`, charts in `results/plots/`, supplemental measurements in `results/photos/` |
| 6 | Technical report (10–15 pages) | ready: `CS3005_Project1_Report.pdf` (source: `report/CS3005_Project1_Report.html`) |
| 7 | Contribution table and AI-use statement | ready: `CS3005_Project1_Contributions_and_AI_Use.pdf` (from `docs/CONTRIBUTIONS.md`, `docs/AI_USE_STATEMENT.md`; also report Sections 10–11) |
| 8 | Demonstration video (15–20 min) | **to record by the group**: script and timings in `docs/DEMO_VIDEO_SCRIPT.md` |

Version-control repository: https://github.com/orhanakt/iipaac

## Building the submission folder

The local package CS3005_Project1_240201009_230201023_Updated.zip includes the working tree
and describes changes since the base Git revision. Generate a working copy package with
python tools/make_submission.py --snapshot in a fresh output location. The original Final
archive is preserved. Submit the video link separately.

## Final checks before handing in

1. `.\build.bat test`: 140 of 140 tests pass.
2. `.\imgproc.exe --verify-experiment`: the quality values equal the stored ones (only the times
   change from run to run).
3. Both students have read the report, `docs/DESIGN.md` and `docs/LIVE_TASK_PRACTICE.md` and can
   explain any function (individual questioning and live task: 20 points).
4. The demonstration video is recorded and its link is added where the instructor asks for it.
