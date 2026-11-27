# Makefile - build with gcc or clang (Linux, macOS, MinGW/MSYS2 on Windows)
#   make            build imgproc and test_runner
#   make test       build and run the unit tests
#   make experiment run the noise-removal experiment (results/)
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
          src/viewer.c src/ui.c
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

clean:
	rm -f src/*.o tests/*.o imgproc$(EXE) test_runner$(EXE)

.PHONY: all test experiment clean
