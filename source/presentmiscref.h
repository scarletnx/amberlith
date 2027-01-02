// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Portable, API-neutral specification judges ported from five test areas:
//   1. texfmt:  BC7 Mode 6 pure-integer block encoder & decoder (Khronos Data Format 1.3)
//   2. present: aspect-ratio fit rectangle, unorm quantization, viewport/scissor clip,
//               masked colour clear, depth compare & Porter-Duff blend
//   3. emummc:  GPT header/entry CRC-32, calibration CRC-16 nibble table, FAT12/FAT32
//               boot sector & cluster chain validation, partition alignment & overlap rules
//   4. dos:     VBE ModeInfoBlock RGB field parsing & pixel packing, MZ executable header
//               sizing & relocation bounds, PSP command tail & FAT 8.3 canonicalization,
//               freestanding memory/float semantics
//   5. input:   gameport one-shot axis calibration, axial/radial stick deadzones,
//               PS/2 set-1 scancode-to-HID decoder, button permutation & trigger threshold

// ---- 1. texfmt: BC7 Mode 6 --------------------------------------------------

void PmBc7EncodeMode6(const uint32_t px[16], uint32_t out[4]);
void PmBc7EncodeDirectMode6(uint32_t e0, uint32_t e1,
                            uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3,
                            uint32_t out[4]);
bool PmBc7DecodeMode6Texel(const uint32_t blk[4], uint32_t x, uint32_t y, uint32_t *rgba);

// ---- 2. present: fit, unorm, viewport/scissor, clearmask, depth/blend -------

typedef struct {
    uint16_t x;
    uint16_t y;
    uint16_t w;
    uint16_t h;
} PmRect16;

PmRect16 PmPresentFitRect(uint32_t surf_w, uint32_t surf_h,
                          uint32_t aspect_w, uint32_t aspect_h);

uint32_t PmSwUnormInt(float v, uint32_t bits);

typedef struct {
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;
} PmClipRect;

PmClipRect PmViewportScissorRect(float qx0, float qy0, float qx1, float qy1,
                                 float scale_x, float scale_y,
                                 float offset_x, float offset_y,
                                 PmClipRect scissor);
float PmViewportDepth(float z, float scale_z, float offset_z);

void PmClearSurfaceMasked(uint32_t *buf, uint32_t stride,
                          uint32_t rx, uint32_t ry, uint32_t rw, uint32_t rh,
                          uint32_t argb, uint32_t chan_mask);

typedef enum {
    PM_CMP_NEVER = 0,
    PM_CMP_LESS = 1,
    PM_CMP_EQUAL = 2,
    PM_CMP_LEQUAL = 3,
    PM_CMP_GREATER = 4,
    PM_CMP_NOTEQUAL = 5,
    PM_CMP_GEQUAL = 6,
    PM_CMP_ALWAYS = 7
} PmCompareOp;

bool PmDepthCompare(PmCompareOp op, uint32_t src, uint32_t dst);
uint32_t PmBlendSrcOver8(uint32_t src_rgba, uint32_t dst_rgba);

// ---- 3. emummc: GPT, CRC-16, FAT12/FAT32, partition alignment ---------------

uint32_t PmCrc32Ieee(const uint8_t *data, size_t len);
uint16_t PmCrc16Nibbles(const uint8_t *data, size_t len);

typedef struct {
    uint64_t first_lba;
    uint64_t last_lba;
    const char *name;
} PmGptPartSpec;

void PmGptBuild(uint8_t primary_hdr[512], uint8_t backup_hdr[512],
                uint8_t entries[128 * 128], uint64_t total_sectors,
                const PmGptPartSpec *parts, size_t part_count);
bool PmGptValidate(const uint8_t primary_hdr[512], const uint8_t backup_hdr[512],
                   const uint8_t entries[128 * 128], uint64_t total_sectors);

bool PmFat12BootAndEmptyFatOk(const uint8_t *boot, const uint8_t *fat0,
                              const uint8_t *fat1, uint64_t part_sectors);
bool PmFat32ChainWalkOk(const uint32_t *fat, uint32_t cluster_count,
                        uint32_t start_cluster, uint32_t *chain_len);
bool PmPartitionsAlignedNonOverlapping(uint64_t raw_offset_bytes,
                                       uint64_t first_usable_lba,
                                       uint64_t last_usable_lba,
                                       const PmGptPartSpec *parts,
                                       size_t part_count);

// ---- 4. dos: VBE fields, MZ header, PSP/FAT 8.3, freestanding helpers -------

typedef struct {
    uint8_t pos;
    uint8_t rshift;
    uint8_t lshift;
    uint8_t size;
    uint32_t mask;
} PmVbeChan;

typedef struct {
    uint32_t bpp;
    uint32_t bytes;
    PmVbeChan r;
    PmVbeChan g;
    PmVbeChan b;
} PmVbeFmt;

void PmVbeModeFmt(PmVbeFmt *fmt, const uint8_t *mode_info,
                  uint32_t bpp, uint16_t vbe_ver, bool linear);
uint32_t PmVbePack(const PmVbeFmt *fmt, uint32_t rgba);
void PmVbeStore(uint8_t *dst, const PmVbeFmt *fmt, uint32_t rgba);

bool PmMzImageSize(const uint8_t hdr[28], uint32_t file_size, uint32_t *image_bytes);
bool PmMzRelocInBounds(uint16_t rel_seg, uint16_t rel_off, uint32_t image_bytes);

bool PmPspValidate(const uint8_t psp[256], uint8_t *tail_len);
bool PmFat83Canonical(const char *src, char out[11]);

void *PmMemmove(void *dst, const void *src, size_t n);
int PmMemcmp(const void *a, const void *b, size_t n);
float PmFabsf(float x);
float PmCopysignf(float mag, float sgn);
float PmTruncf(float x);
float PmFloorf(float x);

// ---- 5. input: gameport axis, deadzone, PS/2 set-1 HID, button/trigger ------

int32_t PmGameportAxis(uint64_t raw, uint64_t lo, uint64_t mid, uint64_t hi);
uint64_t PmGameportLo(uint64_t mid);
uint64_t PmGameportHi(uint64_t mid);

int16_t PmDeadzoneAxial(int16_t v, int16_t dz);
void PmDeadzoneRadial(int16_t ix, int16_t iy, int16_t dz, int16_t *ox, int16_t *oy);

typedef struct {
    bool e0;
} PmSet1Decoder;

// Decodes one PS/2 set-1 scancode byte. Returns true when a key event is produced:
// usage receives the HID usage ID (page 0x07), down is true on make and false on break.
bool PmSet1Feed(PmSet1Decoder *dec, uint8_t byte, uint16_t *usage, bool *down);

uint32_t PmPermuteButtons16(uint32_t bits, const uint8_t map[16]);
bool PmTriggerDigital(int16_t axis, int16_t threshold);
int16_t PmDigitalTrigger(bool pressed);

#ifdef __cplusplus
}
#endif
