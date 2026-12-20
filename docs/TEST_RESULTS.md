# Test results

Generated automatically by `test_runner --md docs\TEST_RESULTS.md`. Every row is an actual result produced by running the implementation.

**140 of 140 tests passed.**

| ID | Category | Test | Input | Expected | Actual | Result |
|---|---|---|---|---|---|---|
| T01 | file I/O | Missing file is reported | does_not_exist.pgm | NULL + 'cannot open' message | cannot open 'tests/data/does_not_exist.pgm' (file missing or not readable) | PASS |
| T02 | file I/O | Invalid identifier P3 (colour PPM) rejected | bad_magic_p3.pgm | load rejected with explanatory message | unsupported format: P3 is an ASCII PPM (colour image); only grayscale PGM (P2 or P5) is supported | PASS |
| T03 | file I/O | Invalid identifier 'XY' rejected | bad_magic_xy.pgm | load rejected with explanatory message | unsupported format: the file does not start with a PGM magic number; only grayscale PGM (P2 or P5) is supported | PASS |
| T04 | file I/O | Empty file rejected | empty.pgm | load rejected with explanatory message | 'tests/data/empty.pgm' is empty or too short to be a PGM file | PASS |
| T05 | file I/O | Comment lines and irregular whitespace accepted | valid_comments.pgm | 3x2, maxval 255, pixels 0,128,255,10,20,30 | 3x2 max 255: 0,128,255,10,20,30 | PASS |
| T06 | file I/O | Zero width rejected | invalid_dims_zero.pgm | load rejected with explanatory message | invalid dimensions 0x5: width and height must be positive | PASS |
| T07 | file I/O | Negative width rejected | invalid_dims_negative.pgm | load rejected with explanatory message | width must be positive (found '-3') | PASS |
| T08 | file I/O | Non-numeric width rejected | invalid_dims_text.pgm | load rejected with explanatory message | header field width is not a valid number (found 'abc') | PASS |
| T09 | file I/O | Oversized dimensions rejected (no overflow) | invalid_dims_overflow.pgm | load rejected with explanatory message | image 60000x60000 exceeds the supported size (100000000 pixels) | PASS |
| T10 | file I/O | Pixel above maxval rejected | out_of_range_pixel.pgm | load rejected with explanatory message | pixel value 101 at row 1, column 0 is outside 0..100 | PASS |
| T11 | file I/O | Negative pixel rejected | negative_pixel.pgm | load rejected with explanatory message | malformed pixel value '-5' at row 0, column 1 | PASS |
| T12 | file I/O | Missing pixel data detected | missing_data.pgm | load rejected with explanatory message | missing pixel data: expected 9 values, found only 5 | PASS |
| T13 | file I/O | Malformed pixel token detected | malformed_pixel.pgm | load rejected with explanatory message | malformed pixel value 'x3' at row 1, column 0 | PASS |
| T14 | file I/O | maxval 0 rejected | maxval_zero.pgm | load rejected with explanatory message | invalid maximum gray value 0 (must be 1..255) | PASS |
| T15 | file I/O | 16-bit maxval reported as unsupported | maxval_16bit.pgm | load rejected with explanatory message | maximum gray value 65535 means a 16-bit PGM; only 1..255 is supported | PASS |
| T16 | file I/O | Incomplete header detected | header_incomplete.pgm | load rejected with explanatory message | header is incomplete: maxval is missing | PASS |
| T17 | file I/O | Save P2 and reload: pixels unchanged | 64x48 scene | identical size, maxval, pixels | identical=1  | PASS |
| T18 | file I/O | Save P5 (binary, ext.) and reload: pixels unchanged | 64x48 scene | identical, format P5 | identical=1  | PASS |
| T19 | file I/O | maxval 15 preserved through save/reload | 2x2, maxval 15 | maxval 15, pixels 0,5,10,15 | maxval=15 | PASS |
| T20 | file I/O | Truncated binary P5 data detected | P5 4x4 with 6 bytes | load rejected: missing pixel data | missing pixel data: expected 16 bytes, found only 6 | PASS |
| T21 | geometry | Four 90-degree rotations restore the original | 37x23 image | identical to original; intermediate size 23x37 | equal=1, after one: 23x37 | PASS |
| T22 | geometry | rotate 270 equals three rotations of 90 | 37x23 image | identical | equal=1 | PASS |
| T23 | geometry | rotate 90 clockwise hand example | [1 2 3; 4 5 6] | 2x3: [4 1; 5 2; 6 3] | 4,1,5,2,6,3 | PASS |
| T24 | geometry | Horizontal/vertical flip; flip twice = identity | [1 2 3; 4 5 6] | h: [3 2 1; 6 5 4], v: [4 5 6; 1 2 3], hh = original | h ok=1 v ok=1 hh ok=1 | PASS |
| T25 | geometry | Enlarge x3 (nearest neighbour) | 3x2 image | 9x6, block copies | 9x6 | PASS |
| T26 | geometry | Invalid enlargement factor 0 rejected | factor 0 | error | enlargement factor must be an integer 1..16 | PASS |
| T27 | geometry | Reduce /2 by block averaging (hand computed) | 4x4 values 0..15 | 2x2: 3,5,11,13 | 3,5,11,13 | PASS |
| T28 | geometry | Reduce non-divisible size discards edge blocks; too-large divisor rejected | 5x3 by 2, then by 4 | 2x1; divisor 4 > height 3 -> error | 2x1, d=4: divisor 4 is larger than the image (5x3) | PASS |
| T29 | geometry | Invalid crop coordinates rejected | x=-1; x=18,w=5 on width 20; w=0 | all three rejected | crop origin (-1,0) must not be negative | PASS |
| T30 | geometry | Valid crop extracts the right pixels | x=2 y=3 w=4 h=5 | 4x5, pixel(0,0)=src(2,3) | 4x5 | PASS |
| T31 | geometry | [ext] Bilinear resize to same size and rotate_any(90) are exact | 40x30 scene | identical images | resize=1 rotate=1 | PASS |
| T32 | intensity | Negative applied twice restores the original | 50x40 scene | identical | equal=1 | PASS |
| T33 | intensity | Brightness offset clamps to 0..maxval | [250 5 100 0] +10 / -10 | +10: 255,15,110,10  -10: 240,0,90,0 | ok+=1 ok-=1 | PASS |
| T34 | intensity | Contrast stretch maps [min,max] to [0,maxval] | [50 75 100 60] | 0,128,255,51  ((v-50)*255/50) | 0,128,255,51 | PASS |
| T35 | intensity | Constant image: stretch/equalize unchanged, std 0, no division by zero | 8x8 all 77 | unchanged images, min=max=77, std=0 | stretch=1 equalize=1 std=0 | PASS |
| T36 | intensity | Binary threshold v >= T; out-of-range T rejected | [10 127 128 200], T=128; T=300 | 0,0,255,255; T=300 error | ok=1, T=300: threshold must be within 0..255 | PASS |
| T37 | intensity | Statistics and 256-bin histogram (incl. maxval-15 normalisation) | [0 255 255 255]; maxval-15 image [0 5 10 15] | mean 191.25, std 255*sqrt(3)/4 = 110.418, bins 0/255; v=15 -> bin 255, v=5 -> bin 85 | mean 191.2500 std 110.4182 bins0=1 bin255=3 | PASS |
| T38 | intensity | Histogram equalization spreads values over the full range | 50x40 scene | min 0, max 255 | min 0 max 255 | PASS |
| T39 | intensity | [ext] Otsu threshold separates two clusters | [20 22 25 200 210 220] | 26 <= T <= 200 | T = 26 | PASS |
| T40 | filter | Hand-calculated 3x3 mean filter (replicate border) | [10 20 30;40 50 60;70 80 90] | 23,30,37,43,50,57,63,70,77 | 23,30,37,43,50,57,63,70,77 | PASS |
| T41 | filter | Hand-calculated 3x3 median filter (replicate border) | [10 20 30;40 50 60;70 80 90] | 20,30,30,40,50,60,70,70,80 | 20,30,30,40,50,60,70,70,80 | PASS |
| T42 | filter | Filter reads unchanged source (impulse response symmetric) | 5x5 zeros, centre 90 | 3x3 block of 10, zeros elsewhere | block ok=1 | PASS |
| T43 | filter | Median removes an isolated impulse | 5x5 zeros, centre 90 | all zero | centre=0 | PASS |
| T44 | filter | Gaussian kernel normalised and symmetric | 5x5, sigma 1.0 | sum = 1, k(0,0)=k(4,4), centre largest | sum=1.000000000000000 centre=0.16210 | PASS |
| T45 | filter | Gaussian of a constant image is unchanged | 9x7 all 123, 5x5 sigma 2 | identical | equal=1 | PASS |
| T46 | filter | Image smaller than the 5x5 neighbourhood | 2x2 [10 200; 60 120] | 2x2 outputs, mean(0,0) = 85 | mean(0,0)=85 median(0,0)=60 | PASS |
| T47 | filter | Even size and sigma = 0 rejected | K=4; sigma=0 | both rejected | Gaussian standard deviation must be positive (0 < sigma <= 100) | PASS |
| T48 | edge | Sobel on a vertical step: strength 255 at the boundary, 0 elsewhere | 8x6, columns 0-3 = 0, 4-7 = 255 | x=3,4 -> 255; x=0,7 -> 0 | x3=255 x4=255 x0=0 | PASS |
| T49 | edge | Constant image has no edges (Sobel, Prewitt, Canny) | 6x6 all 90 | all outputs 0 | max 0 0 0 | PASS |
| T50 | edge | Prewitt with threshold gives a binary edge map | step, T=100 | only 0/255; x=3,4 edges | x3=255 x1=0 | PASS |
| T51 | edge | Canny rejects low >= high threshold | low 40, high 20 | error | Canny low threshold (40) must be below the high threshold (20) | PASS |
| T52 | edge | Canny on a step: one-pixel-thin vertical edge | 32x16 step 0/200 | exactly one edge pixel per row | thin=1 | PASS |
| T53 | edge | Canny hysteresis keeps a weak chain linked to a strong edge | strong (1,2) + 6 weak pixels in a chain, isolated weak pair | 7 edge pixels incl. far end (7,2); isolated pair dropped | chain kept=1 total=7 far-end=1 isolated=0 | PASS |
| T54 | LBP | Hand-calculated LBP code | [90 20 60; 10 50 80; 30 70 40] | bits 1,0,1,1,0,1,0,0 (TL..L) = 180 | code = 180 | PASS |
| T55 | LBP | LBP image border = 0, histogram excludes border | same 3x3 | centre 180, borders 0, 1 pixel counted, hist[180]=1 | centre=180 used=1 | PASS |
| T56 | LBP | [ext] Rotation-invariant and uniform mapping | code 180 = 10110100 | ri = 45 (00101101), 6 transitions -> uniform code 9 | ri=45 transitions=6 uniform=9 | PASS |
| T57 | LBP | Normalised histogram sums to 1; L1 distance 0 for itself, > 0 otherwise | texture vs smooth (64x64) | sum 1, d(self)=0, d(other)>0, d<=2 | sum=1.000000000 d(self)=0 d(other)=1.5624 | PASS |
| T58 | LBP | [ext] Rotation-invariant LBP histogram unchanged by a 90-degree rotation | texture 64x64 and its rotation | distance 0 | d=0 | PASS |
| T59 | LBP | LBP rejects images smaller than 3x3 | 2x2 image | error | LBP needs an image of at least 3x3 pixels | PASS |
| T60 | noise | Salt-and-pepper density is exact | 256x256 constant, density 0.05 | round(0.05*65536) = 3277 pixels changed, ~half salt | changed=3277 salt=1639 | PASS |
| T61 | noise | Same seed reproduces the noise; other seed differs; clean image untouched | seed 42 twice, seed 43 | n(42)==n(42), n(42)!=n(43), clean unchanged | same=1 different=1 clean-intact=1 | PASS |
| T62 | noise | Invalid density rejected | density 1.5 | error | noise density must be within 0..1 (e.g. 0.05 for 5%) | PASS |
| T63 | metrics | Identical images: MSE 0, PSNR infinite (no division by zero) | image vs copy | MSE 0, PSNR 'inf (perfect reconstruction)', SSIM 1 | MSE 0, PSNR inf (perfect reconstruction), SSIM 1.0000 | PASS |
| T64 | metrics | Known MSE/PSNR | constant 100 vs constant 110 | MSE 100, PSNR 10*log10(255^2/100) = 28.1308 dB | MSE 100.0000 PSNR 28.1308 | PASS |
| T65 | session | Failed load keeps the session empty | missing file | load fails, no image | cannot open 'tests/data/does_not_exist.pgm' (file missing or not readable) | PASS |
| T66 | session | Undo restores the previous image and history | median 3, contrast, sobel, undo | image = after 2 ops, pipeline 'median 3, contrast', log records undo | pipeline=2 last=contrast | PASS |
| T67 | session | [ext] Redo re-applies the undone operation | redo | pipeline 3, last 'sobel' | pipeline=3 | PASS |
| T68 | session | Failed operation leaves image and history unchanged | crop 50 30 20 20 on 60x40 | error; image and pipeline unchanged | crop rectangle x=50 y=30 w=20 h=20 lies outside the 60x40 image | PASS |
| T69 | session | Reset restores the original; reset itself can be undone | reset, undo | after reset: original, empty pipeline; after undo: 3 ops again | reset ok=1 pipeline after undo=3 | PASS |
| T70 | session | Exported history replays to the identical image | history.txt via script | replay succeeds, image identical | identical=1  | PASS |
| T71 | session | Invalid commands rejected by the parser | 'blur 3', 'gaussian 5', 'median three' | unknown op; wrong parameter count; not an integer | unknown operation 'blur' (type 'ops' or 'help' for the list) / wrong number of parameters; usage: gaussian K SIGMA | PASS |
| T72 | robustness | P2 file with Windows CRLF line endings and a comment | crlf_windows.pgm | 3x2, pixels 1,2,3,4,5,255 | 1,2,3,4,5,255 | PASS |
| T73 | robustness | Loader fuzz test: 3000 corrupted / random files | mutated P2/P5 files, random bytes | no crash; every file gives a valid image or an error message | 423 accepted as valid, 2577 rejected with a message, 0 invalid outcomes | PASS |
| T74 | robustness | 4000 random commands (often invalid), undo, redo, reset | random op names and parameters on a 24x18 image | no crash, image always valid, history replay always reproduces the image | 330 applied, 3089 rejected, 0 invalid states, 80/80 replays identical | PASS |
| T75 | end-to-end | Completion standard via the real menu (invalid input mixed in) | load unfamiliar P5 -> median 3 -> contrast -> Sobel -> threshold -> undo -> bad crop -> save -> exit | exit code 0; saved image = median+contrast+Sobel computed directly; errors reported | exit=0, saved=yes, identical=1 | PASS |
| T76 | end-to-end | History exported from the menu replays to the saved image | e2e_history.txt | script runs; image identical | identical=1  | PASS |
| T77 | end-to-end | Input ends in the middle of a menu dialog (EOF) | load, open filter menu, then EOF | program exits cleanly with code 0, no endless loop | exit=0 | PASS |
| T78 | geometry | Crop touching the right/bottom border is accepted, one pixel more is not | 20x10: x=16 w=4 (ends at 20); x=17 w=4 (ends at 21) | first 4x4 with last pixel = src(19,9); second rejected | edge crop accepted, overflowing crop rejected | PASS |
| T79 | LBP | Ties: neighbour equal to the centre gives bit 1 | 3x3 all 50; [50 49 50; 50 50 51; 50 49 50] | codes 255 and 187 (10111011) | codes 255 and 187 | PASS |
| T80 | session | A new operation after undo clears the redo stack | negative, undo, flip h, redo | redo refused ('nothing to redo'); pipeline = [flip h] | redo nothing to redo, pipeline length 1 | PASS |
| T81 | intensity | Hand-calculated histogram equalization | [10 10; 20 30] | 0,0,128,255 (cdf_min = 2, N = 4) | 0,0,128,255 | PASS |
| T82 | intensity | Negative uses the image's own maxval (15) | [0 5 15], maxval 15 | 15,10,0 and maxval 15 | 15,10,0 | PASS |
| T83 | end-to-end | Command-prompt load/run asks before discarding unsaved changes | load, negative, menu 16: 'load other.pgm' -> c, 'run script-with-load' -> c, save | both cancelled with a message; saved image = negative of the first image | exit=0, saved image is the edited image | PASS |
| T84 | extension | [ext] Bilinear resize, hand-calculated | [0 100; 100 200] resized to 3x3 | [0 50 100; 50 100 150; 100 150 200] | 0,50,100,50,100,150,100,150,200 | PASS |
| T85 | extension | [ext] Adaptive threshold, hand-calculated | [10 10 10; 10 50 10; 10 10 10], K=3 with C=0 and C=5; flat image C=0; K=4 | C=0: only the centre is 255; C=5: all 255; tie v = mean -> 0; even K rejected | C=0: 0,0,0,0,255,0,0,0,0; C=5 min 255; tie max 0; K=4 rejected | PASS |
| T86 | extension | Run-time size check: expected size matches every operation's result | 18 operations on a 7x5 image (enlarge 3 -> 21x15, reduce 2 -> 3x2, rotate 90 -> 5x7, ...) | all sizes as expected; rotate_any with an expanding canvas has no fixed size | 18 checked, 0 wrong, expanding rotation not predicted | PASS |
| T87 | extension | [ext] Batch processing of several images with one script | --batch 'median 3, negative, save $OUT/$NAME_copy.pgm p5' on 2 images + 1 missing file | exit code not 0 (one file failed); both results correct; $NAME/$OUT expanded; histories replay | exit=1, a ok, b ok, copy ok, history replay ok | PASS |
| T88 | file I/O | Output folders are created together with missing parents | tests/out/deep/a/b/c (twice), tests/out/deep2/x/y/ | all succeed; file can be written inside | created=1 again=1 trailing-slash=1 writable=1 | PASS |
| T89 | file I/O | More pixel values than the header declares is rejected | 2x2 header with 7 values; 2x2 file ending in a comment | first rejected ('first extra value 5'); second loads as 1,2,3,4 | malformed pixel data: more than the 4 values declared by the header (2x2); first extra value '5' / trailing comment accepted | PASS |
| T90 | end-to-end | Menu asks before overwriting an existing file | save onto an existing file and answer n, then onto another and answer y | first file unchanged with a message; second file replaced by the result | exit=0, kept file unchanged, replaced file replaced | PASS |
| T91 | end-to-end | Size and basic statistics are shown right after loading | load in the menu | 'Dimensions and basic statistics' with min, max, mean and std. dev. | statistics block printed | PASS |
| T92 | history | History export has a readable line like the specification's example | median 3, contrast, sobel, threshold 60 | 'Load image -> median filter, 3x3 -> contrast stretching -> Sobel ... -> threshold 60' | readable line present, commands replay to the same image | PASS |
| T93 | file I/O | Histogram and LBP histogram CSV export | [0 0 128 255]; LBP histogram with all weight in bin 180 | header + 256 rows; 0: 2 / 0.5 / 0.5; 128: 1 / 0.25 / 0.75; 255: cumulative 1; LBP 180: 1.0 | saved=1/1, 256 data rows | PASS |
| T94 | stats | Mean and sample standard deviation (hand-calculated) | {2,4,4,4,5,5,7,9}; {1,-1,3} with negatives = not available | mean 5, sd sqrt(32/7) = 2.13809; second: n 2, mean 2 | mean 5.00000 sd 2.13809; n 2 mean 2.000 | PASS |
| T95 | stats | 95% confidence interval and hypothesis verdicts | {1,2,3,4}; t table; verdicts for intervals [0.45,4.55], [-1,2], [-3,-1] | t(1)=12.706 t(9)=2.262 t(100)=1.96; CI [0.44603, 4.55397]; supported / contradicted / inconclusive / no prediction | CI [0.44603, 4.55397], verdict(+1) = supported | PASS |
| T96 | extra | [ext] Gamma correction, hand-calculated | [0 64 255], gamma 2 and 0.5; gamma 0 | 0,16,255 and 0,128,255; gamma 0 rejected | gamma 2: 16, gamma 0.5: 128 | PASS |
| T97 | extra | [ext] Normalisation of a maxval-15 image to 0..255 | [0 5 15], maxval 15 | 0,85,255 with maxval 255 | maxval 255 | PASS |
| T98 | extra | [ext] Dilation and erosion (3x3) | 5x5 zeros with centre 90 | dilation: 3x3 block of 90; erosion of that: the single impulse; erosion of the impulse: all 0 | block=1 closing=1 | PASS |
| T99 | extra | [ext] Unsharp masking, hand-calculated | 8x3 step 50/150, K=3, sigma 1, amount 1 | x=3: 23, x=4: 177, far pixels unchanged; constant image unchanged | x=3: 23, x=4: 177 | PASS |
| T100 | extra | [ext] Gaussian noise | 64x64 constant 128, sigma 20, seed 5 (twice); sigma 0 | mean difference ~0 (/m/ < 1.5), sd ~20 (18.5..21.5), same seed same noise, sigma 0 = no change | mean 0.503, sd 19.649 | PASS |
| T101 | extra | [ext] SSIM, hand-calculated | 16x16 constant 100 vs constant 110 | (22000 + 6.5025) / (22100 + 6.5025) = 0.9954764 | SSIM 0.9954764 | PASS |
| T102 | extra | [ext] BMP export file layout | 3x2 [10 20 30; 40 50 60] | BM, size 1086, offset 1078, 3x2, 8 bits; rows stored bottom-up and padded: 40 50 60 0 10 20 30 0 | 1086 bytes, first stored row 40 50 60 | PASS |
| T103 | extra | [ext] LBP chi-square / intersection distances and uniform LBP image | histograms all in bin 0 vs bin 1; hand 3x3 (code 180) and flat 3x3 (code 255) | L1 2, chi-square 2, 1-intersection 1, self 0; uniform: 180 -> 9 (shown 252), 255 -> 8 (224) | chi2 2.000, uniform codes 252 and 224 | PASS |
| T104 | extra | [ext] Difference image and percentile contrast stretch | /[10 200] - [20 100]/ x1 and x2; values 0..99 stretched between the 10% and 90% percentiles | 10,100 and 20,200; size mismatch rejected; 0->0, 9->0, 49->128, 89->255, 99->255 | 49 -> 128, 89 -> 255 | PASS |
| T105 | extra | [ext] Rotation by 45 degrees: canvas size | 10x10, expand 1 and expand 0 | ceil(10 cos45 + 10 sin45) = 15 -> 15x15; without expanding 10x10 | 15x15 and 10x10 | PASS |
| T106 | geometry | Reduce with policy 'reject' (hand computed) | 4x4 values 0..15 by 2; 5x3 by 2; 6x3 by 2 (only the height is not divisible) | 4x4: 3,5,11,13 as with discard; 5x3 and 6x3 rejected; default still gives 2x1 | 4x4: 3,5,11,13; 5x3: the image size 5x3 is not divisible by 2 (policy 'reject'; 'reduce 2' discards the incomplete edge blocks instead); 6x3 rejected | PASS |
| T107 | geometry | 'reduce D reject' in scripts and the history | parse 'reduce 2 REJECT' and 'reduce 2 sometimes'; on 5x3: reduce 2 reject, reduce 2, enlarge 2, reduce 2 reject | canonical 'reduce 2 reject'; bad policy rejected; failure keeps the image; 4x2 accepted | 'reduce 2 reject' = reduction /2 (block average, size must be divisible); bad: reduce policy must be 'discard' or 'reject' (got 'sometimes'); failure kept image: yes; then applied | PASS |
| T108 | gui | GUI form: parameter boxes and example values of every operation | all 28 operations; usages 'DEG [EXPAND 0/1] [FILL]' and '[LOW% HIGH%]'; examples on 96x80 | boxes = max parameters; DEG / EXPAND 0/1 / FILL; LOW% / HIGH%; every example applies | 0 box-count errors, 0 example errors ; rotate_any: DEG / EXPAND 0/1 / FILL | PASS |
| T109 | gui | GUI form: boxes give the same operation as a script line | median ' 5 '; contrast with both boxes empty; contrast '' '98'; crop 1 2 '' ''; median abc; reduce 2 reject | = 'median 5'; no parameters; gap reported; usage shown; integer error; 'reduce 2 reject' | gap: parameter 1 (LOW%) is empty: fill it in or also clear the boxes after it / crop: wrong number of parameters; usage: crop X Y W H / abc: parameter 1 of 'median' must be an integer (got 'abc'); us | PASS |
| T110 | regression | Close Canny thresholds survive export and replay | P2 maxval 15, # in path, 10 and 10.000000001 | same parameters and pixels | identical=1  | PASS |
| T111 | regression | Mixed ranges use a common intensity scale | maxval 15 vs normalized copy | MSE=MAE=0, perfect, SSIM=1, black diff | MSE 0.00 MAE 0.00 SSIM 1.000 | PASS |
| T112 | regression | Experiment seeds can be entered and replayed | 5%, seed 20261128 and overflow | exact noise and seed, overflow rejected | saltpepper 0.05 20261128 checks=1 | PASS |
| T113 | regression | Parameter-specific percentage units | contrast 2% 98%, gamma 30% | 2 and 98, gamma rejected | 2.00 98.00 checks=1 | PASS |
| T114 | regression | Tiny positive sigma is a unit impulse | 3x3 sigma 1e-200 | unchanged | equal=1 | PASS |
| T115 | lab | Sliding histogram equals sorting | 31x17, 3x3, 1x1, odd K=3..15 | 21 identical image pairs | 21 identical | PASS |
| T116 | lab | Adaptive median replaces impulses and keeps valid centre | [1 2 3 / 4 X 6 / 7 8 9], X=255 then 8 | centre=6 then 8 | 6 then 8 | PASS |
| T117 | lab | Adaptive window expands if the median is an extreme | 5 black samples in central 3x3, background 80 | median 0 at limit 3, 80 at limit 5 | 0 then 80 | PASS |
| T118 | lab | Invalid median sizes | amedian 4, median_fast 17 | both rejected | rejected=1 1 | PASS |
| T119 | lab | All results share the same noisy input | 20% seed 20261128 | six exact images and MSEs | matched=6 | PASS |
| T120 | lab | CSV comparison handles write errors | valid file then impossible path | contains both new filters, error returned | checks=1 | PASS |
| T121 | lab | Lab Apply is a single undo action | noise + amedian 7, undo, redo | two replay lines, identical preview | checks=1 | PASS |
| T122 | lab | Pipeline changes and disabled step export | edit, move, toggle, delete, 153/154-byte steps | exact replay, reject truncation | checks=1 equal=1 | PASS |
| T123 | lab | Invalid downstream crop rolls back edit | replace filter by reduction before crop | current, undo and redo intact | checks=1 | PASS |
| T124 | lab | Full history ownership transfer | 40 negatives, undo/redo 32 times | 32 undo, zero redo | undo=32 redo=0 | PASS |
| T125 | lab | Canny stage previews match final detector | sigma 1.4, low 10 high 25 | five stages and equal final | checks=1, edges=69 | PASS |
| T126 | lab | Rotation-invariant LBP comparison | 31x17 rotated 90 | L1 and chi-square zero | 0.000000 0.000000 | PASS |
| T127 | lab | Invalid previews return no partial data | equal thresholds, 1x1 B, 101% noise | all rejected | checks=1 | PASS |
| T128 | file I/O | Embedded NUL does not terminate a pixel early | P2 pixel 12 NUL x7 | reject as malformed | malformed pixel value '12' at row 0, column 0 | PASS |
| T129 | session | Replay after saving over the source | negative, overwrite input, export, replay twice | both replays reproduce the negative | equal=1 | PASS |
| T130 | lab | Pixel explanation | 3x3, row-major 0 to 8, centre, sigma 1 | sum 36, median and Gaussian 4, Gx 2 Gy 6 | sum 36 median 4 Gaussian 4.0000 Gx 2.0 Gy 6.0 | PASS |
| T131 | lab | Pixel borders | 0..8 at upper left and x=3 | replicated sum 12, median 1, reject x=3 | checks=1 | PASS |
| T132 | lab | Region statistics and comparison | [4 5,7 8] vs same crop | mean 6, four pixels, no edges, perfect match | mean 6.0, count 4, edges 0.0%, perfect 1 | PASS |
| T133 | lab | Region boundaries | single pixel with mismatched reference, then invalid crop | no comparison, invalid crop rejected | checks=1 | PASS |
| T134 | lab | Hysteresis advances one layer at a time | strong, three weak, gap, isolated weak | first layer reaches 2, final 4, isolated excluded | final count 4 | PASS |
| T135 | lab | Tracking matches production Canny | scene, sigma 1.4, 10/25 | identical edge mask | equal=1, reached 1989 | PASS |
| T136 | lab | Trial uses selected seed and Gaussian | 20%, seed 13, 5x5 sigma 1 | matches direct noise and filtering | equal=1 | PASS |
| T137 | experiment | Same filename in two folders | one/image.pgm and two/image.pgm | separate labels and files | checks=1 | PASS |
| T138 | experiment | Perfect PSNR statistics | two perfect trials | inf, no finite SD or paired verdict | checks=1 | PASS |
| T139 | memory | Sequential allocation failures in Canny and history | fail each allocation in turn with undo and redo pending | each failure reports an error and leaves session intact, then succeeds | 17 failures, checks=1 | PASS |
| T140 | memory | Load failures preserve current image | fail image, clone and log allocations | all six errors preserve the previous session | checks=1 | PASS |
