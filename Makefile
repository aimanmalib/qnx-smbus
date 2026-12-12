# SPDX-License-Identifier: Apache-2.0
# Host build: the portable protocol core as a shared library for the Python
# unit tests. The QNX driver is built on the target (scripts/build-qnx.sh)
# or with qcc from an SDP installation (Makefile.qnx).

CC      ?= cc
CFLAGS  ?= -O2
CFLAGS  += -std=c11 -Wall -Wextra -Werror -fPIC -pthread
BUILD   := build/host

CORE_SRC := $(wildcard src/core/*.c)
SIM_SRC  := $(wildcard tests/sim/*.c)
LIB      := $(BUILD)/libsmbcore.so

.PHONY: all test-lib test gallery clean

all: test-lib

test-lib: $(LIB)

$(LIB): $(CORE_SRC) $(SIM_SRC) $(wildcard src/core/*.h) $(wildcard tests/sim/*.h)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -Isrc/core -Itests/sim -shared -o $@ $(CORE_SRC) $(SIM_SRC)

test: test-lib
	python3 -m unittest discover -s tests -t . -v

# Devpost gallery PNGs (needs Playwright with Chromium); tests use --html-only and --check
gallery:
	python3 scripts/gallery.py

clean:
	rm -rf build
