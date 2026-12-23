# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The Dreamcast frontend (docs/Frontends.md, docs/Dreamcast.md): standalone
# SH-4 little-endian ELF and raw binary loaded at 0x8C010000, running the
# Dreamcast hardware suites (dc_cpu, dc_fpu, dc_mmu, dc_pvr, dc_aica, dc_maple,
# dc_gdrom) and writing JSONL verdicts to both the SH-4 SCIF serial port and the
# AMBRLOG1 64 KiB uncached RAM ring buffer at 0xACFF0000.
#
#   make -f dc.mk                                     (uses sh4-elf-gcc by default)
#   make -f dc.mk DC_TOOLCHAIN=/opt/dc-toolchain      (from tools/dc-toolchain.sh)
#   make -f dc.mk SH4_PREFIX=sh-elf-                  (any freestanding SH-4 GCC)

ifdef DC_TOOLCHAIN
SH4_PREFIX ?= $(DC_TOOLCHAIN)/bin/sh4-elf-
else
SH4_PREFIX ?= sh4-elf-
endif

CC          := $(SH4_PREFIX)gcc
OBJCOPY     := $(SH4_PREFIX)objcopy
NM          := $(SH4_PREFIX)nm
SIZE        := $(SH4_PREFIX)size

BUILD       := build-dc
ELF         := $(BUILD)/amberlith.elf
TARGET      := $(BUILD)/amberlith.bin

APP_VERSION := $(strip $(shell cat VERSION))
APP_BUILD   := $(strip $(shell git describe --tags --match 'v[0-9]*' --always --dirty 2>/dev/null || echo unknown))
APP_HASH    := $(strip $(shell git describe --always --dirty --abbrev=7 --exclude='*' 2>/dev/null || echo unknown))

ARCH        := -ml -m4-single-only -ffunction-sections -fdata-sections
SOURCES     := dc/platform_dc.c dc/frontend.c \
               dc/dc_cpu.c dc/dc_fpu.c dc/dc_mmu.c \
               dc/dc_pvr.c dc/dc_aica.c dc/dc_maple.c dc/dc_gdrom.c
OBJS        := $(BUILD)/dc/crt0.o $(patsubst %.c,$(BUILD)/%.o,$(SOURCES))

CFLAGS      := -std=gnu23 -O2 -g -ffreestanding \
               -Wall -Wextra -Werror -Wno-unused-parameter -MMD -MP $(ARCH) \
               -Idc \
               -DAMBERLITH_VERSION='"$(APP_VERSION)"' \
               -DAMBERLITH_BUILD='"$(APP_BUILD)"' \
               -DAMBERLITH_HASH='"$(APP_HASH)"'
ASFLAGS     := $(ARCH) -ffreestanding
LDFLAGS     := $(ARCH) -nostdlib -T dc/dc.ld -Wl,--gc-sections -Wl,-Map,$(BUILD)/amberlith.map
LIBS        := -lgcc

.PHONY: all clean
all: $(TARGET)
.DELETE_ON_ERROR:

$(BUILD)/dc/crt0.o: dc/crt0.S dc.mk
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD)/%.o: %.c dc.mk
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

FITS := 65536
$(ELF): $(OBJS) dc/dc.ld
	$(CC) $(LDFLAGS) $(OBJS) $(LIBS) -o $@
	@$(SIZE) -A $@ | awk '$$1 ~ /^\.(text|vbr|rodata|data|bss)$$/ { printf "dc.mk: %s %d bytes\n", $$1, $$2 }'
	@$(NM) $@ > $(BUILD)/amberlith.symbols; \
	at() { echo $$((0x$$(awk -v s=$$1 '$$3 == s { print $$1 }' $(BUILD)/amberlith.symbols))); }; \
	headroom=$$(( $$(at __stack_bottom) - $$(at __bss_end) )); \
	echo "dc.mk: $$headroom bytes free between program and stack, of $(FITS) required"; \
	[ $$headroom -ge $(FITS) ] || { echo "dc.mk: headroom $$headroom bytes is under $(FITS)" >&2; exit 1; }

$(TARGET): $(ELF)
	$(OBJCOPY) -O binary $< $@
	@sz=$$(stat -c %s $@); echo "dc.mk: wrote $@ ($$sz bytes)"

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)
