# Makefile - build with gcc or clang (Linux, macOS, MinGW/MSYS2 on Windows)
#   make            build imgproc and test_runner
#   make test       build and run the unit tests
#   make experiment run the noise-removal experiment (results/)
#   make asan       AddressSanitizer + UBSan build, runs the tests and scenarios
#   make clean

CC      ?= gcc
CFLAGS  ?= -std=c99 -Wall -Wextra -Wpedantic -Wshadow -O2
CPPFLAGS = -Isrc
LDLIBS   = -lm

ifeq ($(OS),Windows_NT)
    LDLIBS += -luser32 -lgdi32
    EXE = .exe
endif

MODULES = src/util.c src/image.c src/image_io.c src/transform.c src/intensity.c \
          src/filter.c src/edge.c src/lbp.c src/noise.c src/metrics.c src/history.c \
          src/ops.c src/session.c src/script.c src/samples.c src/experiment.c \
          src/viewer.c src/ui.c src/memcheck.c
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

clean:
	rm -rf src/*.o tests/*.o imgproc$(EXE) test_runner$(EXE) build

.PHONY: all test experiment asan clean
