// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// The judges of the DS's display capture suite (nds/capture.c,
/// docs/families/Graphics.md#ndscapture): the capture unit writes what engine A shows, or a bitmap
/// in VRAM, or a blend of the two, back into a VRAM bank the processor reads, so a picture of the
/// DS can be judged dot for dot. The rules are GBATEK's "DS Video Capture and Main Memory Display
/// Mode" and its 3D pages. Pure functions of what the suite read, touching nothing but snprintf, so
/// the reference suite pins them on the host.

/// A 128 KiB VRAM bank, in halfwords, and one step of the capture's read and write offsets (32 KiB).
#define NDSCAPTURE_BANK_DOTS 65536u
#define NDSCAPTURE_OFFSET_DOTS 16384u
/// The screen, and a frame's lines: 263, the last 71 of them V-Blank.
#define NDSCAPTURE_WIDTH 256u
#define NDSCAPTURE_HEIGHT 192u
#define NDSCAPTURE_LINES 263u
/// The line the enable bit clears in, whatever the capture's size.
#define NDSCAPTURE_DONE_LINE 192u
/// What the bank holds before a capture: a dot the capture should not have written still has it.
#define NDSCAPTURE_FILL 0x2A95u

/// DISPCAPCNT's capture source, bits 29 and 30.
typedef enum {
    NDSCAPTURE_A = 0,
    NDSCAPTURE_B = 1,
    NDSCAPTURE_BLEND = 2,
} NdsCaptureSource;

/// One capture as DISPCAPCNT asks for it.
typedef struct {
    /// 0 to 3: 128x128, 256x64, 256x128, 256x192.
    uint32_t size;
    NdsCaptureSource source;
    /// The 32 KiB steps the bank is written from, and source B's bank is read from.
    uint32_t write_offset;
    uint32_t read_offset;
    /// The blend's factors, 0 to 16.
    uint32_t eva;
    uint32_t evb;
    /// Source A is the 3D screen alone.
    bool a_is_3d;
    /// Engine A shows a VRAM bank (DISPCNT's display mode 2), where the read offset is ignored.
    bool vram_display;
} NdsCaptureSetup;

/// DISPCAPCNT for @p setup, writing VRAM bank @p bank (0 to 3, A to D), its enable bit set.
uint32_t NdsCaptureControl(const NdsCaptureSetup *setup, uint32_t bank);
/// The dots of a line and the lines a capture of @p size (0 to 3) has.
uint32_t NdsCaptureWidth(uint32_t size);
uint32_t NdsCaptureHeight(uint32_t size);

/// The picture the suite shows as source A at dot @p x, @p y: bit 15, a direct-colour bitmap's
/// alpha, set on every dot, no two neighbours alike.
uint16_t NdsCaptureDotA(uint32_t x, uint32_t y);
/// Halfword @p index of the bank the suite gives as source B: both values of bit 15.
uint16_t NdsCaptureDotB(uint32_t index);

/// GBATEK's blend of two dots, each channel the sum of the channels times their alphas and factors
/// over 16, @p rounding (0 or 8) added first; the alpha set where a dot with a factor has it.
uint16_t NdsCaptureBlend(uint16_t a, uint16_t b, uint32_t eva, uint32_t evb, uint32_t rounding);

/// The whole bank after a capture of NdsCaptureDotA's picture, NdsCaptureDotB's bank or both, from
/// a bank full of NDSCAPTURE_FILL: every dot of the capture where the setup puts it, its lines
/// one after another, wrapping to the bank's start, and every other halfword as it was. GBATEK
/// gives a blend's sum over 16 and not how the remainder goes, so a blend that drops it on every dot
/// and one that rounds to nearest on every dot both pass.
bool NdsCaptureJudgeDots(const volatile uint16_t *bank, const NdsCaptureSetup *setup, char *out,
                         size_t out_size);

/// The whole bank after a 256x192 capture, at offset 0, of a 3D screen with nothing drawn: every
/// dot @p colour, or, when @p alpha is false, every dot's bit 15 clear, its colour not judged.
bool NdsCaptureJudgeRear(const volatile uint16_t *bank, uint16_t colour, bool alpha, char *out,
                         size_t out_size);

/// What a suite's picture has at dot @p x, @p y, worked out from @p context: the colour in bits 0 to
/// 14, and nothing of bit 15.
typedef uint16_t (*NdsCaptureExpected)(const void *context, uint32_t x, uint32_t y);

/// The whole bank after a 256x192 capture, at offset 0, of engine A's graphics: every dot what
/// @p expected gives, bit 15 set, as a capture of the graphics writes it.
bool NdsCaptureJudgePicture(const volatile uint16_t *bank, NdsCaptureExpected expected,
                            const void *context, char *out, size_t out_size);

/// A rectangle of dots, @p right and @p bottom the first ones past it.
typedef struct {
    uint32_t left;
    uint32_t top;
    uint32_t right;
    uint32_t bottom;
} NdsCaptureRect;

/// How far from a polygon's edge, in dots, a dot has to be to be judged.
#define NDSCAPTURE_EDGE 2u

/// A 256x192 capture, at offset 0, of one polygon over the rear plane: @p inside on every dot of
/// @p rect at least NDSCAPTURE_EDGE dots from its edges, @p outside on every dot as far outside it.
bool NdsCaptureJudgePolygon(const volatile uint16_t *bank, const NdsCaptureRect *rect,
                            uint16_t inside, uint16_t outside, char *out, size_t out_size);

/// The enable bit watched from the write that set it to the first read that had it clear.
typedef struct {
    /// The line the bit was set on, and whether the first read after gave it set.
    uint32_t set_line;
    bool read_set;
    /// Whether it ever cleared; the line it first read clear on; how often VCOUNT went back to 0
    /// between the two.
    bool cleared;
    uint32_t clear_line;
    uint32_t wraps;
} NdsCaptureBusy;

/// The bit stays set from the write, through the next line 0, to line 192 of that frame.
bool NdsCaptureJudgeBusy(const NdsCaptureBusy *busy, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
