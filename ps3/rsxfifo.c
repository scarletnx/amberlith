// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The PS3's `rsxfifo` suite: how many words of a command list the RSX has read by the time a label
// of that list is in memory. A program that waits for the label and then writes its next list over
// the same words is right only as far as the RSX no longer reads them.
//
// A round is one list: a label, something that holds the RSX or nothing, and then up to SLOTS_MAX
// slots, each of which writes one number to a place of its own. The PPU waits for the label and
// writes other numbers over the slots', the last slot first. A slot that lands with its old number
// was read before; the first new one says where the reading had come to. Only a slot's number is
// written over, never a header, a jump or an address, so whatever the RSX reads is a list it can
// carry out, and what holds the RSX is let go on every way out of a round.
//
// What a slot is made of tells the RSX's two limits apart, a count of words and a count of methods:
// a pixel is one word and one method, a label three words and two methods, and a label with empty
// headers behind it (a method count of 0) thirty-two words and two methods.

#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <rsx/gcm_sys.h>
#include <rsx/rsx.h>
#include <sys/systime.h>

#include "report.h"
#include "reservation.h"
#include "rsxfifo.h"
#include "screen.h"

static const char *const SUITE = "rsxfifo";

// Labels a program may use are 64 to 255; cellcost's is 66
constexpr uint32_t LABEL_SEEN = 64u; /* written by the list, waited for by the PPU */
constexpr uint32_t LABEL_GO = 65u;   /* written by the PPU, waited for by the list */
constexpr uint32_t LABEL_HELD = 67u; /* written by the list once a copy that holds it is over */
constexpr uint32_t LABEL_DONE = 68u;
constexpr uint32_t LABEL_FILL = 69u;  /* between two label slots, read by nobody */
constexpr uint32_t LABEL_FIRST = 72u; /* the label slots' own */
constexpr uint32_t LABEL_SLOTS = 180u;

constexpr uint32_t ROUNDS = 16u;
constexpr uint32_t SLOTS_MAX = 2048u;
constexpr uint32_t MEMORY_BYTES = 1024u * 1024u;
constexpr uint32_t LIST_BYTES = 128u * 1024u; /* the list's, and as much again for its second part */
constexpr uint32_t SINK_BYTES = 64u * 1024u;
constexpr uint32_t PIXELS_LONG = 240u;  /* slots in a row where the row's own words do not matter */
constexpr uint32_t PIXELS_SHORT = 16u;  /* and where the end is to be found to a few words */
constexpr uint32_t COPY_PITCH = 8192u;
constexpr uint32_t COPY_LINES = 1024u;
constexpr uint32_t SETTLE_US = 200u; /* time for the RSX to read as far as it will */
constexpr uint32_t OLD = 0x01D00000u;
constexpr uint32_t NEW = 0x4E300000u;

typedef enum { RELEASE_BACK, RELEASE_FRONT, RELEASE_TEXTURE } ReleaseKind;
typedef enum { HOLD_NOTHING, HOLD_ACQUIRE, HOLD_COPY, HOLD_BEFORE } HoldKind;
typedef enum { SLOT_PIXEL, SLOT_LABEL, SLOT_EMPTY } SlotKind;
typedef enum { PATH_STRAIGHT, PATH_JUMP, PATH_CALL } PathKind;

typedef struct {
    const char *name;
    ReleaseKind release;
    HoldKind hold;
    SlotKind slot;
    PathKind path;     /* what stands behind the first PIXELS_SHORT slots */
    bool called;       /* the list is called, not jumped to */
    uint32_t shift;    /* bytes the list starts behind a multiple of 128 */
    uint32_t put_rows; /* PUT stands behind so many short rows until the slots are written over */
} FifoCase;

static const FifoCase CASES[] = {
    { "a back-end label, then a wait: pixels", RELEASE_BACK, HOLD_ACQUIRE, SLOT_PIXEL,
      PATH_STRAIGHT, false, 0u, 0u },
    { "a front-end label, then a wait: pixels", RELEASE_FRONT, HOLD_ACQUIRE, SLOT_PIXEL,
      PATH_STRAIGHT, false, 0u, 0u },
    { "a texture label, then a wait: pixels", RELEASE_TEXTURE, HOLD_ACQUIRE, SLOT_PIXEL,
      PATH_STRAIGHT, false, 0u, 0u },
    { "a back-end label, then a wait: labels", RELEASE_BACK, HOLD_ACQUIRE, SLOT_LABEL,
      PATH_STRAIGHT, false, 0u, 0u },
    { "a back-end label, then a wait: empty headers", RELEASE_BACK, HOLD_ACQUIRE, SLOT_EMPTY,
      PATH_STRAIGHT, false, 0u, 0u },
    { "a back-end label, then a wait: list 32 bytes on", RELEASE_BACK, HOLD_ACQUIRE, SLOT_PIXEL,
      PATH_STRAIGHT, false, 32u, 0u },
    { "a back-end label, then a wait: list 100 bytes on", RELEASE_BACK, HOLD_ACQUIRE, SLOT_PIXEL,
      PATH_STRAIGHT, false, 100u, 0u },
    { "a back-end label, then a copy: pixels", RELEASE_BACK, HOLD_COPY, SLOT_PIXEL, PATH_STRAIGHT,
      false, 0u, 0u },
    { "a front-end label, then a copy: pixels", RELEASE_FRONT, HOLD_COPY, SLOT_PIXEL,
      PATH_STRAIGHT, false, 0u, 0u },
    { "a wait, then a back-end label: pixels", RELEASE_BACK, HOLD_BEFORE, SLOT_PIXEL,
      PATH_STRAIGHT, false, 0u, 0u },
    { "a wait, then a front-end label: pixels", RELEASE_FRONT, HOLD_BEFORE, SLOT_PIXEL,
      PATH_STRAIGHT, false, 0u, 0u },
    { "a back-end label and nothing else: pixels", RELEASE_BACK, HOLD_NOTHING, SLOT_PIXEL,
      PATH_STRAIGHT, false, 0u, 0u },
    { "a front-end label and nothing else: pixels", RELEASE_FRONT, HOLD_NOTHING, SLOT_PIXEL,
      PATH_STRAIGHT, false, 0u, 0u },
    { "a back-end label, then a wait: past a jump", RELEASE_BACK, HOLD_ACQUIRE, SLOT_PIXEL,
      PATH_JUMP, false, 0u, 0u },
    { "a back-end label, then a wait: through a call", RELEASE_BACK, HOLD_ACQUIRE, SLOT_PIXEL,
      PATH_CALL, false, 0u, 0u },
    { "a back-end label, then a wait: in a called list", RELEASE_BACK, HOLD_ACQUIRE, SLOT_PIXEL,
      PATH_STRAIGHT, true, 0u, 0u },
    { "a back-end label, then a wait: PUT in the middle", RELEASE_BACK, HOLD_ACQUIRE, SLOT_PIXEL,
      PATH_STRAIGHT, false, 0u, 3u },
};
constexpr uint32_t CASE_COUNT = sizeof(CASES) / sizeof(CASES[0]);

/// A slot: its number in the list, and where the number lands.
typedef struct {
    volatile uint32_t *number;
    const volatile uint32_t *landed;
    uint32_t words;   /* of the list, in the order the RSX takes them, from behind the label */
    uint32_t methods; /* of those words, how many methods */
} Slot;

typedef struct {
    uint32_t old_slots;   /* slots before the first new one */
    uint32_t old_words;   /* words up to the last of them, itself counted */
    uint32_t old_methods;
    uint32_t end_at;      /* the first new number's place, bytes into its 128 */
    uint32_t mixed;       /* old ones behind a new one */
    uint32_t lost;        /* neither */
    uint32_t patch_ticks;
    bool late;            /* what held the RSX had let go before the last number was written */
} Round;

static struct {
    gcmContextData *ring;
    volatile gcmControlRegister *control;
    uint8_t *memory;
    uint32_t memory_offset;
    uint8_t *copy[2];
    uint32_t copy_offset[2];
    gcmContextData list;
    uint32_t words; /* in the list so far, and its methods, from behind the label */
    uint32_t methods;
    uint32_t sequence;
    uint32_t slot_count;
    uint64_t second;
    bool stuck;
    Slot slots[SLOTS_MAX];
} g_fifo;

static uint32_t OffsetOf(const void *address) {
    return g_fifo.memory_offset + (uint32_t)((const uint8_t *)address - g_fifo.memory);
}

static volatile uint32_t *Label(uint32_t index) {
    return gcmGetLabelAddress((u8)index);
}

static void Sync(void) {
    __asm__ volatile("sync" ::: "memory");
}

static void Put(uint32_t word) {
    *g_fifo.list.current++ = word;
    ++g_fifo.words;
}

/// @p count methods from @p method on, on @p channel; the words follow by Put.
static void Header(uint32_t channel, uint32_t method, uint32_t count) {
    Put((count << 18) | (channel << 13) | method);
    g_fifo.methods += count;
}

static void PutRelease(ReleaseKind kind, uint32_t label, uint32_t value) {
    if (kind == RELEASE_FRONT) {
        rsxSetWriteCommandLabel(&g_fifo.list, (u8)label, value);
    } else if (kind == RELEASE_BACK) {
        rsxSetWriteBackendLabel(&g_fifo.list, (u8)label, value);
    } else {
        rsxSetWriteTextureLabel(&g_fifo.list, (u8)label, value);
    }
}

static void AddSlot(volatile uint32_t *number, const volatile uint32_t *landed) {
    if (g_fifo.slot_count < SLOTS_MAX) {
        g_fifo.slots[g_fifo.slot_count++] =
            (Slot){ number, landed, g_fifo.words, g_fifo.methods };
    }
}

/// A row of @p count pixels, each a slot, written into the sink's row @p row of 1024 bytes: what
/// rsxInlineTransfer writes, its numbers told apart.
static void PutPixels(uint32_t row, uint32_t count) {
    uint32_t *const sink = (uint32_t *)(g_fifo.memory + 2u * LIST_BYTES + row * 1024u);
    Header(3u, 0x188u, 1u); /* NV3062's DMA_IMAGE_DESTIN, OFFSET_DESTIN, FORMAT and PITCH */
    Put(GCM_DMA_MEMORY_HOST_BUFFER);
    Header(3u, 0x30Cu, 1u);
    Put(OffsetOf(sink));
    Header(3u, 0x300u, 2u);
    Put(0xBu); /* Y32 */
    Put(0x10001000u);
    Header(5u, 0x304u, 3u); /* NV308A's POINT, SIZE_OUT and SIZE_IN */
    Put(0u);
    Put(0x10000u | count);
    Put(0x10000u | count);
    Header(5u, 0x400u, count); /* its COLOR */
    g_fifo.methods -= count;
    for (uint32_t i = 0u; i < count; ++i) {
        uint32_t *const number = g_fifo.list.current;
        Put(OLD | g_fifo.slot_count);
        ++g_fifo.methods;
        AddSlot(number, sink + i);
    }
}

static void PutLabel(uint32_t label, uint32_t value) {
    Header(0u, 0x1D6Cu, 2u); /* NV4097's SEMAPHORE_OFFSET and BACK_END_WRITE_SEMAPHORE_RELEASE */
    Put(label * 16u);
    Put(value);
}

/// What the back end's release does to a number on its way to memory: bytes 0 and 2 change places.
static uint32_t BackEndOrder(uint32_t value) {
    return (value & 0xFF00FF00u) | ((value >> 16) & 0xFFu) | ((value & 0xFFu) << 16);
}

static void PutLabelSlots(SlotKind kind) {
    for (uint32_t i = 0u; i < LABEL_SLOTS; ++i) {
        PutLabel(LABEL_FIRST + i, BackEndOrder(OLD | g_fifo.slot_count));
        AddSlot(g_fifo.list.current - 1, Label(LABEL_FIRST + i));
        if (kind == SLOT_EMPTY) {
            for (uint32_t k = 0u; k < 29u; ++k) {
                Put(0u);
            }
        } else {
            for (uint32_t k = 0u; k < 3u; ++k) {
                PutLabel(LABEL_FILL, k);
            }
        }
    }
}

static void ListAt(uint32_t byte) {
    g_fifo.list.begin = (uint32_t *)(g_fifo.memory + byte);
    g_fifo.list.current = g_fifo.list.begin;
    g_fifo.list.end = (uint32_t *)(g_fifo.memory + 2u * LIST_BYTES);
    g_fifo.list.callback = nullptr;
}

/// The list of one round. Answers where PUT stands first, or 0 when it goes to the ring's end.
static uint32_t BuildList(const FifoCase *test, uint32_t back_to) {
    const uint32_t sequence = g_fifo.sequence;
    uint32_t stop = 0u;
    ListAt(test->shift);
    g_fifo.slot_count = 0u;
    if (test->hold == HOLD_BEFORE) {
        rsxSetWaitLabel(&g_fifo.list, LABEL_GO, sequence);
    }
    PutRelease(test->release, LABEL_SEEN, sequence);
    g_fifo.words = 0u;
    g_fifo.methods = 0u;
    if (test->hold == HOLD_ACQUIRE) {
        Header(0u, 0x64u, 1u); /* NV406E's SEMAPHORE_OFFSET and SEMAPHORE_ACQUIRE */
        Put(LABEL_GO * 16u);
        Header(0u, 0x68u, 1u);
        Put(sequence);
    } else if (test->hold == HOLD_COPY) {
        const uint32_t *const before = g_fifo.list.current;
        rsxSetTransferDataMode(&g_fifo.list, GCM_TRANSFER_LOCAL_TO_LOCAL);
        rsxSetTransferDataFormat(&g_fifo.list, COPY_PITCH, COPY_PITCH, COPY_PITCH, COPY_LINES, 1u,
                                 1u);
        rsxSetTransferDataOffset(&g_fifo.list, g_fifo.copy_offset[1], g_fifo.copy_offset[0]);
        rsxSetWriteBackendLabel(&g_fifo.list, LABEL_HELD, sequence);
        g_fifo.words += (uint32_t)(g_fifo.list.current - before);
        g_fifo.methods += 13u; /* two, five, four and two */
    }
    if (test->slot != SLOT_PIXEL) {
        PutLabelSlots(test->slot);
    } else if (test->path == PATH_STRAIGHT && test->put_rows == 0u) {
        for (uint32_t row = 0u; row < 8u; ++row) {
            PutPixels(row, PIXELS_LONG);
        }
    } else {
        uint32_t row = 0u;
        for (; row < (test->put_rows == 0u ? 1u : test->put_rows); ++row) {
            PutPixels(row, PIXELS_SHORT);
        }
        if (test->put_rows != 0u) {
            stop = OffsetOf(g_fifo.list.current);
        } else {
            const uint32_t there = g_fifo.memory_offset + LIST_BYTES;
            Put(test->path == PATH_JUMP ? there | 0x20000000u : there | 2u);
            uint32_t *const behind = g_fifo.list.current;
            ListAt(LIST_BYTES);
            if (test->path == PATH_CALL) {
                PutPixels(row++, PIXELS_SHORT);
                Put(0x00020000u);
                g_fifo.list.current = behind;
            }
        }
        for (; row < 60u; ++row) {
            PutPixels(row, PIXELS_SHORT);
        }
    }
    rsxSetWriteBackendLabel(&g_fifo.list, LABEL_DONE, sequence);
    if (test->called) {
        rsxSetReturnCommand(&g_fifo.list);
    } else {
        rsxSetJumpCommand(&g_fifo.list, back_to);
    }
    return stop;
}

static bool WaitFor(uint32_t label, uint32_t value) {
    const volatile uint32_t *const at = Label(label);
    const uint64_t start = Ps3TimeBase();
    while (*at != value) {
        if (Ps3TimeBase() - start > g_fifo.second) {
            return false;
        }
    }
    return true;
}

static void Settle(void) {
    const uint64_t start = Ps3TimeBase();
    while (Ps3TimeBase() - start < g_fifo.second * SETTLE_US / 1000000u) {
    }
}

static void ReadRound(Round *round) {
    bool new_seen = false;
    for (uint32_t i = 0u; i < g_fifo.slot_count; ++i) {
        const Slot *const slot = &g_fifo.slots[i];
        const uint32_t landed = *slot->landed;
        if (landed == (OLD | i)) {
            if (new_seen) {
                ++round->mixed;
            } else {
                round->old_slots = i + 1u;
                round->old_words = slot->words;
                round->old_methods = slot->methods;
            }
        } else if (landed == (NEW | i)) {
            if (!new_seen) {
                round->end_at = OffsetOf((const void *)slot->number) & 127u;
            }
            new_seen = true;
        } else {
            ++round->lost;
        }
    }
}

/// One round; false when a label did not come within a second, after which no list is sent again.
static bool RunRound(const FifoCase *test, Round *round) {
    *round = (Round){ 0 };
    const uint32_t sequence = ++g_fifo.sequence;
    memset(g_fifo.memory + 2u * LIST_BYTES, 0, SINK_BYTES);
    for (uint32_t i = 0u; i < LABEL_SLOTS; ++i) {
        *Label(LABEL_FIRST + i) = 0u;
    }
    // The way into the list, from the ring and back into it: one word of the ring a round
    uint32_t back_to = 0u;
    if (g_fifo.ring->current + 2 > g_fifo.ring->end ||
        gcmAddressToOffset(g_fifo.ring->current + 1, &back_to) != 0) {
        return false;
    }
    const uint32_t stop = BuildList(test, back_to);
    const uint32_t list = g_fifo.memory_offset + test->shift;
    *g_fifo.ring->current++ = test->called ? list | 2u : list | 0x20000000u;
    Sync();
    if (stop != 0u) {
        g_fifo.control->put = stop;
        Sync();
    } else {
        rsxFlushBuffer(g_fifo.ring);
    }
    if (test->hold == HOLD_BEFORE) {
        Settle();
        *Label(LABEL_GO) = sequence;
        Sync();
    }
    bool ok = WaitFor(LABEL_SEEN, sequence);
    if (test->hold == HOLD_ACQUIRE) {
        Settle();
    }
    const uint64_t patch = Ps3TimeBase();
    if (ok) {
        for (uint32_t i = g_fifo.slot_count; i-- > 0u;) {
            *g_fifo.slots[i].number =
                test->slot == SLOT_PIXEL ? NEW | i : BackEndOrder(NEW | i);
        }
        Sync();
    }
    round->patch_ticks = (uint32_t)(Ps3TimeBase() - patch);
    round->late = test->hold == HOLD_COPY && *Label(LABEL_HELD) == sequence;
    if (stop != 0u) {
        rsxFlushBuffer(g_fifo.ring);
    }
    *Label(LABEL_GO) = sequence;
    Sync();
    ok = WaitFor(LABEL_DONE, sequence) && ok;
    if (ok) {
        ReadRound(round);
    }
    return ok;
}

static uint32_t Middle(uint32_t *values, uint32_t count) {
    for (uint32_t i = 1u; i < count; ++i) {
        for (uint32_t j = i; j > 0u && values[j - 1u] > values[j]; --j) {
            const uint32_t held = values[j];
            values[j] = values[j - 1u];
            values[j - 1u] = held;
        }
    }
    return values[count / 2u];
}

static void RunCase(const FifoCase *test) {
    if (!ReportStart(SUITE, test->name)) {
        return;
    }
    if (g_fifo.stuck) {
        ReportSkip(SUITE, test->name, REPORT_REASON_UNAVAILABLE,
                   "the RSX did not finish a list before this one");
        return;
    }
    static uint32_t words[ROUNDS];
    static uint32_t methods[ROUNDS];
    static uint32_t ends[ROUNDS];
    uint32_t mixed = 0u;
    uint32_t lost = 0u;
    uint32_t late = 0u;
    uint32_t longest = 0u;
    uint32_t held = 0u; /* rounds that were in time: the others say nothing of how far it had read */
    for (uint32_t r = 0u; r < ROUNDS; ++r) {
        Round round;
        if (!RunRound(test, &round)) {
            g_fifo.stuck = true;
            char said[160];
            snprintf(said, sizeof(said),
                     "round %u: a label did not come within a second; GET %08x PUT %08x",
                     (unsigned)r, (unsigned)g_fifo.control->get, (unsigned)g_fifo.control->put);
            ReportCaseFrom(SUITE, test->name, CHECK_EXACT, REPORT_FROM_SPEC, false, said);
            return;
        }
        lost += round.lost;
        if (round.late) {
            ++late;
            continue;
        }
        words[held] = round.old_words;
        methods[held] = round.old_methods;
        ends[held] = round.end_at;
        ++held;
        mixed += round.mixed;
        longest = round.patch_ticks > longest ? round.patch_ticks : longest;
    }
    if (held == 0u) {
        ReportCaseFrom(SUITE, test->name, CHECK_EXACT, REPORT_FROM_SPEC, false,
                       "what held the RSX was over in every round before the last word was written");
        return;
    }
    char detail[256];
    int used = snprintf(detail, sizeof(detail), "words read ahead");
    for (uint32_t r = 0u; r < held && used > 0 && (size_t)used < sizeof(detail); ++r) {
        used += snprintf(detail + used, sizeof(detail) - (size_t)used, " %u", (unsigned)words[r]);
    }
    ReportNote("rsxfifo: %s: %s", test->name, detail);
    used = snprintf(detail, sizeof(detail), "first new word at byte");
    for (uint32_t r = 0u; r < held && used > 0 && (size_t)used < sizeof(detail); ++r) {
        used += snprintf(detail + used, sizeof(detail) - (size_t)used, " %u", (unsigned)ends[r]);
    }
    ReportNote("rsxfifo: %s: %s of its 128", test->name, detail);
    const uint32_t word_middle = Middle(words, held);
    const uint32_t method_middle = Middle(methods, held);
    snprintf(detail, sizeof(detail),
             "read ahead, least/middle/most: %u/%u/%u words, %u/%u/%u methods; first slot behind %u "
             "words; written over in %u us at most, %u rounds too late and left out; %u old behind a new "
             "one, %u lost",
             (unsigned)words[0], (unsigned)word_middle, (unsigned)words[held - 1u],
             (unsigned)methods[0], (unsigned)method_middle, (unsigned)methods[held - 1u],
             (unsigned)(g_fifo.slots[0].words - 1u),
             (unsigned)((uint64_t)longest * 1000000u / g_fifo.second), (unsigned)late,
             (unsigned)mixed, (unsigned)lost);
    // The judge: each slot landed, as the list had it or as the PPU wrote it. How far ahead the RSX
    // reads is the measurement.
    ReportCaseFrom(SUITE, test->name, CHECK_EXACT, REPORT_FROM_SPEC, lost == 0u,
                   detail);
}

static bool BringUp(void) {
    g_fifo.ring = Ps3ScreenRsxContext();
    if (g_fifo.ring == nullptr) {
        return false;
    }
    g_fifo.control = gcmGetControlRegister();
    g_fifo.memory = (uint8_t *)memalign(1024u * 1024u, MEMORY_BYTES);
    if (g_fifo.memory == nullptr ||
        gcmMapMainMemory(g_fifo.memory, MEMORY_BYTES, &g_fifo.memory_offset) != 0) {
        return false;
    }
    for (uint32_t i = 0u; i < 2u; ++i) {
        g_fifo.copy[i] = (uint8_t *)rsxMemalign(64u, COPY_PITCH * COPY_LINES);
        if (g_fifo.copy[i] == nullptr ||
            rsxAddressToOffset(g_fifo.copy[i], &g_fifo.copy_offset[i]) != 0) {
            return false;
        }
    }
    g_fifo.second = sysGetTimebaseFrequency();
    return g_fifo.control != nullptr && g_fifo.second != 0u;
}

void RunPs3RsxFifo(void) {
    if (!BringUp()) {
        for (uint32_t i = 0u; i < CASE_COUNT; ++i) {
            if (ReportStart(SUITE, CASES[i].name)) {
                ReportSkip(SUITE, CASES[i].name, REPORT_REASON_UNAVAILABLE,
                           Ps3ScreenWhy()[0] != '\0' ? Ps3ScreenWhy()
                                                     : "no memory that the RSX reaches");
            }
        }
        return;
    }
    for (uint32_t i = 0u; i < CASE_COUNT; ++i) {
        RunCase(&CASES[i]);
    }
}
