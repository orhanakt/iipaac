# Live-task practice

The specification says that during the demonstration **either student may be asked to explain a
function, trace an execution, diagnose a problem, or make a small modification**. This part is
worth 20 of the 100 marks and is assessed individually. This document is a training plan for
it. Work through it **without AI help**, ideally together: one student asks or breaks something,
the other explains or repairs it, then swap.

Useful while practising:

```powershell
.\build.bat test        # build both programs and run all 140 tests
.\imgproc.exe           # interactive menu
.\imgproc.exe --gui data\scene.pgm   # graphical interface (Windows)
git diff                # what you changed
git checkout -- src     # throw away your practice changes
```

The design document (`docs/DESIGN.md`) has the module map, ownership rules and algorithm
descriptions; read it first.

---

## Part A — Explain (answers hidden, try first)

<details><summary>A1. Why does every processing function return a new image instead of changing
the one it gets?</summary>

Three reasons: (1) a failed operation can then never damage the current image: the session only
replaces `current` when a result exists; (2) undo becomes a pointer swap instead of a copy;
(3) neighbourhood filters must read the *unchanged* source: writing in place would make later
pixels use already filtered values (test T42 checks the impulse response for this).
</details>

<details><summary>A2. What exactly happens, function by function, when the user crops outside the
image?</summary>

`geometry_menu` → `make_op(OP_CROP …)` → `apply_op` → `session_apply` → `op_apply` →
`transform_crop`, which detects the invalid rectangle, fills `err` and returns `NULL` before
allocating. `session_apply` returns 0 without touching `current`, the stacks or the history.
`apply_op` prints "FAILED … The current image was not changed." (DESIGN.md §5.5)
</details>

<details><summary>A3. Why does an undo entry store the pipeline and not only the image?</summary>

After undo, redo or reset the history must describe exactly the operations that lead from the
original to the current image. Storing the pipeline as it was makes that trivially correct, even
for reset (which empties the pipeline) and its undo. Mutation M10 in `docs/MUTATION_TESTING.md`
shows that five tests fail when this is broken.
</details>

<details><summary>A4. Test T21 (four 90° rotations give the original) passes even if rotate
transposes the image instead of rotating it. Why, and which tests catch that bug?</summary>

A transpose applied twice is the identity, so four transposes are too, and the sizes swap like a
rotation. T22 (270° = three 90° rotations), T23 (hand example), T31 (rotate_any 90 = rotate 90)
and T58 catch it (mutation M03). Lesson: round-trip tests need a hand-calculated test beside
them.
</details>

<details><summary>A5. How does Canny hysteresis keep a weak pixel that is five pixels away from
the nearest strong pixel?</summary>

All strong pixels go on a stack. Each popped pixel marks its weak, unmarked 8-neighbours as edges
and pushes them. A marked weak pixel therefore spreads the "edge" status further, so a whole
chain is followed (flood fill). Each pixel is pushed at most once, so it ends. Test T53.
</details>

<details><summary>A6. How is an image with maxval 15 handled (a) when processing, (b) in the
histogram?</summary>

(a) `maxval` is kept: every operation clamps to 0..15 (negative is `15 − v`, threshold sets 15,
…). (b) The 256-bin histogram maps value v to bin `round(v·255/15)`, so 5 → bin 85,
15 → bin 255 (test T37). `normalize` rescales to 0..255 if wanted.
</details>

<details><summary>A7. Why does the experiment apply all filters to the same noisy image, and why
10 seeds?</summary>

Same noisy image: the comparison "median − mean" then measures only the filter, not luck in the
noise (paired design). Several seeds: one noise pattern could be unusually easy or hard; with 10
we get a mean, a standard deviation and a confidence interval for each difference.
</details>

<details><summary>A8. Why not use rand() for the noise?</summary>

`rand()` is implemented differently by different C libraries, so "seed 42" would give different
noise with MSVC and gcc. Our own splitmix64 + xorshift64* generator gives the same sequence
everywhere, which makes the experiment reproducible.
</details>

<details><summary>A9. What is the time complexity of the median filter, and why is it the slowest
filter?</summary>

For each of N pixels it sorts k² values with insertion sort: O(k⁴) per pixel in the worst case,
O(N·k⁴) overall. The mean filter is O(N·k) thanks to separable sums. Measured: ~3 ms (3×3) and
~11 ms (5×5) for the median vs. under 1 ms for mean/Gaussian on 256×256.
</details>

<details><summary>A10. Why can PSNR be infinite, and how does the program avoid dividing by
zero?</summary>

PSNR = 10·log₁₀(MAX²/MSE); identical images have MSE = 0. `metrics_psnr` checks `mse <= 0` first
and returns `HUGE_VAL`, printed as "inf (perfect reconstruction)" (test T63). The summary counts perfect reconstructions separately. Only finite PSNR values enter the mean. Both values must be finite for a paired difference.
</details>

<details><summary>A11. What prevents an integer overflow when a file declares a huge image
size?</summary>

`parse_unsigned` stops at a limit (65535 for width/height) so the number itself cannot overflow;
`image_size_ok` checks the product as `unsigned long long` against 10⁸ pixels **before**
`calloc` is called (test T09).
</details>

<details><summary>A12. Compute by hand the LBP code of the centre of
[10 60 70; 20 40 40; 90 30 50] and its rotation-invariant code.</summary>

Clockwise from top-left: 10, 60, 70, 40, 50, 30, 90, 20 compared with 40 →
0,1,1,1,1,0,1,0 = 64+32+16+8+2 = 122. Rotations of 01111010: the smallest is 00111101 = 61.
Check with a 3×3 PGM file and the `lbp` / `lbp ri` operations.
</details>

### Graphical interface and the reduction policy

<details><summary>A13. The GUI contains no image-processing code. Which functions run, in order,
when the user selects "median", leaves K = 3 and presses Apply?</summary>

`gui_command` (`WM_COMMAND`, `ID_APPLY`) → `gui_apply` reads the visible parameter boxes →
`gui_build_op` makes the tokens `median 3` → `op_parse_tokens` (the script parser) →
`session_apply` → `op_apply` → `filter_median`. Then `gui_refresh` redraws everything from the
session. DESIGN.md §10.3.
</details>

<details><summary>A14. `tools/gui_check.ps1` saves the GUI result and finds it byte-identical to
`imgproc --script` with the same operations. Why must that be so?</summary>

Both build the same `Op` with the same parser (`op_parse_tokens`), apply it with the same
`session_apply`, and save with the same `pgm_save`. The GUI has no second implementation of
anything, so there is nothing that could differ. If it computed an operation itself, the check
would be the first to notice.
</details>

<details><summary>A15. The user closes the window with unsaved changes, chooses Yes (save), then
cancels the Save dialog. What happens, and why?</summary>

`WM_CLOSE` → `gui_confirm_discard`. Yes → `gui_save`, which returns 0 because the dialog was
cancelled; the image is still dirty, so the `while` loop asks again. Only No (discard) or a
successful PGM save lets the window close; Cancel keeps it open. This is the console's
`confirm_discard` rule (save / discard / cancel), mutant M37 removes it.
</details>

<details><summary>A16. Who owns which memory in the GUI, and how do we know nothing leaks?</summary>

One `Session` inside the `Gui` structure on `gui_run`'s stack, freed with `session_free` after the
message loop. The two `ViewerDib` display copies are rebuilt in every `gui_refresh` (old ones freed
first) and freed at the end; GDI brushes, pens and the off-screen bitmap are deleted in the same
paint that creates them. `build.bat memcheck` runs the GUI through `tools/gui_check.ps1` with the
debug heap: scenario `gui`, 0 leaked blocks.
</details>

<details><summary>A17. Why does the GUI histogram use bar heights proportional to √count?</summary>

After Sobel most pixels are 0, so one bin holds ~20 000 pixels and all others a few hundred. With a
linear scale every other bar would be under one pixel high. √count keeps the order of the bars but
makes small bins visible. The scale is written in the histogram caption.
</details>

<details><summary>A18. `reduce 3 reject` on a 320×240 image, and `reduce 3` on the same image: what
happens in each case?</summary>

240 is divisible by 3 but 320 is not (320 = 3·106 + 2). `reduce 3 reject` fails in
`transform_reduce` with "the image size 320x240 is not divisible by 3" before allocating anything;
the session keeps the image. `reduce 3` (discard, the default) gives 106×80: the last two columns
are dropped. Tests T106, T107; mutants M34, M35.
</details>

---

## Part B — Trace (follow the code, then check with the program)

For each task, write down the chain of function calls and what changes in the `Session` before
you run anything. Then check by running it, adding a temporary `printf`, or using the debugger.

1. **Load a missing file** while an edited image is open. Which messages appear, and which
   fields of `Session` change? (`load_dialog`, `confirm_discard`, `session_load`, `pgm_load`)
2. **Apply `median 3`, `negative`, then undo twice and redo once.** Draw the undo stack, the redo
   stack and `history.pipeline` after every step.
3. **Run `imgproc --script tests/data/failing_script.txt`.** At which line does it stop, what is
   the exit code, and why is no memory leaked? (`script_run_file`, `command_execute`, `main`)
4. **Load a P2 file with a pixel value 300 and maxval 255.** Which function rejects it, and what
   are the row and column in the message?
5. **`canny 1.4 10 25` on `data/scene.pgm`**: name the five stages and the buffer each one writes.
   Then run `mkdir out` and `canny_stages 1.4 10 25 out/c` in the command prompt (menu 16) and
   open the five files.
6. **GUI: Apply `median 3`, `negative`, then click Undo.** Which message does the Undo button send,
   which `case` handles it, and what does `gui_refresh` change on the screen (lists, buttons,
   title, status bar)? Check with `imgproc --gui data/scene.pgm`.
7. **GUI: select `contrast`, leave LOW% empty and type 98 into HIGH%.** Which function reports the
   problem, with which text? Then fill in only LOW% = 2: which function reports it now? (Hint: the
   second one is the same message a script line `contrast 2` gets.)

---

## Part C — Small modifications (the "live task")

Do each task from a clean state (`git checkout -- src tests`), aiming for **15 minutes or
less**. Each one says where to look and how to know you are done. Some tasks deliberately break
an existing test: then you must explain *why* it fails and update its expected value by hand.

### C1. Add a new operation: `solarize T`
`out = v < T ? v : M − v`, with T in 0..M.
* Write `intensity_solarize` in `intensity.c` / `intensity.h` (copy the style of
  `intensity_threshold`).
* Add `OP_SOLARIZE` to the `OpType` enum in `ops.h` **and** a row in `OP_TABLE` in `ops.c` at
  the same position (the table and the enum must have the same order!), plus a `case` in
  `op_apply`.
* Add a menu entry to `intensity_menu` in `ui.c` (remember the range in
  `input_int("  Choice: ", 0, 11, …)`).
* Done when: `solarize 128` works in the command prompt (menu 16), appears in the history, and a
  new test with a 4-pixel hand example passes.
* Run all tests: T108 now fails. Why? (The GUI lists the new operation automatically, but its
  required parameter T has no example value.) Add `[OP_SOLARIZE] = "128"` to `GUI_DEFAULTS` in
  `gui.c`, then check the operation in `imgproc --gui`.

### C2. Change the boundary policy to reflection
Reflection: index −1 becomes 1, index w becomes w−2 (the border pixel is not repeated).
* Write one helper, e.g. `int border_index(int i, int n)` in `image.c`, and use it everywhere
  `clamp_int(x + d, 0, w − 1)`-style border handling appears: `filter.c` (`box_sums`,
  `filter_gaussian_double`, `rank_filter`) and `edge.c` (`edge_gradients_double`). Handle n = 1.
* Expected: T40 and T41 (hand-calculated filters) now **fail**. Recompute the corner pixels by
  hand for reflection and update the expected arrays. Which other tests change, and why?
* Update the boundary-policy sentence in `filter.h` and `README.md`.

### C3. Use 4-connectivity in Canny hysteresis
* In `canny_hysteresis` (`edge.c`) only follow the 4 neighbours (up, down, left, right).
* Expected: T53 fails. Look at the chain in the test and explain which step breaks it. Is
  4-connectivity a good choice for edge tracking? Undo the change afterwards.

### C4. Let the console menu ask for the reduction policy
`reduce D reject` exists in scripts and in the GUI, but the menu (Geometry → 2) always discards.
* In `geometry_menu` (`ui.c`), after the divisor, ask
  `Non-divisible size: 1 = discard edge blocks (default), 2 = reject` with `input_int_default`,
  and build `make_op(OP_REDUCE, 2, d, policy == 2 ? REDUCE_REJECT : REDUCE_DISCARD, 0, 0)`.
* Done when: the menu reduces a 320×240 image by 3 to 106×80 with 1, refuses it with 2 (image
  unchanged), and after `crop 0 0 300 240` reducing by 3 with 2 works and the history shows
  `reduce 3 reject`.
* Which end-to-end tests feed the menu with prepared input, and would any of them break because
  the menu now asks one more question? (Search `tests/test_main.c` for `"4\n`.)

### C5. Make the first LBP neighbour the least significant bit
* In `lbp_code_at` (`lbp.c`) change the bit weight.
* Expected: T54 and T79 fail. Recompute 180 and 187 by hand for the new order and update the tests
  and the bit diagram in `lbp.h`. Does the rotation-invariant code change? Why or why not?

### C6. Add 7×7 to the experiment
* In `experiment_default_config` (`experiment.c`) add a third size.
* Run `.\imgproc.exe --experiment results7` and `python tools\plot_results.py results7`.
* Does 7×7 median ever beat 5×5 in PSNR? What happens to the edge-region MSE and the time?

### C7. Add a 30% noise density
* Add it to `experiment_default_config`. Check how `H2` decides what it predicts for a density
  (search for `expect` in `experiment.c`) — does the 30% row get a prediction? Should it?

### C8. Reduce the undo depth to 3
* Change `UNDO_LEVELS` in `session.h`. Write a test: apply 5 operations, undo 3 times
  successfully, then check that the 4th undo fails with "nothing to undo" and that the pipeline
  still has 2 entries. Explain which entries `stack_push` dropped.

### C9. GUI: mark the mean in the histogram
* In `paint_histogram` (`gui.c`) compute `image_stats` of `g->s.current`, convert the mean to a
  bin with `round(mean·255/maxval)` (as `histogram_compute` does), and draw a vertical red line
  at that bin's x position (`CreatePen`, `MoveToEx`, `LineTo`, `DeleteObject` the pen).
* Done when: `powershell -File tools\gui_check.ps1` still passes and the new screenshot in
  `docs/images/gui_main_window.png` shows the line. Why must the pen be deleted in the same paint
  (what would `build.bat memcheck` *not* show if you forgot)?

### C10. GUI: add a "Flip h" button to the toolbar
* Add an ID and an 8th button (`GUI_BUTTONS`, `BUTTON_TEXT`, `BUTTON_ID`, the width in
  `gui_layout`); in `gui_command` build the operation with `op_parse_line("flip h", …)` and apply
  it like `gui_apply` does.
* Done when: the button works, the pipeline shows `horizontal flip [flip h]`, and Undo reverts it.
  Why is `op_parse_line` better here than filling an `Op` by hand?

---

## Part D — Diagnose a bug (practise in pairs)

`docs/MUTATION_TESTING.md` lists 39 realistic bugs (`tools/mutation_test.py` contains their
exact code changes). For the GUI bugs M37–M39 the failing "test" is `tools/gui_check.ps1`: read
its output to see which step failed.

1. Student A secretly applies **one** of them by hand, builds, and runs `build.bat test`.
2. Student B only gets the list of failing tests and must find the bug: read the failing test,
   decide which function it exercises, and inspect that function. Target: under 10 minutes.
3. Swap. Then invent your **own** small bug (an off-by-one, `<` vs `<=`, a forgotten free) and
   check whether a test catches it. If none does, write a test that does — that is exactly how
   tests T78–T82 were created.

For a forgotten `free`, use `build.bat memcheck`: it names the leaked block size.

---

## Part E — Before the demonstration

- [ ] Each of us can build from a clean checkout (`build.bat clean`, `build.bat test`).
- [ ] Each of us can show the completion standard live: load an unfamiliar image, apply several
      operations, undo, save, export the history, replay it with `--script`.
- [ ] Each of us can explain every module in `docs/DESIGN.md` §1 in two sentences.
- [ ] Each of us can show the same pipeline in the GUI (`imgproc --gui`), point at the pipeline
      list and the histogram, and explain that the GUI only calls the session functions (§10).
- [ ] Each of us has done at least C1, C2 and two rounds of Part D alone.
- [ ] We can explain the experiment results and the hypothesis verdicts with the charts.
- [ ] Every commit in the history was made by the person who did the work.
