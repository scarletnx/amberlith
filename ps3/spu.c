// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The PS3's spu suite (docs/families/Cpu.md, docs/PS3.md "Its cores"): the Cell's six SPUs as lv2
// gives a program them, one group of six SPU threads running ps3/spu/amberlith_spu.c beside the
// PPU, as the Cell Broadband Engine Architecture defines their channels. Each thread moves its
// share of main memory by DMA and changes every word; reads the PPU's words from its inbound
// mailbox, and from its first signal notification register, in order; has the fourth of four
// words that wait unread in its inbound mailbox replaced by a fifth, as a console answered (the
// case tells that apart from a write that blocks and from one refused as busy); adds to one word of main
// memory with getllar and putllc while the PPU adds to it with lwarx and stwcx., none lost; and
// works out its rows of Wimsy's floor texels with the PPU's own code, which must give the PPU's.
// Then the SPU's own instructions, as the Synergistic Processor Unit Instruction Set Architecture
// defines them (source/spuref.c is its reading, pinned by the reference suite): the masks,
// gathers and sums, and the quadword shifts and rotates by a register and by an immediate, on rows
// of operands the PPU hands each thread, every answer compared; the indirect branches' targets
// and links and the conditional ones' rules; and the halt instructions whose condition does not
// hold. Last, how a group's join says it ended, as lv2's calls are documented.
// The mode word deterministic, one thread of one core, skips them all: their question is another
// processor. Every wait has a time limit, after which the group is terminated and the case says
// what came back, so a machine that never runs an SPU fails, never hangs; an lv2 call that refuses
// is said with its code.

#include <ppu-lv2.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <lv2/spu.h>
#include <sys/spu.h>
#include <sys/systime.h>
#include <sys/thread.h>

#include "check.h"
#include "cores.h"
#include "report.h"
#include "reservation.h"
#include "spu.h"
#include "spu/spu_protocol.h"
#include "spuref.h"
#include "wimsyref.h"

static const char *const SUITE = "spu";

/// The SPU program, embedded by ps3.mk with bin2s
extern const uint8_t amberlith_spu_elf[];

/// The increments the PPU adds beside the SPUs', and how long the PPU waits for them, in seconds
#define SPU_PPU_ADDS 200000u
#define SPU_WAIT_SECONDS 10u
/// lv2's busy: a mailbox already full
#define SPU_EBUSY 0x8001000Au

/// The lv2 calls the cases make, by what a refusal names
typedef enum {
    SPU_CALL_NONE,
    SPU_CALL_INITIALIZE,
    SPU_CALL_IMPORT,
    SPU_CALL_GROUP_CREATE,
    SPU_CALL_THREAD_INITIALIZE,
    SPU_CALL_GROUP_START,
    SPU_CALL_WRITE_MB,
    SPU_CALL_WRITE_SIGNAL,
    SPU_CALL_GROUP_TERMINATE,
    SPU_CALL_GROUP_JOIN,
    SPU_CALL_EXIT_STATUS,
    SPU_CALL_GROUP_DESTROY,
    SPU_CALLS,
} SpuCall;

static const char *const CALL_NAMES[SPU_CALLS] = {
    "calls",
    "sys_spu_initialize",
    "sys_spu_image_import",
    "sys_spu_thread_group_create",
    "sys_spu_thread_initialize",
    "sys_spu_thread_group_start",
    "sys_spu_thread_write_spu_mb",
    "sys_spu_thread_write_snr",
    "sys_spu_thread_group_terminate",
    "sys_spu_thread_group_join",
    "sys_spu_thread_get_exit_status",
    "sys_spu_thread_group_destroy",
};

static struct {
    alignas(128) volatile uint8_t block[SPU_BLOCK_BYTES];
    sysSpuImage image;
    sys_spu_group_t group;
    sys_spu_thread_t thread[SPU_THREADS];
    /// What the lv2 setup gave, once a run: 0 until tried, 1 done, 2 refused
    uint32_t setup;
    /// The first lv2 call that refused, and what it said
    SpuCall refused;
    uint32_t code;
    /// The threads' exit statuses and how many ended as asked; whether the wait ran out
    int32_t status[SPU_THREADS];
    uint32_t exited;
    bool timed_out;
    uint64_t wait_ticks;
    /// One thread's answers to the instruction rows, read out of the block for the judge
    uint8_t answers[SPU_OP_ROWS_MAX * 16u];
} g_spu;

static bool Took(SpuCall call, s32 code) {
    if (code != 0 && g_spu.refused == SPU_CALL_NONE) {
        g_spu.refused = call;
        g_spu.code = (uint32_t)code;
    }
    return code == 0;
}

/// The setup's and the threads' ends for a line's detail.
static const char *Said(char *out, size_t size) {
    int wrote = snprintf(out, size, "%u of %u SPU threads ended with their status%s",
                         (unsigned)g_spu.exited, SPU_THREADS,
                         g_spu.timed_out ? ", after the PPU waited 10 s for them and ended the group"
                                         : "");
    if (g_spu.refused != SPU_CALL_NONE && wrote > 0 && (size_t)wrote < size) {
        snprintf(out + wrote, size - (size_t)wrote, "; %s returned 0x%08x", CALL_NAMES[g_spu.refused],
                 (unsigned)g_spu.code);
    }
    return out;
}

static uint64_t BlockAddress(void) {
    return (uint64_t)(uintptr_t)g_spu.block;
}

static volatile uint32_t *BlockWord(uint32_t at) {
    return (volatile uint32_t *)(g_spu.block + at);
}

/// The result word @p word of thread @p index.
static uint32_t Result(uint32_t index, uint32_t word) {
    return *BlockWord(SPU_RESULTS_AT + index * 16u + word * 4u);
}

/// Whether the run may ask the SPUs: under deterministic it may not, and the case says so as asked.
static bool SpusAsked(const char *name) {
    if (!CoresDeterministic()) {
        return true;
    }
    ReportSkip(SUITE, name, REPORT_REASON_ASKED,
               "the mode word deterministic asks for one thread of one core, and this case's "
               "question is the Cell's SPUs, other processors");
    return false;
}

/// lv2's SPUs for the program and the SPU program's image, once a run -> whether they are there. The
/// image is DIRECT: its segments are read where the SELF holds them, which stay for the whole run.
static bool Setup(void) {
    if (g_spu.setup == 0u) {
        g_spu.setup = Took(SPU_CALL_INITIALIZE, sysSpuInitialize(SPU_THREADS, 0)) &&
                              Took(SPU_CALL_IMPORT, sysSpuImageImport(&g_spu.image, amberlith_spu_elf,
                                                                      SPU_IMAGE_DIRECT))
                          ? 1u
                          : 2u;
    }
    return g_spu.setup == 1u;
}

/// A group of six threads of the SPU program, each told @p command and @p extra, the command's
/// own number, which rides beside the thread's index in its third argument (spu_protocol.h),
/// started -> whether it runs.
static bool Start(uint32_t command, uint32_t extra) {
    g_spu.refused = SPU_CALL_NONE;
    g_spu.code = 0;
    g_spu.exited = 0;
    g_spu.timed_out = false;
    g_spu.wait_ticks = sysGetTimebaseFrequency() * SPU_WAIT_SECONDS;
    memset((void *)g_spu.block, 0, SPU_RESULTS_AT + SPU_THREADS * 16u);
    if (!Setup()) {
        return false;
    }
    static const char GROUP[] = "ambrspu";
    sysSpuThreadGroupAttribute group = { 0 };
    sysSpuThreadGroupAttributeInitialize(group);
    sysSpuThreadGroupAttributeName(group, GROUP);
    if (!Took(SPU_CALL_GROUP_CREATE,
              sysSpuThreadGroupCreate(&g_spu.group, SPU_THREADS, 100, &group))) {
        return false;
    }
    static const char THREAD[] = "ambrspt";
    for (uint32_t i = 0; i < SPU_THREADS; ++i) {
        sysSpuThreadAttribute attribute = { 0 };
        sysSpuThreadAttributeInitialize(attribute);
        sysSpuThreadAttributeName(attribute, THREAD);
        sysSpuThreadArgument argument = { command, BlockAddress(), (uint64_t)extra << 32 | i, 0 };
        if (!Took(SPU_CALL_THREAD_INITIALIZE,
                  sysSpuThreadInitialize(&g_spu.thread[i], g_spu.group, i, &g_spu.image,
                                         &attribute, &argument))) {
            (void)sysSpuThreadGroupDestroy(g_spu.group);
            return false;
        }
    }
    if (!Took(SPU_CALL_GROUP_START, sysSpuThreadGroupStart(g_spu.group))) {
        (void)sysSpuThreadGroupDestroy(g_spu.group);
        return false;
    }
    return true;
}

/// Waits until every thread's result is there, or the wait's limit -> whether all came.
static bool WaitResults(void) {
    const uint64_t start = Ps3TimeBase();
    for (;;) {
        uint32_t there = 0;
        for (uint32_t i = 0; i < SPU_THREADS; ++i) {
            there += Result(i, 0u) == SPU_RESULT_MAGIC ? 1u : 0u;
        }
        if (there == SPU_THREADS) {
            return true;
        }
        if (Ps3TimeBase() - start > g_spu.wait_ticks) {
            return false;
        }
    }
}

/// The group ended: waited for, or terminated past the wait's limit; each thread's exit status read
/// and the group destroyed.
static void Finish(bool waited) {
    if (!waited) {
        g_spu.timed_out = true;
        (void)sysSpuThreadGroupTerminate(g_spu.group, 0);
    }
    u32 cause = 0;
    u32 status = 0;
    (void)Took(SPU_CALL_GROUP_JOIN, sysSpuThreadGroupJoin(g_spu.group, &cause, &status));
    for (uint32_t i = 0; i < SPU_THREADS; ++i) {
        s32 exit = -1;
        if (Took(SPU_CALL_EXIT_STATUS, sysSpuThreadGetExitStatus(g_spu.thread[i], &exit))) {
            g_spu.status[i] = exit;
            g_spu.exited += exit == SPU_EXIT_DONE + (int32_t)i ? 1u : 0u;
        }
    }
    (void)Took(SPU_CALL_GROUP_DESTROY, sysSpuThreadGroupDestroy(g_spu.group));
}

static bool AllEnded(void) {
    return g_spu.refused == SPU_CALL_NONE && !g_spu.timed_out && g_spu.exited == SPU_THREADS;
}

static void Dma(void) {
    static const char *const NAME =
        "six SPU threads each move their share of main memory by DMA and change every word";
    if (!ReportStart(SUITE, NAME) || !SpusAsked(NAME)) {
        return;
    }
    const uint32_t words = SPU_THREADS * SPU_DMA_WORDS;
    for (uint32_t i = 0; i < words; ++i) {
        *BlockWord(SPU_DMA_IN_AT + i * 4u) = i * 0x9E3779B9u ^ 0xA5A5A5A5u;
        *BlockWord(SPU_DMA_OUT_AT + i * 4u) = 0;
    }
    __asm__ volatile("sync" ::: "memory");
    uint32_t wrong = 0;
    uint32_t first = words;
    if (Start(SPU_COMMAND_DMA, 0u)) {
        Finish(WaitResults());
        for (uint32_t i = 0; i < words; ++i) {
            const uint32_t in = *BlockWord(SPU_DMA_IN_AT + i * 4u);
            const bool right = *BlockWord(SPU_DMA_OUT_AT + i * 4u) == SpuDmaWord(in, i / SPU_DMA_WORDS);
            wrong += right ? 0u : 1u;
            first = !right && first == words ? i : first;
        }
    }
    char said[200];
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, AllEnded() && wrong == 0u,
               "%u of %u words put back were not the change of the word read (the first, word %u); %s",
               (unsigned)wrong, (unsigned)words, (unsigned)first, Said(said, sizeof(said)));
}

/// The word the PPU writes to thread @p index's mailbox or signal register at @p k.
static uint32_t PpuWord(uint32_t index, uint32_t k) {
    return (index + 1u) * 0x01000193u + k * 0x9E3779B9u;
}

static uint32_t ExpectedFold(uint32_t index, uint32_t count) {
    uint32_t fold = SPU_FOLD_START;
    for (uint32_t k = 0; k < count; ++k) {
        fold = SpuMailFold(fold, PpuWord(index, k));
    }
    return fold;
}

/// How many of its mailbox's words thread @p index says it has read.
static uint32_t MailsRead(uint32_t index) {
    const uint32_t state = Result(index, 0u);
    return state == SPU_RESULT_MAGIC ? SPU_MAILS : state == SPU_RESULT_PROGRESS ? Result(index, 1u) : 0u;
}

static void Mailbox(void) {
    static const char *const NAME =
        "each SPU thread reads the PPU's words from its inbound mailbox, in order";
    if (!ReportStart(SUITE, NAME) || !SpusAsked(NAME)) {
        return;
    }
    uint32_t right = 0;
    if (Start(SPU_COMMAND_MAILBOX, 0u)) {
        // Round by round over the threads. A mailbox holds four words and a fifth takes the
        // fourth's place, as a console answered, so a word waits until the thread says it has
        // read all but three of those before it, up to the wait's limit
        const uint64_t start = Ps3TimeBase();
        bool sent = true;
        for (uint32_t k = 0; k < SPU_MAILS && sent; ++k) {
            for (uint32_t i = 0; i < SPU_THREADS && sent; ++i) {
                while (sent && MailsRead(i) + 3u < k) {
                    sent = Ps3TimeBase() - start <= g_spu.wait_ticks;
                }
                sent = sent &&
                       Took(SPU_CALL_WRITE_MB, sysSpuThreadWriteMb(g_spu.thread[i], PpuWord(i, k)));
            }
        }
        Finish(sent && WaitResults());
        for (uint32_t i = 0; i < SPU_THREADS; ++i) {
            right += Result(i, 1u) == ExpectedFold(i, SPU_MAILS) && Result(i, 2u) == SPU_MAILS ? 1u : 0u;
        }
    }
    char said[200];
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, AllEnded() && right == SPU_THREADS,
               "%u of %u threads read the %u words in the order the PPU wrote them; %s",
               (unsigned)right, SPU_THREADS, SPU_MAILS, Said(said, sizeof(said)));
}

static void Signal(void) {
    static const char *const NAME =
        "each SPU thread reads the PPU's words from its first signal notification register";
    if (!ReportStart(SUITE, NAME) || !SpusAsked(NAME)) {
        return;
    }
    uint32_t right = 0;
    if (Start(SPU_COMMAND_SIGNAL, 0u)) {
        // A word to every thread, then the wait until each said it read it, before the next: the
        // register holds one word in its overwrite mode
        const uint64_t start = Ps3TimeBase();
        bool kept = true;
        for (uint32_t k = 0; k < SPU_SIGNALS && kept; ++k) {
            for (uint32_t i = 0; i < SPU_THREADS && kept; ++i) {
                kept = Took(SPU_CALL_WRITE_SIGNAL, sysSpuThreadWriteSignal(g_spu.thread[i], 0u,
                                                                           PpuWord(i, k)));
            }
            for (uint32_t i = 0; i < SPU_THREADS && kept; ++i) {
                while (Result(i, 2u) != k + 1u && kept) {
                    kept = Ps3TimeBase() - start <= g_spu.wait_ticks;
                }
            }
        }
        Finish(kept && WaitResults());
        for (uint32_t i = 0; i < SPU_THREADS; ++i) {
            right += Result(i, 1u) == ExpectedFold(i, SPU_SIGNALS) && Result(i, 2u) == SPU_SIGNALS
                         ? 1u
                         : 0u;
        }
    }
    char said[200];
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, AllEnded() && right == SPU_THREADS,
               "%u of %u threads read the %u words the PPU wrote, in order; %s", (unsigned)right,
               SPU_THREADS, SPU_SIGNALS, Said(said, sizeof(said)));
}

/// The fifth word of MailboxFull comes from a thread of its own (CoresRun's part 1), so that a write
/// that blocks shows: what it returned, and whether that was before part 0 said go to the SPUs.
static struct {
    volatile uint32_t four_sent;
    volatile uint32_t returned;
    volatile uint32_t code;
    volatile uint32_t before_go;
    volatile uint32_t go;
} g_full;

static void FullWork(uint32_t part, [[maybe_unused]] void *context) {
    if (part == 1u) {
        const uint64_t start = Ps3TimeBase();
        while (g_full.four_sent == 0u && Ps3TimeBase() - start <= g_spu.wait_ticks) {
        }
        if (g_full.four_sent == 1u) {
            g_full.code = (uint32_t)sysSpuThreadWriteMb(g_spu.thread[0], PpuWord(0, SPU_FULL_WORDS - 1u));
            g_full.before_go = g_full.go == 0u ? 1u : 0u;
            __asm__ volatile("sync" ::: "memory");
            g_full.returned = 1u;
        }
        return;
    }
    bool sent = true;
    for (uint32_t k = 0; k + 1u < SPU_FULL_WORDS && sent; ++k) {
        sent = Took(SPU_CALL_WRITE_MB, sysSpuThreadWriteMb(g_spu.thread[0], PpuWord(0, k)));
    }
    __asm__ volatile("sync" ::: "memory");
    g_full.four_sent = sent ? 1u : 2u;
    // half a second for the fifth write to come back while no word is read
    const uint64_t start = Ps3TimeBase();
    while (sent && g_full.returned == 0u && Ps3TimeBase() - start <= sysGetTimebaseFrequency() / 2u) {
    }
    g_full.go = 1u;
    __asm__ volatile("sync" ::: "memory");
    for (uint32_t i = 0; i < SPU_THREADS; ++i) {
        (void)Took(SPU_CALL_WRITE_SIGNAL, sysSpuThreadWriteSignal(g_spu.thread[i], 0u, 1u));
    }
}

static void MailboxFull(void) {
    static const char *const NAME =
        "a fifth word for an SPU thread's inbound mailbox, four waiting unread, takes the fourth's "
        "place";
    if (!ReportStart(SUITE, NAME) || !SpusAsked(NAME)) {
        return;
    }
    memset((void *)&g_full, 0, sizeof g_full);
    uint32_t own = 0;
    if (Start(SPU_COMMAND_MAILBOX_FULL, 0u)) {
        // Four words thread 0 does not read yet, the fifth from the other thread, then go
        own = CoresRun(2u, FullWork, nullptr);
        Finish(WaitResults());
    }
    const uint32_t fold = Result(0, 1u);
    const uint32_t count = Result(0, 2u);
    // a fifth word in the fourth's place: the first three, then the fifth
    uint32_t replaced = SPU_FOLD_START;
    for (uint32_t k = 0; k < 3u; ++k) {
        replaced = SpuMailFold(replaced, PpuWord(0, k));
    }
    replaced = SpuMailFold(replaced, PpuWord(0, SPU_FULL_WORDS - 1u));
    const bool at_once = g_full.returned == 1u && g_full.before_go == 1u;
    // what a console answered (HEN 4.92, 2026-12-06): sys_spu_thread_write_spu_mb returns nought at
    // once and the fifth word is where the fourth was, as a write to SPU_In_Mbox itself does
    const bool took = at_once && g_full.code == 0u && count == 4u && fold == replaced;
    const char *what = "did none of those";
    if (took) {
        what = "was taken at once in the fourth word's place: thread 0 read the first three and the fifth";
    } else if (at_once && g_full.code == SPU_EBUSY && count == 4u && fold == ExpectedFold(0, 4u)) {
        what = "was refused as busy at once, and thread 0 read the four before it";
    } else if (g_full.returned == 1u && g_full.before_go == 0u && g_full.code == 0u && count == 5u &&
               fold == ExpectedFold(0, 5u)) {
        what = "blocked until thread 0 read, which read all five";
    }
    char said[200];
    CHECK_TRUE_FROM(SUITE, NAME, CHECK_EXACT, REPORT_FROM_CONSOLE, AllEnded() && took,
               "the fifth write %s (it returned 0x%08x %s; thread 0 read %u words, fold 0x%08x; the writer "
               "had %s); %s",
               what, (unsigned)g_full.code,
               g_full.returned == 0u ? "never" : g_full.before_go == 1u ? "before the go" : "after the go",
               (unsigned)count, (unsigned)fold, own == 1u ? "a thread of its own" : "no thread of its own",
               Said(said, sizeof(said)));
}

static void Atomic(void) {
    static const char *const NAME =
        "getllar and putllc on six SPUs and lwarx and stwcx. on the PPU add every increment to one word";
    if (!ReportStart(SUITE, NAME) || !SpusAsked(NAME)) {
        return;
    }
    volatile uint32_t *const counter = BlockWord(SPU_COUNTER_AT);
    *counter = 0;
    __asm__ volatile("sync" ::: "memory");
    uint32_t lost = 0;
    uint32_t ppu_failed = 0;
    if (Start(SPU_COMMAND_ATOMIC, 0u)) {
        for (uint32_t i = 0; i < SPU_PPU_ADDS; ++i) {
            ppu_failed += Ps3AddWord(counter, 1u);
        }
        Finish(WaitResults());
        for (uint32_t i = 0; i < SPU_THREADS; ++i) {
            lost += Result(i, 2u);
        }
    }
    const uint32_t want = SPU_PPU_ADDS + SPU_THREADS * SPU_ATOMIC_ADDS;
    const uint32_t got = *counter;
    char said[200];
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, AllEnded() && got == want,
               "the word holds %u, of the %u the PPU's %u and six SPUs' %u increments each make (the "
               "PPU's stwcx. failed %u times, the SPUs' putllc %u); %s",
               (unsigned)got, (unsigned)want, SPU_PPU_ADDS, SPU_ATOMIC_ADDS, (unsigned)ppu_failed,
               (unsigned)lost, Said(said, sizeof(said)));
}

static void Texels(void) {
    static const char *const NAME =
        "Wimsy's floor texels six SPU threads work out with the PPU's code are the PPU's own";
    if (!ReportStart(SUITE, NAME) || !SpusAsked(NAME)) {
        return;
    }
    memset((void *)(g_spu.block + SPU_TEXELS_AT), 0, SPU_THREADS * SPU_TEXEL_BYTES);
    __asm__ volatile("sync" ::: "memory");
    const uint32_t rows = SPU_THREADS * SPU_TEXEL_ROWS;
    uint32_t wrong = 0;
    uint32_t first_x = 0;
    uint32_t first_y = rows;
    if (Start(SPU_COMMAND_TEXELS, 0u)) {
        Finish(WaitResults());
        for (uint32_t y = 0; y < rows; ++y) {
            for (uint32_t x = 0; x < SPU_TEXEL_SIDE; ++x) {
                uint8_t want[4];
                WimsyTexel(WIMSY_TEXTURE_FLOOR, SPU_TEXEL_LEVEL, x, y, want);
                const volatile uint8_t *const got =
                    g_spu.block + SPU_TEXELS_AT + (y * SPU_TEXEL_SIDE + x) * 4u;
                const bool right =
                    got[0] == want[0] && got[1] == want[1] && got[2] == want[2] && got[3] == want[3];
                wrong += right ? 0u : 1u;
                if (!right && first_y == rows) {
                    first_x = x;
                    first_y = y;
                }
            }
        }
    }
    char said[200];
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, AllEnded() && wrong == 0u,
               "%u of %u texels of level %u were not the PPU's (the first at %u, %u); %s",
               (unsigned)wrong, (unsigned)(rows * SPU_TEXEL_SIDE), SPU_TEXEL_LEVEL,
               (unsigned)first_x, (unsigned)first_y, Said(said, sizeof(said)));
}

/// The rows of the instructions @p first to @p last (source/spuref.h) handed to six threads, each
/// of which runs every row through its instruction and puts RT back: every thread's answers held
/// to the instruction set's.
static void Rows(const char *name, uint32_t first, uint32_t last) {
    if (!ReportStart(SUITE, name) || !SpusAsked(name)) {
        return;
    }
    const uint32_t rows = SpuRefRows(first, last);
    uint32_t right = 0;
    char wrong[360] = "no thread's answers were judged";
    if (rows <= SPU_OP_ROWS_MAX) {
        for (uint32_t i = 0; i < rows; ++i) {
            SpuRefRow row;
            SpuRefRowAt(first, last, i, &row);
            const uint32_t at = SPU_OPS_IN_AT + i * SPU_OP_ROW_BYTES;
            *BlockWord(at) = row.op;
            *BlockWord(at + 4u) = row.immediate;
            *BlockWord(at + 8u) = 0u;
            *BlockWord(at + 12u) = 0u;
            for (uint32_t k = 0; k < 16u; ++k) {
                g_spu.block[at + 16u + k] = row.a[k];
                g_spu.block[at + 32u + k] = row.b[k];
            }
        }
        memset((void *)(g_spu.block + SPU_OPS_OUT_AT), 0, SPU_THREADS * SPU_OP_ROWS_MAX * 16u);
        __asm__ volatile("sync" ::: "memory");
        if (Start(SPU_COMMAND_OPS, rows)) {
            Finish(WaitResults());
            for (uint32_t t = 0; t < SPU_THREADS; ++t) {
                const volatile uint8_t *const answers =
                    g_spu.block + SPU_OPS_OUT_AT + t * SPU_OP_ROWS_MAX * 16u;
                for (uint32_t k = 0; k < rows * 16u; ++k) {
                    g_spu.answers[k] = answers[k];
                }
                char said[320];
                if (SpuRefJudgeRows(first, last, g_spu.answers, said, sizeof(said))) {
                    ++right;
                } else if (right == t) {
                    // the rows a thread says it ran are the command's number as it reached it
                    snprintf(wrong, sizeof(wrong), "thread %u, which says it ran %u rows: %s",
                             (unsigned)t, (unsigned)Result(t, 1u), said);
                }
            }
        }
    }
    char said[200];
    CHECK_TRUE(SUITE, name, CHECK_EXACT, AllEnded() && right == SPU_THREADS,
               "%u of %u threads gave every one of the %u rows its answer (the block has room for "
               "%u); %s; %s",
               (unsigned)right, SPU_THREADS, (unsigned)rows, SPU_OP_ROWS_MAX, wrong,
               Said(said, sizeof(said)));
}

/// What a thread at its branches or its halts last said: whether it came to their end, and
/// either way the step in its result's second word, nought for one that said nothing.
static bool Came(uint32_t index, uint32_t *step) {
    const uint32_t state = Result(index, 0u);
    *step = state == SPU_RESULT_MAGIC || state == SPU_RESULT_PROGRESS ? Result(index, 1u) : 0u;
    return state == SPU_RESULT_MAGIC;
}

static void Branches(void) {
    static const char *const NAME =
        "an SPU's indirect branches land at their target less the bits it does not read, and bisl "
        "leaves its link";
    if (!ReportStart(SUITE, NAME) || !SpusAsked(NAME)) {
        return;
    }
    memset((void *)(g_spu.block + SPU_BRANCHES_AT), 0, SPU_THREADS * SPU_BRANCH_BYTES);
    __asm__ volatile("sync" ::: "memory");
    uint32_t right = 0;
    char wrong[440] = "no thread's branches were judged";
    if (Start(SPU_COMMAND_BRANCHES, 0u)) {
        Finish(WaitResults());
        for (uint32_t t = 0; t < SPU_THREADS; ++t) {
            char said[400];
            uint32_t step;
            bool passed = false;
            if (Came(t, &step)) {
                uint32_t words[SPUREF_BRANCH_WORDS];
                for (uint32_t k = 0; k < SPUREF_BRANCH_WORDS; ++k) {
                    words[k] = *BlockWord(SPU_BRANCHES_AT + t * SPU_BRANCH_BYTES + k * 4u);
                }
                passed = SpuRefJudgeBranches(words, said, sizeof(said));
            } else {
                char at[120];
                snprintf(said, sizeof(said), "never came back from %s",
                         SpuRefBranchStep(step, at, sizeof(at)));
            }
            if (passed) {
                ++right;
            } else if (right == t) {
                snprintf(wrong, sizeof(wrong), "thread %u: %s", (unsigned)t, said);
            }
        }
    }
    char said[200];
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, AllEnded() && right == SPU_THREADS,
               "%u of %u threads branched as the instruction set says; %s; %s", (unsigned)right,
               SPU_THREADS, wrong, Said(said, sizeof(said)));
}

static void Halts(void) {
    static const char *const NAME =
        "an SPU goes past heq, hgt, hlgt and their immediate forms when the condition does not hold";
    if (!ReportStart(SUITE, NAME) || !SpusAsked(NAME)) {
        return;
    }
    uint32_t right = 0;
    char wrong[280] = "no thread's halts were judged";
    if (Start(SPU_COMMAND_HALTS, 0u)) {
        Finish(WaitResults());
        for (uint32_t t = 0; t < SPU_THREADS; ++t) {
            char said[240];
            uint32_t passed;
            // a thread that came to the end went past them all; one that did not, past as many as
            // it said before the one it stopped at
            (void)Came(t, &passed);
            if (SpuRefJudgeHalts(passed, said, sizeof(said))) {
                ++right;
            } else if (right == t) {
                snprintf(wrong, sizeof(wrong), "thread %u %s", (unsigned)t, said);
            }
        }
    }
    char said[200];
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, AllEnded() && right == SPU_THREADS,
               "%u of %u threads went past every halt instruction; %s; %s", (unsigned)right,
               SPU_THREADS, wrong, Said(said, sizeof(said)));
}

/// The group case's join, from a thread of its own (CoresRun's part 1) so that a group that
/// never ends shows: part 0 ends the group as the case asks, and past the wait's limit by
/// sys_spu_thread_group_terminate, whose cause the join then gives.
static struct {
    uint32_t how;
    volatile uint32_t joined;
    volatile uint32_t code;
    volatile uint32_t cause;
    volatile uint32_t status;
} g_join;

static void JoinWork(uint32_t part, [[maybe_unused]] void *context) {
    if (part == 1u) {
        u32 cause = 0;
        u32 status = 0;
        g_join.code = (uint32_t)sysSpuThreadGroupJoin(g_spu.group, &cause, &status);
        g_join.cause = cause;
        g_join.status = status;
        __asm__ volatile("sync" ::: "memory");
        g_join.joined = 1u;
        return;
    }
    if (WaitResults()) {
        if (g_join.how == SPU_GROUP_ONE_ENDS_IT) {
            (void)Took(SPU_CALL_WRITE_SIGNAL,
                       sysSpuThreadWriteSignal(g_spu.thread[SPU_GROUP_EXITER], 0u, 1u));
        } else if (g_join.how == SPU_GROUP_PPU_ENDS_IT) {
            (void)Took(SPU_CALL_GROUP_TERMINATE,
                       sysSpuThreadGroupTerminate(g_spu.group, SPU_GROUP_VALUE));
        }
    }
    const uint64_t start = Ps3TimeBase();
    while (g_join.joined == 0u) {
        if (Ps3TimeBase() - start > g_spu.wait_ticks) {
            g_spu.timed_out = true;
            (void)sysSpuThreadGroupTerminate(g_spu.group, 0);
            break;
        }
    }
}

static void GroupEnds(void) {
    static const char *const NAME =
        "a group's join says how it ended: its threads' exits, a thread's exit of the group, or "
        "the PPU's end of it";
    if (!ReportStart(SUITE, NAME) || !SpusAsked(NAME)) {
        return;
    }
    uint32_t cause[3] = { 0 };
    uint32_t status[3] = { 0 };
    uint32_t exited = 0;
    uint32_t joined = 0;
    uint32_t own = 0;
    SpuCall refused = SPU_CALL_NONE;
    uint32_t code = 0;
    bool timed_out = false;
    for (uint32_t how = SPU_GROUP_EACH_EXITS; how <= SPU_GROUP_PPU_ENDS_IT; ++how) {
        g_join.how = how;
        g_join.joined = 0u;
        g_join.code = 0u;
        g_join.cause = 0u;
        g_join.status = 0u;
        if (Start(SPU_COMMAND_GROUP, how)) {
            own += CoresRun(2u, JoinWork, nullptr);
            (void)Took(SPU_CALL_GROUP_JOIN, (s32)g_join.code);
            joined += g_join.joined;
            cause[how] = g_join.cause;
            status[how] = g_join.status;
            if (how == SPU_GROUP_EACH_EXITS) {
                for (uint32_t i = 0; i < SPU_THREADS; ++i) {
                    s32 exit = -1;
                    if (Took(SPU_CALL_EXIT_STATUS, sysSpuThreadGetExitStatus(g_spu.thread[i], &exit))) {
                        exited += exit == SPU_EXIT_DONE + (int32_t)i ? 1u : 0u;
                    }
                }
            }
            (void)Took(SPU_CALL_GROUP_DESTROY, sysSpuThreadGroupDestroy(g_spu.group));
        }
        // the first refusal and a wait that ran out, of the three groups
        if (refused == SPU_CALL_NONE && g_spu.refused != SPU_CALL_NONE) {
            refused = g_spu.refused;
            code = g_spu.code;
        }
        timed_out = timed_out || g_spu.timed_out;
    }
    const bool right = cause[SPU_GROUP_EACH_EXITS] == SPU_THREAD_GROUP_JOIN_ALL_THREADS_EXIT &&
                       exited == SPU_THREADS &&
                       cause[SPU_GROUP_ONE_ENDS_IT] == SPU_THREAD_GROUP_JOIN_GROUP_EXIT &&
                       status[SPU_GROUP_ONE_ENDS_IT] == SPU_GROUP_STATUS &&
                       cause[SPU_GROUP_PPU_ENDS_IT] == SPU_THREAD_GROUP_JOIN_TERMINATED &&
                       status[SPU_GROUP_PPU_ENDS_IT] == SPU_GROUP_VALUE;
    char calls[80] = "";
    if (refused != SPU_CALL_NONE) {
        snprintf(calls, sizeof(calls), "; %s returned 0x%08x", CALL_NAMES[refused], (unsigned)code);
    }
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT,
               right && joined == 3u && refused == SPU_CALL_NONE && !timed_out,
               "the threads' own exits: cause 0x%x, for 0x2, and %u of %u exit statuses; a thread's "
               "exit of the group with 0x%x: cause 0x%x, for 0x1, and status 0x%x; the PPU's end of it "
               "with 0x%x: cause 0x%x, for 0x4, and status 0x%x; %u of 3 joins came back, %u from a "
               "thread of their own%s%s",
               (unsigned)cause[0], (unsigned)exited, SPU_THREADS, (unsigned)SPU_GROUP_STATUS,
               (unsigned)cause[1], (unsigned)status[1], (unsigned)SPU_GROUP_VALUE, (unsigned)cause[2],
               (unsigned)status[2], (unsigned)joined, (unsigned)own,
               timed_out ? ", and the PPU ended a group after waiting 10 s for its join" : "", calls);
}

void RunPs3Spu(void) {
    Dma();
    Mailbox();
    Signal();
    MailboxFull();
    Atomic();
    Texels();
    Rows("fsmb, fsmh, fsm and fsmbi make an SPU's masks, gbb, gbh and gb gather its lanes' "
         "rightmost bits and sumb sums its bytes",
         SPUREF_FSMB, SPUREF_FSMBI);
    Rows("an SPU's quadword shifts and rotates by a register read their count from the bits the "
         "instruction set names",
         SPUREF_SHLQBI, SPUREF_ROTQMBYBI);
    Rows("an SPU's quadword shifts and rotates by an immediate read their count from the bits of "
         "I7 the instruction set names",
         SPUREF_SHLQBII, SPUREF_ROTQMBYI);
    Branches();
    Halts();
    GroupEnds();
}
