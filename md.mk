# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The Sega Mega Drive / Genesis frontend: standalone 68000 ROM running the
# Amberlith MD hardware suites (md_cpu, md_vdp, md_z80, md_sound, md_io) and
# writing JSONL verdicts into the AMBRLOG1 32 KiB SRAM ring buffer.
#
#   make -f md.mk                                   (uses m68k-elf-gcc by default)
#   make -f md.mk M68K_PREFIX=/path/to/m68k-linux-  (any freestanding m68k GCC)

M68K_PREFIX ?= m68k-elf-
CC          := $(M68K_PREFIX)gcc
OBJCOPY     := $(M68K_PREFIX)objcopy
SIZE        := $(M68K_PREFIX)size

BUILD       := build-md
TARGET      := $(BUILD)/amberlith.md

APP_VERSION := $(strip $(shell cat VERSION))
APP_HASH    := $(strip $(shell git describe --always --dirty --abbrev=7 --exclude='*' 2>/dev/null || echo unknown))

CFLAGS      := -m68000 -mstrict-align -fno-store-merging -O2 -ffreestanding -nostdlib -std=gnu23 \
               -Wall -Wextra -Werror -Wno-unused-parameter \
               -Imd \
               -DAMBERLITH_VERSION='"$(APP_VERSION)"' \
               -DAMBERLITH_HASH='"$(APP_HASH)"'
ASFLAGS     := -m68000 -ffreestanding
LDFLAGS     := -m68000 -nostdlib -T md/md.ld -Wl,-Map,$(BUILD)/amberlith.map

OBJS        := $(BUILD)/crt0.o $(BUILD)/platform_md.o $(BUILD)/suites.o $(BUILD)/frontend.o

.PHONY: all clean
all: $(TARGET)
.DELETE_ON_ERROR:

$(BUILD)/crt0.o: md/crt0.S md.mk
	@mkdir -p $(BUILD)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD)/%.o: md/%.c md/md_io.h md.mk
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/amberlith.elf: $(OBJS) md/md.ld
	$(CC) $(LDFLAGS) $(OBJS) -o $@
	@$(SIZE) $@

$(TARGET): $(BUILD)/amberlith.elf
	$(OBJCOPY) -O binary $< $@
	@sz=$$(stat -c %s $@); echo "md.mk: wrote $@ ($$sz bytes)"

clean:
	rm -rf $(BUILD)
