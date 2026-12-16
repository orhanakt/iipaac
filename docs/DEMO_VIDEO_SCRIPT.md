# Demonstration video script (target: 17–18 minutes)

CS3005 Term Project 1 — **A** = Orhan Aktürk (240201009), **B** = Havana Sinem Mülayim (230201023)

The specification asks for a complete demonstration video of about 15–20 minutes. Both
students speak, each one presents the modules they led (see `docs/CONTRIBUTIONS.md`), and
each one traces one function. The completion standard must be visible: load an
unfamiliar valid image, apply a sequence of operations, undo one, save the result and
reproduce the experiments.

## Before recording

1. Open a terminal in the project folder and run `.\build.bat clean`, so the build can be
   shown from scratch.
2. Prepare an **unfamiliar image** that is not in `data/`, for example a photo converted to
   PGM (Pillow writes binary P5, which the program supports):
   ```powershell
   python -c "from PIL import Image; Image.open('photo.jpg').convert('L').resize((320,240)).save('C:/temp/photo.pgm')"
   ```
3. Prepare the output folder with `New-Item -ItemType Directory -Force output`.
   Use unused file names and a fresh experiment directory if earlier results exist.
4. Make the terminal font large (Ctrl + mouse wheel) and keep `docs/DESIGN.md`, `src/session.c`
   and `src/edge.c` open in an editor.
5. Recording: Windows 11 Snipping Tool → *Record* (Win + Shift + R) records the screen with
   the microphone, or use OBS Studio. Test the sound first.

## Script

| Time | Speaker | What to show | What to say (key points) |
|---|---|---|---|
| 0:00–1:00 | A | Title slide or `README.md` top | Names and IDs, Project 1, what the program does in one sentence, plan of the video. |
| 1:00–2:30 | A | `src/` folder, Figure 1 of the report (layers) | Layers: user interaction (`ui`, `input`, `viewer`, `gui`), session (`session`, `history`), one operation table (`ops.c`), processing modules, file handling (`image_io`). Processing modules never print or read input, so every operation is testable. |
| 2:30–4:00 | B | `.\build.bat test` | `/W4 /WX`: warnings are errors. **127 of 127 tests pass.** Open `docs/TEST_RESULTS.md`: input, expected, actual, PASS. Point at T40/T41 (hand-calculated filters), T53 (Canny weak chain), T54 (LBP 180). |
| 4:00–7:30 | A | `.\imgproc.exe` → menu 1, load `C:\temp\photo.pgm` | **Completion standard.** Size and statistics after loading. Menu 3: histogram. Then 6 → 3 median K=3; 5 → 3 contrast; 7 → 1 Sobel; 5 → 5 threshold 60. Each step prints OK, size and time. Header shows 4 operations and unsaved changes. Menu 10 undo (threshold undone), menu 11 redo, menu 10 again. Menu 4 → 8 crop with `5000 0 10 10`: **FAILED, image unchanged**. Menu 14: compare with the original. Menu 2: save `output\result.pgm` first. Menu 13: export `output\history.txt`. In that script change the save target to `output/replay.pgm` and append `compare output/result.pgm`. Menu 0: exit (if anything is unsaved, the program asks save/discard/cancel). |
| 7:30–8:30 | A | `.\imgproc.exe --script output\history.txt` | The exported history is a runnable script and reproduces the same image. Briefly show `scripts\demo_pipeline.txt` and `--batch`. |
| 8:30–10:00 | B | menu: 9 → 1 noise 0.10 seed 1, 6 → 1 mean 3, 9 → 3 metrics, 12 restore, 9 → 1 same noise, 6 → 3 median 3, 9 → 3 | Same noisy image, mean vs. median: median has a much higher PSNR. PSNR = 10·log10(M²/MSE), "inf" when MSE = 0. Then 7 → 4 Canny with stages (σ 1.4, 10, 25) and 8 → 3 LBP compare with `data\texture.pgm`. |
| 10:00–11:00 | A | `.\imgproc.exe --gui data\scene.pgm` | Show Analysis lab. Compare the shared noisy input with fixed and adaptive median, switch Canny presets, rotate B in LBP and switch to RI. Apply an output and inspect the heatmap. Select a pipeline step, replace it and undo. It contains no processing; it calls the same session functions. |
| 11:00–13:30 | B | `.\imgproc.exe --experiment results_demo`, then `results_demo\experiment_summary.md` and the report Figures 3–5 | Research question, H1–H3 written before the run, 3 images × 3 densities × 10 seeds, paired comparisons, 95% CI. Results: H1 supported; H2 supported by the criterion but driven by the smooth image (on detailed images 3×3 stays better even at 20%); H3 supported. Trade-off: mean spreads impulses and blurs; median 5×5 removes thin bars and texture. Canny study: 3/8 too many edges, 10/25 best, 25/50 loses weak boundaries, σ 2.5 rounds corners. |
| 13:30–15:30 | A | `src/session.c` → `session_apply`, `session_undo` | **Trace**: menu → `apply_op` → `session_apply` → `op_apply` → `filter_median`; result checked (`op_expected_size`); old image and pipeline pushed on the undo stack; redo stack cleared. Undo moves pointers, copies nothing. Ownership: every operation returns a new image, so a failure never damages `current`. |
| 15:30–17:30 | B | `src/edge.c` → `edge_canny`, `canny_hysteresis` | **Trace**: smoothing → Sobel magnitude/direction → non-maximum suppression (≥ front, > back gives one-pixel edges) → double threshold → hysteresis flood fill with a stack, so weak chains of any length connected to a strong pixel survive (T53). One cleanup label frees all buffers. |
| 17:30–18:00 | A + B | `docs/MEMORY_CHECK.md`, `docs/MUTATION_TESTING.md` | Show the lab benchmark and 0 leaks in 11 scenarios, 39/39 mutants detected. Who did what (contribution table) and how AI was used and verified. Thank you. |

## After recording

* Check that both voices are clear and that the terminal text is readable.
* Export as MP4. Video files are usually too large for the course system: upload the video to
  Google Drive or YouTube (*unlisted*) and put the link where the instructor asks for it.
