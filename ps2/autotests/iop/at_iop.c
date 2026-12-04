// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The start of every IOP program of the port (at_iop.h): the EE loads the
// module from a buffer with `amberlith.out=` and the EE address its output goes
// to; the program runs as the suite's _start ran, its printf caught here, then
// the output goes to that address through the SIF's DMA before the start
// returns, with the program's own return value. Before the program runs, the
// same address gets a head that says the start began, so the EE can tell a
// program that hangs from a module that never started.

#include "at_iop.h"
#include "at_imports.h"

IRX_ID("amberlith_at", 1, 0);

// What one program may print, and its schedf buffer: the console's longest
// output for an IOP program is 12038 bytes (cpu/iop/alu), its longest line 168
#define AT_IOP_CAPTURE (16u * 1024u)
#define AT_IOP_SCHEDF (16u * 1024u)
// The most one call may write: vsprintf takes no size, so a call starts only
// with this much left
#define AT_IOP_CALL 2048u
// The block's first quadword, which the EE reads (autotests.c's AtRunIop):
// "ATIO", the bytes the program printed, whether it printed more than the
// buffer keeps, and its start's return value
#define AT_IOP_MAGIC 0x4F495441u
#define AT_IOP_HEAD 16u
// The head sent before the program runs, "ATIS" and three noughts
#define AT_IOP_STARTED 0x53495441u

static struct {
  // Its first AT_IOP_HEAD bytes the head, then the output
  char *block;
  u32 length;
  u32 overflow;
  char *schedf;
  u32 scheduled;
} g_at_iop;

static void Append(char *buffer, u32 size, u32 *length, const char *format,
                   va_list args) {
  if (buffer == NULL || size - *length < AT_IOP_CALL) {
    g_at_iop.overflow = 1u;
    return;
  }
  *length += (u32)vsprintf(buffer + *length, format, args);
}

void AtPrintf(const char *format, ...) {
  va_list args;
  va_start(args, format);
  Append(g_at_iop.block == NULL ? NULL : g_at_iop.block + AT_IOP_HEAD,
         AT_IOP_CAPTURE, &g_at_iop.length, format, args);
  va_end(args);
}

void AtSchedf(const char *format, ...) {
  va_list args;
  va_start(args, format);
  Append(g_at_iop.schedf, AT_IOP_SCHEDF, &g_at_iop.scheduled, format, args);
  va_end(args);
}

void AtFlushSchedf(void) {
  if (g_at_iop.schedf != NULL && g_at_iop.block != NULL) {
    const u32 left = AT_IOP_CAPTURE - g_at_iop.length;
    const u32 taken = g_at_iop.scheduled < left ? g_at_iop.scheduled : left;
    memcpy(g_at_iop.block + AT_IOP_HEAD + g_at_iop.length, g_at_iop.schedf,
           taken);
    g_at_iop.length += taken;
    if (taken < g_at_iop.scheduled) {
      g_at_iop.overflow = 1u;
    }
  }
  if (g_at_iop.schedf != NULL) {
    g_at_iop.schedf[0] = '\0';
  }
  g_at_iop.scheduled = 0u;
}

// A transfer of the block's first SIZE bytes, whole quadwords, to the EE's
// address OUT, waited for
static void Send(u32 out, u32 size) {
  SifDmaTransfer_t transfer = {
      .src = g_at_iop.block,
      .dest = (void *)out,
      .size = (int)((size + 15u) & ~15u),
      .attr = 0,
  };
  int state = 0;
  CpuSuspendIntr(&state);
  const int id = (int)sceSifSetDma(&transfer, 1);
  CpuResumeIntr(state);
  while (id != 0 && sceSifDmaStat(id) >= 0) {
  }
}

// The EE's address after `amberlith.out=`, in hex, or 0
static u32 OutAddress(int argc, char *argv[]) {
  static const char KEY[] = "amberlith.out=";
  for (int i = 0; i < argc; ++i) {
    if (strncmp(argv[i], KEY, sizeof(KEY) - 1u) != 0) {
      continue;
    }
    u32 value = 0u;
    for (const char *c = argv[i] + sizeof(KEY) - 1u; *c != '\0'; ++c) {
      const int digit = *c >= '0' && *c <= '9'   ? *c - '0'
                        : *c >= 'a' && *c <= 'f' ? *c - 'a' + 10
                        : *c >= 'A' && *c <= 'F' ? *c - 'A' + 10
                                                 : -1;
      if (digit < 0) {
        return 0u;
      }
      value = value * 16u + (u32)digit;
    }
    return value;
  }
  return 0u;
}

int _start(int argc, char *argv[]) {
  const u32 out = OutAddress(argc, argv);
  g_at_iop.block =
      AllocSysMemory(ALLOC_FIRST, (int)(AT_IOP_HEAD + AT_IOP_CAPTURE), NULL);
  g_at_iop.schedf = AllocSysMemory(ALLOC_FIRST, (int)AT_IOP_SCHEDF, NULL);
  if (g_at_iop.schedf != NULL) {
    g_at_iop.schedf[0] = '\0';
  }
  u32 *const head = (u32 *)g_at_iop.block;
  const bool sends = g_at_iop.block != NULL && out != 0u;
  if (sends) {
    head[0] = AT_IOP_STARTED;
    head[1] = 0u;
    head[2] = 0u;
    head[3] = 0u;
    Send(out, AT_IOP_HEAD);
  }
  const int result = AtIopMain(argc, argv);
  if (sends) {
    head[0] = AT_IOP_MAGIC;
    head[1] = g_at_iop.length;
    head[2] = g_at_iop.overflow;
    head[3] = (u32)result;
    Send(out, AT_IOP_HEAD + g_at_iop.length);
  }
  if (g_at_iop.schedf != NULL) {
    FreeSysMemory(g_at_iop.schedf);
  }
  if (g_at_iop.block != NULL) {
    FreeSysMemory(g_at_iop.block);
  }
  return result;
}
