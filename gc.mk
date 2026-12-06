# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The GameCube's frontend (docs/Frontends.md, docs/GameCube.md): the report alone, with the judge's
# selfcheck, the libc and clocks families' references and their suites, as every frontend compiles
# them (source/portable.txt), with gc/'s own, into amberlith.dol, in C23 with GNU's extensions
# (libogc's headers use them).
#   make -f gc.mk              with DEVKITPRO set, as devkitPro's installer and its container set it

ifeq ($(strip $(DEVKITPRO)),)
$(error Set DEVKITPRO first, e.g. export DEVKITPRO=/opt/devkitpro)
endif

BUILD     := build-gc
TARGET    := $(BUILD)/amberlith.dol
DEVKITPPC ?= $(DEVKITPRO)/devkitPPC
CC        := $(DEVKITPPC)/bin/powerpc-eabi-gcc
SIZE      := $(DEVKITPPC)/bin/powerpc-eabi-size
LIBOGC    := $(DEVKITPRO)/libogc
ELF2DOL   := $(DEVKITPRO)/tools/bin/elf2dol

# The version and the build as the console's Makefile names them (docs/Versions.md)
APP_VERSION := $(strip $(shell cat VERSION))
APP_BUILD   := $(strip $(shell git describe --tags --match 'v[0-9]*' --always --dirty 2>/dev/null || echo unknown))
APP_HASH    := $(strip $(shell git describe --always --dirty --abbrev=7 --exclude='*' 2>/dev/null || echo unknown))

# The Gekko, as devkitPPC's gamecube_rules builds for it: a 750 with its paired singles, the EABI,
# hardware floating point
ARCH    := -DGEKKO -mogc -mcpu=750 -meabi -mhard-float
SOURCES := $(shell grep -v '^\#' source/portable.txt) gc/platform_gc.c gc/frontend.c gc/gccpu/gccpu.c gc/gcoea/gcoea.c gc/gchw/gchw.c gc/gcgx/gcgx.c
OBJECTS := $(patsubst %.c,$(BUILD)/%.o,$(SOURCES))
# libogc's headers as the system's: C23 holds this program's code, not theirs. Each function and
# object in a section of its own, so the link keeps only what the GameCube's steps reach.
CFLAGS  := -std=gnu23 -O2 -g -Wall -Wextra -Werror -Wno-unused-parameter -MMD -MP $(ARCH) \
           -ffunction-sections -fdata-sections \
           -Isource -Igc -isystem $(LIBOGC)/include \
           -DAMBERLITH_VERSION='"$(APP_VERSION)"' -DAMBERLITH_BUILD='"$(APP_BUILD)"' \
           -DAMBERLITH_HASH='"$(APP_HASH)"'
LDFLAGS := -g $(ARCH) -Wl,-Map,$(BUILD)/amberlith.map -Wl,--gc-sections -L$(LIBOGC)/lib/cube
LIBS    := -logc -lm

.PHONY: all clean
all: $(TARGET)
# A recipe that fails leaves no target behind
.DELETE_ON_ERROR:

# An object again when this file changes its flags
$(BUILD)/%.o: %.c gc.mk
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/amberlith.elf: $(OBJECTS)
	$(CC) $(LDFLAGS) $^ $(LIBS) -o $@
	@$(SIZE) $@

# The file padded to a multiple of 32 bytes: a loader reads each section in whole 32-byte lines, as
# the console's apploader does, and refuses a DOL whose last section's would end past the file
$(TARGET): $(BUILD)/amberlith.elf
	$(ELF2DOL) $< $@
	truncate -s %32 $@

clean:
	rm -rf $(BUILD)

-include $(OBJECTS:.o=.d)
