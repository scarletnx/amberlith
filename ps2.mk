# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The PS2's frontend (docs/Frontends.md, docs/PS2.md): the engine and the libc family's cases, as
# every frontend compiles them (source/portable.txt), with ps2/'s own, into an EE program in C23:
# amberlith.elf, which an emulator boots and a console starts from a launcher.
#   make -f ps2.mk             with PS2SDK set, as ps2dev's release sets it

ifeq ($(strip $(PS2SDK)),)
$(error Set PS2SDK first, e.g. export PS2DEV=/usr/local/ps2dev PS2SDK=$$PS2DEV/ps2sdk)
endif

PS2DEV  ?= $(PS2SDK)/..
BUILD   := build-ps2
CC      := $(PS2DEV)/ee/bin/mips64r5900el-ps2-elf-gcc
STRIP   := $(PS2DEV)/ee/bin/mips64r5900el-ps2-elf-strip

# The version and the build as the console's Makefile names them (docs/Versions.md)
APP_VERSION := $(strip $(shell cat VERSION))
APP_BUILD   := $(strip $(shell git describe --tags --match 'v[0-9]*' --always --dirty 2>/dev/null || echo unknown))
APP_HASH    := $(strip $(shell git describe --always --dirty --abbrev=7 --exclude='*' 2>/dev/null || echo unknown))

# The EE's R5900 as ps2sdk's rules build every program: no small-data section, which its link
# script has no room for
ARCH    := -G0 -ffunction-sections -fdata-sections
SOURCES := $(shell grep -v '^\#' source/portable.txt) ps2/platform_ps2.c ps2/frontend.c ps2/iop.c ps2/iopload.c \
           $(wildcard ps2/autotests/*.c ps2/autotests/cpu/*.c)
OBJECTS := $(patsubst %.c,$(BUILD)/%.o,$(SOURCES)) $(BUILD)/iop/amberlith_iop_irx.o
# ps2sdk's headers as the system's: C23 holds this program's code, not theirs
CFLAGS  := -std=gnu23 -O2 -g -Wall -Wextra -Werror -Wno-unused-parameter -MMD -MP $(ARCH) -D_EE \
           -Isource -Ips2 -isystem $(PS2SDK)/ee/include -isystem $(PS2SDK)/common/include \
           -DAMBERLITH_VERSION='"$(APP_VERSION)"' -DAMBERLITH_BUILD='"$(APP_BUILD)"' \
           -DAMBERLITH_HASH='"$(APP_HASH)"'
LDFLAGS := -T$(PS2SDK)/ee/startup/linkfile -L$(PS2SDK)/ee/lib -Wl,-zmax-page-size=128 \
           -Wl,--gc-sections -Wl,-Map,$(BUILD)/amberlith.map
LIBS    := -ldebug -lpatches -lm

# The IOP's test module (ps2/iop/), as ps2sdk's samples build one (samples/Makefile.iopglobal):
# ps2dev's IOP compiler, the R3000A with no floating-point unit, no small-data block, ps2sdk's
# import tables, a relocatable link turned into an IRX by iopfixup, then an array the EE's program
# holds (bin2c), which the iop step loads from its buffer
IOP_CC      := $(PS2DEV)/iop/bin/mipsel-none-elf-gcc
IOP_STRIP   := $(PS2DEV)/iop/bin/mipsel-none-elf-strip
IOP_CFLAGS  := -D_IOP -fno-builtin -G0 -Os -msoft-float -mno-explicit-relocs -std=gnu23 \
               -Ips2 -Ips2/iop -I$(PS2SDK)/iop/include -I$(PS2SDK)/common/include
IOP_OBJECTS := $(BUILD)/iop/imports.o $(BUILD)/iop/amberlith_iop.o

# ps2autotests' IOP programs (ps2/autotests/iop/, docs/Autotests.md "The port"): each a module of its
# own, as the suite built it, with at_iop.c's start around it and its folder's imports.lst, made an
# array as the test module is, at_iop_<folder>_<program>_irx
AT_IOP_PROGRAMS := cpu/alu cpu/branch cpu/branchdelay cpu/hilodelay cpu/lsu cpu/lsudelay cpu/muldiv
# The kernel area's, in the suite's order; a folder's *-common.c is linked into each of its modules
AT_IOP_PROGRAMS += kernel/eventflag/delete kernel/eventflag/poll kernel/interrupt/register \
                   kernel/interrupt/release kernel/libc/sprintf kernel/libc/strtok kernel/messagebox/poll \
                   kernel/messagebox/receive kernel/messagebox/send kernel/thread/cancelwakeup \
                   kernel/thread/create kernel/thread/delete kernel/thread/releasewait kernel/thread/stat \
                   kernel/vpool/create kernel/vpool/pallocate
AT_IOP_OBJECTS  := $(patsubst %,$(BUILD)/at-iop/%_irx.o,$(AT_IOP_PROGRAMS))
OBJECTS         += $(AT_IOP_OBJECTS)

.PHONY: all clean disc
all: $(BUILD)/AMBERLITH.ELF
disc: $(BUILD)/amberlith.iso

# The fractal's and the fluid demo's references round a multiply and the add after it apart, as
# their programs do; gcc in its GNU mode would fuse the two across statements, as the console's
# Makefile says for its own
$(BUILD)/source/fractalref.o: CFLAGS += -ffp-contract=off
$(BUILD)/source/demo_fluidref.o: CFLAGS += -ffp-contract=off

# The console's outputs the ported programs are judged against, which the assembler takes whole
$(BUILD)/ps2/autotests/programs.o: $(wildcard ps2/autotests/expected/*/*/*.expected)

# An object again when this file changes its flags
$(BUILD)/%.o: %.c ps2.mk
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/amberlith.elf: $(OBJECTS)
	$(CC) $(LDFLAGS) $^ $(LIBS) -o $@

$(BUILD)/iop/amberlith_iop.o: ps2/iop/amberlith_iop.c ps2/iop/irx_imports.h ps2/iop_protocol.h ps2.mk
	@mkdir -p $(dir $@)
	$(IOP_CC) $(IOP_CFLAGS) -Wall -Wextra -Werror -Wno-unused-parameter -c $< -o $@

# The import tables are ps2sdk's macros, written with GNU's old field designators: kept out of
# -Werror, and in the order the list gives them
$(BUILD)/iop/imports.o: ps2/iop/imports.lst ps2/iop/irx_imports.h ps2.mk
	@mkdir -p $(dir $@)
	{ printf '#include "irx_imports.h"\n'; cat $<; } > $(BUILD)/iop/build-imports.c
	$(IOP_CC) $(IOP_CFLAGS) -fno-toplevel-reorder -c $(BUILD)/iop/build-imports.c -o $@

$(BUILD)/iop/amberlith_iop.irx: $(IOP_OBJECTS) ps2.mk
	$(IOP_CC) -T$(PS2SDK)/iop/startup/linkfile -Os -nostdlib -o $(BUILD)/iop/amberlith_iop.elf \
		$(IOP_OBJECTS) -dc -r
	$(IOP_STRIP) --strip-unneeded --remove-section=.pdr --remove-section=.comment \
		--remove-section=.mdebug.abi32 --remove-section=.gnu.attributes \
		-o $(BUILD)/iop/amberlith_iop.stripped.elf $(BUILD)/iop/amberlith_iop.elf
	$(PS2SDK)/bin/iopfixup --rb --irx1 --allow-zero-text -o $@ $(BUILD)/iop/amberlith_iop.stripped.elf

$(BUILD)/iop/amberlith_iop_irx.c: $(BUILD)/iop/amberlith_iop.irx
	$(PS2SDK)/bin/bin2c $< $@ amberlith_iop_irx

# bin2c's array, its own flags: what it writes is ps2sdk's, not this program's
$(BUILD)/iop/amberlith_iop_irx.o: $(BUILD)/iop/amberlith_iop_irx.c
	$(CC) -G0 -O2 -c $< -o $@

# The suite's programs as it wrote them, its `const register u32` and its counts compared across
# signs too; each again when a header of its folder changes
.SECONDEXPANSION:
$(BUILD)/at-iop/%.o: ps2/autotests/iop/%.c ps2/autotests/iop/at_iop.h ps2/autotests/iop/at_imports.h \
                     $$(wildcard ps2/autotests/iop/$$(*D)/*.h) ps2.mk
	@mkdir -p $(dir $@)
	$(IOP_CC) $(IOP_CFLAGS) -Ips2/autotests/iop -Wall -Wextra -Werror -Wno-unused-parameter \
		-Wno-old-style-declaration -Wno-sign-compare -c $< -o $@

$(BUILD)/at-iop/%/imports.o: ps2/autotests/iop/%/imports.lst ps2/autotests/iop/at_imports.h ps2.mk
	@mkdir -p $(dir $@)
	{ printf '#include "at_imports.h"\n'; cat $<; } > $(BUILD)/at-iop/$*/build-imports.c
	$(IOP_CC) $(IOP_CFLAGS) -Ips2/autotests/iop -fno-toplevel-reorder -c $(BUILD)/at-iop/$*/build-imports.c -o $@

# A module: its program, at_iop.c's start, what its folder's programs share (its *-common.c, the
# suite's EXTRA_OBJS) and the folder's import tables
AT_IOP_COMMON = $(patsubst ps2/autotests/iop/%.c,$(BUILD)/at-iop/%.o,$(wildcard ps2/autotests/iop/$(1)/*-common.c))
$(BUILD)/at-iop/%.irx: $(BUILD)/at-iop/%.o $(BUILD)/at-iop/at_iop.o $$(call AT_IOP_COMMON,$$(*D)) \
                       $$(dir $$@)imports.o ps2.mk
	$(IOP_CC) -T$(PS2SDK)/iop/startup/linkfile -Os -nostdlib -o $(BUILD)/at-iop/$*.elf \
		$(BUILD)/at-iop/$*.o $(BUILD)/at-iop/at_iop.o $(call AT_IOP_COMMON,$(*D)) $(dir $@)imports.o -dc -r
	$(IOP_STRIP) --strip-unneeded --remove-section=.pdr --remove-section=.comment \
		--remove-section=.mdebug.abi32 --remove-section=.gnu.attributes \
		-o $(BUILD)/at-iop/$*.stripped.elf $(BUILD)/at-iop/$*.elf
	$(PS2SDK)/bin/iopfixup --rb --irx1 --allow-zero-text -o $@ $(BUILD)/at-iop/$*.stripped.elf

$(BUILD)/at-iop/%_irx.c: $(BUILD)/at-iop/%.irx
	$(PS2SDK)/bin/bin2c $< $@ at_iop_$(subst /,_,$*)_irx

$(BUILD)/at-iop/%_irx.o: $(BUILD)/at-iop/%_irx.c
	$(CC) -G0 -O2 -c $< -o $@

# The console's outputs the ported IOP programs are judged against
$(BUILD)/ps2/autotests/iop_programs.o: $(wildcard ps2/autotests/expected/*/iop/*.expected) \
                                       $(wildcard ps2/autotests/expected/kernel/iop/*/*.expected)

# What a launcher starts: the same program without its symbols
$(BUILD)/AMBERLITH.ELF: $(BUILD)/amberlith.elf
	$(STRIP) $< -o $@

# The program on a disc (docs/PS2.md, "Its disc"): an ISO 9660 image of 2048-byte sectors holding the program as
# AMBERLIT.ELF, a name of eight and three, and the SYSTEM.CNF whose BOOT2 the boot ROM starts it by. xorriso writes
# it, its dates the commit's, so a commit makes the same image again
XORRISO   ?= xorriso
DISC_DATE := $(strip $(shell git log -1 --format=%ct 2>/dev/null || echo 0))
$(BUILD)/amberlith.iso: $(BUILD)/AMBERLITH.ELF ps2.mk
	rm -rf $(BUILD)/disc
	mkdir -p $(BUILD)/disc
	cp $< $(BUILD)/disc/AMBERLIT.ELF
	printf 'BOOT2 = cdrom0:\\AMBERLIT.ELF;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n' > $(BUILD)/disc/SYSTEM.CNF
	touch -d @$(DISC_DATE) $(BUILD)/disc/AMBERLIT.ELF $(BUILD)/disc/SYSTEM.CNF
	SOURCE_DATE_EPOCH=$(DISC_DATE) $(XORRISO) -as mkisofs -quiet -iso-level 1 -V AMBERLITH -sysid PLAYSTATION \
		-o $@ $(BUILD)/disc/SYSTEM.CNF $(BUILD)/disc/AMBERLIT.ELF

clean:
	rm -rf $(BUILD)

-include $(OBJECTS:.o=.d)
