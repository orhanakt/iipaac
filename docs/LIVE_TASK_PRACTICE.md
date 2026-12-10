# Live-task practice

The specification says that during the demonstration **either student may be asked to explain a
function, trace an execution, diagnose a problem, or make a small modification**. This part is
worth 20 of the 100 marks and is assessed individually. This document is a training plan for
it. Work through it **without AI help**, ideally together: one student asks or breaks something,
the other explains or repairs it, then swap.

Useful while practising:

```powershell
.\build.bat test        # build both programs and run all 83 tests
.\imgproc.exe           # interactive menu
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
and returns `HUGE_VAL`, printed as "inf (perfect reconstruction)" (test T63). Inside averages it
counts as 100 dB, which is documented.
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
  `ui_read_int("  Choice: ", 0, 11, …)`).
* Done when: `solarize 128` works in the command prompt (menu 16), appears in the history, and a
  new test with a 4-pixel hand example passes.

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

### C4. Reject non-divisible reductions instead of discarding edge blocks
* In `transform_reduce` (`transform.c`) return an error when `width % d != 0` or
  `height % d != 0`.
* Expected: T28 fails. Change it to expect the error. Update the policy in `transform.h` and in the
  README design table.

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

---

## Part D — Diagnose a bug (practise in pairs)

`docs/MUTATION_TESTING.md` lists 21 realistic bugs (`tools/mutation_test.py` contains their
exact code changes).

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
- [ ] Each of us has done at least C1, C2 and two rounds of Part D alone.
- [ ] We can explain the experiment results and the hypothesis verdicts with the charts.
- [ ] Every commit in the history was made by the person who did the work.
