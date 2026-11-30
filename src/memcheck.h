/*
 * memcheck.h - Optional memory-leak and heap-corruption check.
 *
 * Built only with   build.bat memcheck   (MSVC debug CRT, IMGPROC_MEMCHECK
 * defined). memcheck_begin() takes a snapshot of the heap; when the
 * program exits, every block allocated afterwards that was not freed is
 * reported, and the debug heap's guard bytes are checked for buffer
 * overruns. A single summary line starting with "MEMCHECK" is printed.
 * In normal builds both functions do nothing.
 */
#ifndef MEMCHECK_H
#define MEMCHECK_H

/* Start leak tracking for the program called `name`. */
void memcheck_begin(const char *name);

/* 1 if this build performs memory checking. */
int memcheck_enabled(void);

#endif
