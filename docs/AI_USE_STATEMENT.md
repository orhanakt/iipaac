# AI-use statement

CS3005 Term Project 1 — Orhan Aktürk (240201009), Havana Sinem Mülayim (230201023)

**Tools used.** Claude Code (Anthropic).

**Main purposes.** Generating and debugging code, designing test cases, explaining
algorithms (Canny hysteresis, LBP, SSIM, paired confidence intervals), building the
verification scripts (memory check, mutation testing, GUI check, CI), and drafting and
editing the documentation and the report.

**How we verified and corrected the outputs (examples).**

* All code is compiled with warnings treated as errors and was accepted only when the
  complete test suite passed.
* Expected test values were calculated by hand, not copied from program output: 3×3 mean
  and median (T40, T41), LBP code 180 (T54), equalization (T81), bilinear resize (T84),
  adaptive threshold (T85), statistics and confidence intervals (T94, T95).
* Mutation testing showed four inserted bugs that no test detected; we added tests T78–T82
  for them.
* Reviewing the code, we found and fixed defects: P2 files with extra pixel values were
  accepted (T89), output folders with missing parents could not be created on Linux (T88),
  files were overwritten without asking (T90), and the command prompt could discard unsaved
  work (T83).
* All results in the report come from running the program. Before submission we re-ran the
  experiment, which reproduced every stored value exactly, and checked the images and charts
  visually.
