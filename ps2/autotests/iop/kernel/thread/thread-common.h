// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/thread/thread-common.h (97469ff) in this program's C (docs/Autotests.md, "The port"):
// what its folder's programs share, linked into each one's module (ps2.mk). The suite's notice is in
// ps2/autotests/LICENSE.md.

#ifndef THREAD_COMMON_H
#define THREAD_COMMON_H

s32 getThreadPriority(s32 threadId);
s32 createTestThread(void *entry, s32 prio, u32 stackSize);

#endif
