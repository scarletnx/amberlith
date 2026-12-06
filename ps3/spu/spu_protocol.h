// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// What the spu suite's PPU side (ps3/spu.c) and its SPU program (ps3/spu/amberlith_spu.c) agree
// on: the commands, the shared block's layout in main memory, its sizes, and the two functions
// whose answers both work out, so the PPU knows what each SPU must have written. C that GCC 13's
// PPU compiler and GCC 9's SPU compiler take alike.

#pragma once

#include <stdint.h>

/// The SPUs a group runs, and what each thread is told to do (its first argument)
#define SPU_THREADS 6u
#define SPU_COMMAND_DMA 1u
#define SPU_COMMAND_MAILBOX 2u
#define SPU_COMMAND_SIGNAL 3u
#define SPU_COMMAND_ATOMIC 4u
#define SPU_COMMAND_TEXELS 5u
#define SPU_COMMAND_MAILBOX_FULL 6u

/// A thread's exit status: SPU_EXIT_DONE plus its index when it did its command
#define SPU_EXIT_DONE 0x100
#define SPU_EXIT_UNKNOWN 0x1FF

/// Each thread's words moved by DMA, the mailbox's and the signal register's words, the
/// increments each adds with getllar and putllc, and Wimsy's floor texels each works out: rows of
/// a level's side, SPU_TEXEL_ROWS a thread.
#define SPU_DMA_WORDS 4096u
#define SPU_MAILS 64u
#define SPU_SIGNALS 32u
/// The words the PPU sends thread 0's inbound mailbox, which holds four, before it reads any; and
/// how long a thread waits for one more word before it says what it read, in time base ticks (the
/// Cell's 79.8 MHz: 100 ms)
#define SPU_FULL_WORDS 5u
#define SPU_FULL_QUIET_TICKS 7980000u
#define SPU_ATOMIC_ADDS 20000u
#define SPU_TEXEL_LEVEL 2u
#define SPU_TEXEL_SIDE 256u
#define SPU_TEXEL_ROWS 32u
#define SPU_TEXEL_BYTES (SPU_TEXEL_ROWS * SPU_TEXEL_SIDE * 4u)

/// The shared block, each part on a 128-byte line of its own: the threads' results (four words
/// each, the first SPU_RESULT_MAGIC once written), the counter the atomic adds go to, the words
/// read by DMA and those put back, and the texels.
#define SPU_RESULT_MAGIC 0x53505531u
#define SPU_RESULTS_AT 0u
#define SPU_COUNTER_AT 128u
#define SPU_DMA_IN_AT 256u
#define SPU_DMA_OUT_AT (SPU_DMA_IN_AT + SPU_THREADS * SPU_DMA_WORDS * 4u)
#define SPU_TEXELS_AT (SPU_DMA_OUT_AT + SPU_THREADS * SPU_DMA_WORDS * 4u)
#define SPU_BLOCK_BYTES (SPU_TEXELS_AT + SPU_THREADS * SPU_TEXEL_BYTES)

/// What a thread puts back for a word it read by DMA: a multiply that spreads every bit, and its
/// index, so a word put in another thread's place shows.
static inline uint32_t SpuDmaWord(uint32_t word, uint32_t index) {
    return word * 2654435761u + index;
}

/// The fold of the words a thread reads from its mailbox or its signal register, in order: an
/// order or a word lost changes it.
#define SPU_FOLD_START 0x811C9DC5u
static inline uint32_t SpuMailFold(uint32_t fold, uint32_t word) {
    return (fold ^ word) * 16777619u;
}
