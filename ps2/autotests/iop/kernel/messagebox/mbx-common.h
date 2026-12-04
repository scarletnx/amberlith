// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/messagebox/mbx-common.h (97469ff) in this program's C (docs/Autotests.md, "The port"):
// what its folder's programs share, linked into each one's module (ps2.mk). The suite's notice is in
// ps2/autotests/LICENSE.md.

#ifndef MBX_COMMON_H
#define MBX_COMMON_H

typedef struct {
	iop_message_t header;
	u32           payload;
} MSG;

u32 getThreadPriority(s32 threadId);
void printMbx(s32 mbxId);

#endif
