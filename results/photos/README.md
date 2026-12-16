# Supplementary study · photographs and median speed

Run `imgproc --photo-study build/photo-replay` from the project root. The program writes
`plan.txt` before collecting any data. See the [photograph credits](../../data/photos/README.md).
The required experiment in the parent folder remains separate.

## Does an adaptive window preserve edges?

The prediction was lower mean edge MSE than the 5×5 median on each photograph at 20% noise.
Each pair uses exactly the same noisy input. The mask uses clean-image Sobel magnitude ≥20.
The table gives means over ten paired seeds per cell. M denotes a fixed 5×5 median.
A starts at 3×3 and can grow to 7×7. Lower MSE and higher PSNR indicate better fidelity.

| Image | Noise | Edge MSE M | Edge MSE A | MSE M | MSE A | dB M | dB A |
|---|---:|---:|---:|---:|---:|---:|---:|
| camera | 5% | 388.21 | 71.63 | 106.76 | 28.14 | 27.85 | 33.64 |
| camera | 10% | 414.51 | 90.25 | 111.97 | 30.99 | 27.64 | 33.22 |
| camera | 20% | 477.43 | 149.88 | 124.93 | 42.41 | 27.16 | 31.86 |
| camera | 30% | 569.68 | 237.43 | 145.57 | 60.97 | 26.50 | 30.28 |
| camera | 40% | 695.54 | 347.46 | 189.99 | 85.67 | 25.34 | 28.80 |
| clock_motion | 5% | 36.87 | 7.12 | 1.90 | 0.70 | 45.35 | 49.68 |
| clock_motion | 10% | 54.78 | 13.95 | 2.05 | 0.74 | 45.03 | 49.45 |
| clock_motion | 20% | 97.55 | 41.51 | 2.67 | 0.96 | 43.89 | 48.30 |
| clock_motion | 30% | 171.96 | 88.39 | 4.89 | 1.52 | 41.31 | 46.32 |
| clock_motion | 40% | 259.44 | 148.18 | 21.56 | 2.90 | 34.85 | 43.62 |
| astronaut | 5% | 364.23 | 48.42 | 102.73 | 16.17 | 28.01 | 36.04 |
| astronaut | 10% | 394.76 | 69.77 | 109.94 | 21.04 | 27.72 | 34.90 |
| astronaut | 20% | 477.11 | 138.07 | 129.69 | 37.33 | 27.00 | 32.41 |
| astronaut | 30% | 586.28 | 235.12 | 157.56 | 60.91 | 26.16 | 30.29 |
| astronaut | 40% | 759.63 | 361.74 | 216.88 | 92.69 | 24.77 | 28.46 |

At 20% the adaptive filter reduced the mean edge error on all three photographs, supporting
the prediction. Increasing the density to 40% raised adaptive edge error on all three.
The clean reference keeps the original blur in the clock photograph. The comparison measures
recovery of that photograph, including its blur. Three scenes and repeated noise seeds give
limited evidence for other kinds of photographs.

The raw file contains 3 photographs × 5 densities × 10 seeds × 6 filter outputs. It includes
both mean filters, both fixed medians, adaptive median and the equivalent fast median.
Each time is one filter invocation. SSIM and CSV writing are outside the timed interval.

## Does the sliding histogram preserve the median?

All 27 pairs in `speed.csv` agreed pixel for pixel, as did the 150 comparisons at K=5 in
the photographic experiment. Each time below is the mean of three trials on the same clean
camera image resized to a square. The speed ratio divides mean sorting time by mean histogram
time. The sorting filter always ran first. Cache effects, machine load and build options affect
these timings. The ratio is descriptive for this run.

| Side (px) | K | Sort (ms) | Histogram (ms) | Speed ratio |
|---:|---:|---:|---:|---:|
| 128 | 3 | 1.28 | 0.45 | 2.9x |
| 128 | 5 | 3.95 | 0.52 | 7.7x |
| 128 | 9 | 18.37 | 0.67 | 27.5x |
| 256 | 3 | 4.97 | 1.84 | 2.7x |
| 256 | 5 | 16.11 | 2.07 | 7.8x |
| 256 | 9 | 72.48 | 2.71 | 26.7x |
| 512 | 3 | 20.27 | 6.94 | 2.9x |
| 512 | 5 | 68.51 | 8.27 | 8.3x |
| 512 | 9 | 302.73 | 10.40 | 29.1x |
