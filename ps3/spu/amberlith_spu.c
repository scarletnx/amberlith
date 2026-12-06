// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The spu suite's SPU program (ps3/spu.c): one thread of a group of six, all this image, each told
// by its arguments what to do with the shared block in main memory (spu_protocol.h). It moves data
// with the MFC's DMA, reads the PPU's words from its inbound mailbox and its first signal
// notification register, adds to a word of main memory with getllar and putllc beside the PPU's
// lwarx and stwcx., and works out Wimsy's texels with the PPU's own code (source/wimsytexel.c).
// Built by spu-gcc 9.5 (ps3.mk), whose C2x has no nullptr nor keyword alignas: C that both take.

#include <spu_intrinsics.h>
#include <spu_mfcio.h>
#include <stdalign.h>
#include <stdint.h>
#include <sys/spu_thread.h>

#include "spu_protocol.h"
#include "wimsyref.h"

/// The DMA tag every transfer here uses, and the MFC's largest transfer
#define TAG 1u
#define DMA_MAX 16384u

static struct {
    alignas(128) uint32_t words[SPU_DMA_WORDS];
    alignas(128) uint8_t texels[SPU_TEXEL_BYTES];
    alignas(128) uint32_t line[32];
    alignas(16) uint32_t result[4];
} g_spu;

/// Waits for the transfers under TAG to end.
static void Wait(void) {
    mfc_write_tag_mask(1u << TAG);
    (void)mfc_read_tag_status_all();
}

/// @p size bytes from local store @p ls to main memory @p ea, in transfers the MFC takes.
static void Put(void *ls, uint64_t ea, uint32_t size) {
    for (uint32_t at = 0; at < size; at += DMA_MAX) {
        const uint32_t n = size - at < DMA_MAX ? size - at : DMA_MAX;
        mfc_put((volatile uint8_t *)ls + at, ea + at, n, TAG, 0, 0);
    }
    Wait();
}

static void Get(void *ls, uint64_t ea, uint32_t size) {
    for (uint32_t at = 0; at < size; at += DMA_MAX) {
        const uint32_t n = size - at < DMA_MAX ? size - at : DMA_MAX;
        mfc_get((volatile uint8_t *)ls + at, ea + at, n, TAG, 0, 0);
    }
    Wait();
}

/// This thread's result: four words at its place in the block's results.
static void PutResult(uint64_t block, uint32_t index, uint32_t a, uint32_t b, uint32_t c) {
    g_spu.result[0] = SPU_RESULT_MAGIC;
    g_spu.result[1] = a;
    g_spu.result[2] = b;
    g_spu.result[3] = c;
    Put(g_spu.result, block + SPU_RESULTS_AT + index * 16u, 16u);
}

/// Each word of this thread's share of the block's words, read by DMA, changed as SpuDmaWord says,
/// and put in its place in the output.
static void Dma(uint64_t block, uint32_t index) {
    const uint64_t share = (uint64_t)index * SPU_DMA_WORDS * 4u;
    Get(g_spu.words, block + SPU_DMA_IN_AT + share, SPU_DMA_WORDS * 4u);
    for (uint32_t i = 0; i < SPU_DMA_WORDS; ++i) {
        g_spu.words[i] = SpuDmaWord(g_spu.words[i], index);
    }
    Put(g_spu.words, block + SPU_DMA_OUT_AT + share, SPU_DMA_WORDS * 4u);
    PutResult(block, index, SPU_DMA_WORDS, 0u, 0u);
}

/// SPU_MAILS words from the inbound mailbox, each waited for, folded as SpuMailFold says.
static void Mailbox(uint64_t block, uint32_t index) {
    uint32_t fold = SPU_FOLD_START;
    for (uint32_t i = 0; i < SPU_MAILS; ++i) {
        fold = SpuMailFold(fold, spu_read_in_mbox());
    }
    PutResult(block, index, fold, SPU_MAILS, 0u);
}

/// The words the PPU sent this thread's inbound mailbox before it read any: none read until the
/// PPU's word in the first signal notification register says go, then each word that comes within
/// SPU_FULL_QUIET_TICKS of the last, folded, and how many (only thread 0 is sent any).
static void MailboxFull(uint64_t block, uint32_t index) {
    (void)spu_read_signal1();
    uint32_t fold = SPU_FOLD_START;
    uint32_t count = 0;
    while (count < SPU_FULL_WORDS + 1u) {
        spu_write_decrementer(SPU_FULL_QUIET_TICKS);
        while (spu_stat_in_mbox() == 0u && (int32_t)spu_read_decrementer() > 0) {
        }
        if (spu_stat_in_mbox() == 0u) {
            break;
        }
        fold = SpuMailFold(fold, spu_read_in_mbox());
        ++count;
    }
    PutResult(block, index, fold, count, 0u);
}

/// SPU_SIGNALS words through the first signal notification register: each read, then said done
/// in the block's results, before the PPU writes the next.
static void Signal(uint64_t block, uint32_t index) {
    uint32_t fold = SPU_FOLD_START;
    for (uint32_t i = 0; i < SPU_SIGNALS; ++i) {
        fold = SpuMailFold(fold, spu_read_signal1());
        PutResult(block, index, fold, i + 1u, 0u);
    }
}

/// SPU_ATOMIC_ADDS increments of the block's counter, each a getllar and a putllc until the
/// putllc takes; how many putllc lost their reservation goes in the result.
static void Atomic(uint64_t block, uint32_t index) {
    const uint64_t line = block + SPU_COUNTER_AT;
    uint32_t lost = 0;
    for (uint32_t i = 0; i < SPU_ATOMIC_ADDS; ++i) {
        for (;;) {
            mfc_getllar(g_spu.line, line, 0, 0);
            (void)mfc_read_atomic_status();
            g_spu.line[0] += 1u;
            mfc_putllc(g_spu.line, line, 0, 0);
            if ((mfc_read_atomic_status() & MFC_PUTLLC_STATUS) == 0u) {
                break;
            }
            ++lost;
        }
    }
    PutResult(block, index, SPU_ATOMIC_ADDS, lost, 0u);
}

/// Wimsy's floor texels of this thread's rows, put in their place in the block's texels.
static void Texels(uint64_t block, uint32_t index) {
    const uint32_t first = index * SPU_TEXEL_ROWS;
    for (uint32_t r = 0; r < SPU_TEXEL_ROWS; ++r) {
        for (uint32_t x = 0; x < SPU_TEXEL_SIDE; ++x) {
            WimsyTexel(WIMSY_TEXTURE_FLOOR, SPU_TEXEL_LEVEL, x, first + r,
                       &g_spu.texels[(r * SPU_TEXEL_SIDE + x) * 4u]);
        }
    }
    Put(g_spu.texels, block + SPU_TEXELS_AT + (uint64_t)index * SPU_TEXEL_BYTES, SPU_TEXEL_BYTES);
    PutResult(block, index, SPU_TEXEL_ROWS, 0u, 0u);
}

int main(uint64_t command, uint64_t block, uint64_t index) {
    switch ((uint32_t)command) {
    case SPU_COMMAND_DMA:
        Dma(block, (uint32_t)index);
        break;
    case SPU_COMMAND_MAILBOX:
        Mailbox(block, (uint32_t)index);
        break;
    case SPU_COMMAND_SIGNAL:
        Signal(block, (uint32_t)index);
        break;
    case SPU_COMMAND_ATOMIC:
        Atomic(block, (uint32_t)index);
        break;
    case SPU_COMMAND_TEXELS:
        Texels(block, (uint32_t)index);
        break;
    case SPU_COMMAND_MAILBOX_FULL:
        MailboxFull(block, (uint32_t)index);
        break;
    default:
        spu_thread_exit(SPU_EXIT_UNKNOWN);
    }
    spu_thread_exit(SPU_EXIT_DONE + (int)index);
    return 0;
}
