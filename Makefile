# Makefile - build with gcc or clang (Linux, macOS, MinGW/MSYS2 on Windows)
#   make            build imgproc and test_runner
#   make test       build and run the unit tests
#   make experiment run the noise-removal experiment (results/)
#   make asan       AddressSanitizer + UBSan build, runs the tests and scenarios
#   make coverage   line coverage (gcov) of all tests and scenarios, per source file
#   make clean

CC      ?= gcc
CFLAGS  ?= -std=c99 -Wall -Wextra -Wpedantic -Wshadow -O2
CPPFLAGS = -Isrc
LDLIBS   = -lm

ifeq ($(OS),Windows_NT)
    LDLIBS += -luser32 -lgdi32 -lcomdlg32 -lcomctl32
    EXE = .exe
endif

MODULES = src/util.c src/image.c src/image_io.c src/transform.c src/intensity.c \
          src/filter.c src/edge.c src/lbp.c src/noise.c src/metrics.c src/history.c \
          src/ops.c src/session.c src/script.c src/samples.c src/experiment.c \
          src/viewer.c src/input.c src/ui.c src/stats.c src/memcheck.c src/gui.c src/lab.c src/lab_window.c
OBJS    = $(MODULES:.c=.o)
HEADERS = $(wildcard src/*.h)

all: imgproc$(EXE) test_runner$(EXE)

imgproc$(EXE): $(OBJS) src/main.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

test_runner$(EXE): $(OBJS) tests/test_main.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

%.o: %.c $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

test: test_runner$(EXE)
	./test_runner$(EXE)

experiment: imgproc$(EXE)
	./imgproc$(EXE) --experiment results

# Memory errors and leaks (LeakSanitizer is part of ASan on Linux; on macOS
# use 'leaks' or valgrind). Builds separate binaries in build/asan/.
ASAN_FLAGS = -std=c99 -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
asan:
	mkdir -p build/asan
	$(CC) $(ASAN_FLAGS) $(CPPFLAGS) -o build/asan/imgproc $(MODULES) src/main.c $(LDLIBS)
	$(CC) $(ASAN_FLAGS) $(CPPFLAGS) -o build/asan/test_runner $(MODULES) tests/test_main.c $(LDLIBS)
	./build/asan/test_runner --imgproc build/asan/imgproc
	./build/asan/imgproc --script scripts/demo_pipeline.txt > build/asan/script.log
	! ./build/asan/imgproc --script tests/data/failing_script.txt > build/asan/failing_script.log
	./build/asan/imgproc --experiment build/asan/results > build/asan/experiment.log

# Line coverage: every object is built once with --coverage and linked into
# both programs, so the counts of the unit tests, the end-to-end menu tests,
# a script run and the experiment add up in the same .gcda files.
COV_DIR   = build/coverage
COV_FLAGS = -std=c99 -O0 -g --coverage
COV_OBJS  = $(patsubst %.c,$(COV_DIR)/%.o,$(MODULES))
$(COV_DIR)/%.o: %.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(COV_FLAGS) $(CPPFLAGS) -c -o $@ $<
coverage: $(COV_OBJS) $(COV_DIR)/src/main.o $(COV_DIR)/tests/test_main.o
	rm -f $(COV_DIR)/src/*.gcda $(COV_DIR)/tests/*.gcda
	$(CC) $(COV_FLAGS) -o $(COV_DIR)/imgproc $(COV_OBJS) $(COV_DIR)/src/main.o $(LDLIBS)
	$(CC) $(COV_FLAGS) -o $(COV_DIR)/test_runner $(COV_OBJS) $(COV_DIR)/tests/test_main.o $(LDLIBS)
	./$(COV_DIR)/test_runner --imgproc $(COV_DIR)/imgproc > $(COV_DIR)/tests.log
	./$(COV_DIR)/imgproc --script scripts/demo_pipeline.txt > $(COV_DIR)/script.log
	./$(COV_DIR)/imgproc --experiment $(COV_DIR)/results > $(COV_DIR)/experiment.log
	gcov -n -o $(COV_DIR)/src $(MODULES) > $(COV_DIR)/gcov.txt
	python3 tools/coverage_summary.py $(COV_DIR)/gcov.txt > $(COV_DIR)/coverage.md
	cat $(COV_DIR)/coverage.md

clean:
	rm -rf src/*.o tests/*.o imgproc$(EXE) test_runner$(EXE) build

.PHONY: all test experiment asan coverage clean
