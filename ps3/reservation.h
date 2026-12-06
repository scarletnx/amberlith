// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

/// lwarx and stwcx. adding @p add to @p word until a store conditional takes -> how many failed:
/// the PPU's side of the ppu and spu suites' contended words (ps3/ppu.c, ps3/spu.c).
static inline uint32_t Ps3AddWord(volatile uint32_t *word, uint32_t add) {
    uint32_t value;
    uint32_t failed = 0;
    __asm__ volatile("1: lwarx %0,0,%3\n"
                     "   add %0,%0,%4\n"
                     "   stwcx. %0,0,%3\n"
                     "   beq+ 2f\n"
                     "   addi %1,%1,1\n"
                     "   b 1b\n"
                     "2:"
                     : "=&r"(value), "+b"(failed), "+m"(*word)
                     : "r"(word), "r"(add)
                     : "cr0", "memory");
    return failed;
}

/// The PPU's time base, read with mftb: no system call, so no reservation is lost to it.
static inline uint64_t Ps3TimeBase(void) {
    uint64_t ticks;
    __asm__ volatile("mftb %0" : "=r"(ticks));
    return ticks;
}
