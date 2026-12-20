# AI-use statement

CS3005 Term Project 1 — Orhan Aktürk (240201009), Havana Sinem Mülayim (230201023)

**Tools used.** Claude Code (Anthropic) and Codex (OpenAI).

**Main purposes.** Generating and debugging code, designing test cases, explaining
algorithms (Canny hysteresis, LBP, SSIM, paired confidence intervals), building the
verification scripts (memory check, mutation testing, GUI check, CI), and drafting and
editing the documentation and the report.

Codex reviewed the specification, proposed and implemented the lab, pipeline edits,
median extensions and reliability fixes, prepared additional tests and helped update
the report. Its checks included a close-threshold replay, mixed-range comparison,
pixel equality against the sorting median, Win32 control tests and repeated experiments.
GCC and MinGW flagged possible truncation when disabling a step. Codex added a length
check and extended T122 to check both sides of the limit. The photo study uses public sample data credited in `data/photos/README.md`.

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
  experiment, which reproduced the quality values exactly (timings vary), and checked the images and charts
  visually.

Codex also implemented the Pixel, Region, Tracking and Trials views, the read-only experiment check
and the reliability changes in T128–T140. Validation included a hand-calculated 3×3 neighbourhood,
two replays after overwriting the input, comparison of both Canny traversals and simulated allocation
failures. The report preserves the original measurements and distinguishes them from live preview timings.
