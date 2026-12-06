# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The PS1's frontend (docs/Frontends.md, docs/PS1.md): the report alone, with the judge's selfcheck, the
# libc family's references and the libc suite, as every frontend compiles them (source/portable.txt),
# with ps1/'s own, into amberlith.exe, a PS-X EXE, in C23 with newlib.
#   make -f ps1.mk             with PS1_TOOLCHAIN set to what tools/ps1-toolchain.sh built

ifeq ($(strip $(PS1_TOOLCHAIN)),)
$(error Set PS1_TOOLCHAIN first, to the folder tools/ps1-toolchain.sh built, e.g. export PS1_TOOLCHAIN=/opt/ps1-toolchain)
endif

BUILD   := build-ps1
TARGET  := $(BUILD)/amberlith.exe
CC      := $(PS1_TOOLCHAIN)/bin/mipsel-none-elf-gcc
NM      := $(PS1_TOOLCHAIN)/bin/mipsel-none-elf-nm
SIZE    := $(PS1_TOOLCHAIN)/bin/mipsel-none-elf-size

# The version and the build as the console's Makefile names them (docs/Versions.md)
APP_VERSION := $(strip $(shell cat VERSION))
APP_BUILD   := $(strip $(shell git describe --tags --match 'v[0-9]*' --always --dirty 2>/dev/null || echo unknown))
APP_HASH    := $(strip $(shell git describe --always --dirty --abbrev=7 --exclude='*' 2>/dev/null || echo unknown))

# The R3000A: MIPS I with no floating-point unit, so float and double are GCC's software; no small-data
# block (ps1/exe.ld), each function and object in a section of its own, so the link keeps only what
# the PS1's steps reach
ARCH    := -march=r3000 -mtune=r3000 -msoft-float -mno-abicalls -fno-pic -G0 \
           -ffunction-sections -fdata-sections
SOURCES := $(shell grep -v '^\#' source/portable.txt) ps1/platform_ps1.c ps1/frontend.c ps1/posix.c \
           $(wildcard ps1/ps1tests/*.c) $(wildcard ps1/ps1bios/*.c) \
           $(wildcard ps1/ps1cd/*.c) $(wildcard ps1/ps1cycles/*.c) $(wildcard ps1/ps1card/*.c)
OBJECTS := $(patsubst %.c,$(BUILD)/%.o,$(SOURCES)) $(BUILD)/ps1/start.o \
           $(patsubst %.S,$(BUILD)/%.o,$(wildcard ps1/ps1tests/*.S) $(wildcard ps1/ps1bios/*.S) \
           $(wildcard ps1/ps1cycles/*.S) $(wildcard ps1/ps1card/*.S))
# ps1/include gives what newlib leaves to a system and the engine includes (folders, sockets); the
# POSIX feature words open the declarations newlib keeps behind them, the clock and the threads the
# libc suite's system half names, whose calls fail on the PS1 with ENOSYS (ps1/posix.c). The baseline
# keeps 16 timed cases, as the GBA's: the PS1 writes no baseline file, and its steps time nothing.
CFLAGS  := -std=gnu23 -O2 -g -Wall -Wextra -Werror -Wno-unused-parameter -MMD -MP $(ARCH) \
           -DBASELINE_CASES_MAX=16u -D_POSIX_TIMERS -D_POSIX_MONOTONIC_CLOCK -D_POSIX_THREADS \
           -Isource -Ips1 -Ips1/include \
           -DAMBERLITH_VERSION='"$(APP_VERSION)"' -DAMBERLITH_BUILD='"$(APP_BUILD)"' \
           -DAMBERLITH_HASH='"$(APP_HASH)"'
LDFLAGS := $(ARCH) -nostartfiles -T ps1/exe.ld -Wl,--gc-sections -Wl,-Map,$(BUILD)/amberlith.map
LIBS    := -Wl,--start-group -lc -lm -lgcc -Wl,--end-group

.PHONY: all clean disc
all: $(TARGET)
disc: $(BUILD)/disc/amberlith.cue
# A recipe that fails leaves no target behind: an ELF past the PS1's memory is not kept
.DELETE_ON_ERROR:

# The console's outputs the ported programs are judged against, which the assembler takes whole
$(BUILD)/ps1/ps1tests/programs.o: $(wildcard ps1/ps1tests/expected/*/*.log)

# An object again when this file changes its flags
$(BUILD)/%.o: %.c ps1.mk
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: %.S ps1.mk
	@mkdir -p $(dir $@)
	$(CC) $(ARCH) -c $< -o $@

# ps1/exe.ld holds the program below the stack's 64 KiB; the link is held to leave the heap at least
# FITS bytes between the program's end and the stack, and says what each part takes of the 2 MiB
FITS := 65536
$(BUILD)/amberlith.elf: $(OBJECTS) ps1/exe.ld
	$(CC) $(LDFLAGS) $(OBJECTS) $(LIBS) -o $@
	@$(SIZE) -A $@ | awk '$$1 ~ /^\.(text|rodata|data|bss)$$/ { printf "ps1.mk: %s %d bytes\n", $$1, $$2 }'
	@$(NM) $@ > $(BUILD)/amberlith.symbols; \
	at() { echo $$((0x$$(awk -v s=$$1 '$$3 == s { print $$1 }' $(BUILD)/amberlith.symbols))); }; \
	heap=$$(( $$(at __stack_bottom) - $$(at __heap_start) )); \
	echo "ps1.mk: the heap has $$heap bytes between the program and the stack, of the $(FITS) it needs"; \
	[ $$heap -ge $(FITS) ] || { echo "ps1.mk: the heap's $$heap bytes are under $(FITS)" >&2; exit 1; }

# The PS-X EXE the BIOS loads: its header, then the program from 0x80010000
$(TARGET): $(BUILD)/amberlith.elf tools/ps1-exe.py
	python3 tools/ps1-exe.py $< $@

# The program on a disc (docs/PS1.md, "Its disc"): a CUE and a BIN of raw 2352-byte sectors holding the program as
# AMBERLIT.EXE, a name of eight and three, and the SYSTEM.CNF whose BOOT the BIOS starts it by, system and
# application PLAYSTATION. mkpsxiso writes them (tools/mkpsxiso.sh), the files' dates the commit's. No licence data
# is on it: a console's own drive asks for it, an emulator does not
MKPSXISO   ?= mkpsxiso
DISC_STAMP := $(strip $(shell TZ=UTC0 git log -1 --date=format-local:%Y%m%d%H%M%S --format=%cd 2>/dev/null || \
                 echo 19700101000000))
$(BUILD)/disc/amberlith.cue: $(TARGET) ps1.mk
	rm -rf $(BUILD)/disc
	mkdir -p $(BUILD)/disc
	cp $< $(BUILD)/disc/AMBERLIT.EXE
	printf 'BOOT = cdrom:\\AMBERLIT.EXE;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFFF0\r\n' > $(BUILD)/disc/SYSTEM.CNF
	printf '%s\n' '<?xml version="1.0" encoding="UTF-8"?>' \
		'<iso_project image_name="amberlith.bin" cue_sheet="amberlith.cue">' '<track type="data">' \
		'<identifiers system="PLAYSTATION" application="PLAYSTATION" volume="AMBERLITH" volume_set="AMBERLITH"' \
		' publisher="AMBERLITH" data_preparer="MKPSXISO"/>' '<directory_tree>' \
		'<file name="SYSTEM.CNF" source="SYSTEM.CNF" date="$(DISC_STAMP)"/>' \
		'<file name="AMBERLIT.EXE" source="AMBERLIT.EXE" date="$(DISC_STAMP)"/>' \
		'</directory_tree>' '</track>' '</iso_project>' > $(BUILD)/disc/amberlith.xml
	cd $(BUILD)/disc && $(MKPSXISO) -y -q amberlith.xml

clean:
	rm -rf $(BUILD)

-include $(OBJECTS:.o=.d)
