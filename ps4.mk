# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The PS4's frontend (docs/Frontends.md, docs/PS4.md): the judge, the libc family and the clocks, as
# every frontend compiles them (source/portable.txt), with ps4/'s own, into amberlith.elf with the
# OpenOrbis PS4 Toolchain, in C23, then eboot.bin, the fake-signed program a console with homebrew
# enabled and an emulator start.
#   make -f ps4.mk             with OO_PS4_TOOLCHAIN set, as OpenOrbis's release says, and a clang
#                              and an ld.lld of LLVM 18 or newer on the PATH (or CC= and LD=)

ifeq ($(strip $(OO_PS4_TOOLCHAIN)),)
$(error Set OO_PS4_TOOLCHAIN first, e.g. export OO_PS4_TOOLCHAIN=/opt/OpenOrbis/PS4Toolchain)
endif

BUILD   := build-ps4
TARGET  := $(BUILD)/eboot.bin
# clang and ld.lld unless the command line names others: make's own cc and ld build for this machine
ifeq ($(origin CC),default)
CC      := clang
endif
ifeq ($(origin LD),default)
LD      := ld.lld
endif
TOOLS   := $(OO_PS4_TOOLCHAIN)/bin/linux

# The version and the build as the console's Makefile names them (docs/Versions.md)
APP_VERSION := $(strip $(shell cat VERSION))
APP_BUILD   := $(strip $(shell git describe --tags --match 'v[0-9]*' --always --dirty 2>/dev/null || echo unknown))
APP_HASH    := $(strip $(shell git describe --always --dirty --abbrev=7 --exclude='*' 2>/dev/null || echo unknown))

# The console's Jaguar cores, as OpenOrbis's samples build every program: FreeBSD's ABI, position
# independent, unwind tables
ARCH    := --target=x86_64-pc-freebsd12-elf -march=btver2 -fPIC -funwind-tables
SOURCES := $(shell grep -v '^\#' source/portable.txt) ps4/platform_ps4.c ps4/frontend.c
OBJECTS := $(patsubst %.c,$(BUILD)/%.o,$(SOURCES))
# OpenOrbis's headers (its musl) as the system's: C23 holds this program's code, not theirs. Each
# function and object in a section of its own, so the link keeps only what the PS4's steps reach.
CFLAGS  := -std=c23 -O2 -g -DAMBERLITH_PS4 -Wall -Wextra -Werror -Wno-unused-parameter -MMD -MP $(ARCH) \
           -ffunction-sections -fdata-sections \
           -Isource -Ips4 -isysroot $(OO_PS4_TOOLCHAIN) -isystem $(OO_PS4_TOOLCHAIN)/include \
           -DAMBERLITH_VERSION='"$(APP_VERSION)"' -DAMBERLITH_BUILD='"$(APP_BUILD)"' \
           -DAMBERLITH_HASH='"$(APP_HASH)"'
# OpenOrbis's link: its script, a position-independent executable, its C library (musl, over
# libkernel's calls) and libkernel's stub, whose functions the system binds by NID
LDFLAGS := -m elf_x86_64 -pie --script $(OO_PS4_TOOLCHAIN)/link.x --eh-frame-hdr --gc-sections \
           -Map $(BUILD)/amberlith.map -L$(OO_PS4_TOOLCHAIN)/lib
LIBS    := -lc -lkernel $(OO_PS4_TOOLCHAIN)/lib/crt1.o

.PHONY: all elf clean
all: $(TARGET)
elf: $(BUILD)/amberlith.elf
# A recipe that fails leaves no target behind
.DELETE_ON_ERROR:

# An object again when this file changes its flags
$(BUILD)/%.o: %.c ps4.mk
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/amberlith.elf: $(OBJECTS)
	$(LD) $(LDFLAGS) $^ $(LIBS) -o $@

# OpenOrbis's own ELF, which the system loads, as a fake-signed program with the program authority
# ID its samples give a homebrew program
$(TARGET): $(BUILD)/amberlith.elf
	$(TOOLS)/create-fself -in=$< -out=$(BUILD)/amberlith.oelf --eboot $@ --paid 0x3800000000000011

clean:
	rm -rf $(BUILD)

-include $(OBJECTS:.o=.d)
