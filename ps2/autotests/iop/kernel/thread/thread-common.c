// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/thread/thread-common.c (97469ff) in this program's C (docs/Autotests.md, "The port"):
// what its folder's programs share, linked into each one's module (ps2.mk). The suite's notice is in
// ps2/autotests/LICENSE.md.

#include "../../at_iop.h"
#include <thbase.h>
#include "thread-common.h"

s32 getThreadPriority(s32 threadId) {
	iop_thread_info_t threadStat;
	memset(&threadStat, 0, sizeof(iop_thread_info_t));
	int result = ReferThreadStatus(threadId, &threadStat);
	if (result >= 0) {
		return threadStat.currentPriority;
	} else {
		return -1;
	}
}

s32 createTestThread(void *entry, s32 prio, u32 stackSize) {
	iop_thread_t threadParam;
	memset(&threadParam, 0, sizeof(iop_thread_t));
	threadParam.attr      = TH_C;
	threadParam.thread    = entry;
	threadParam.priority  = prio;
	threadParam.stacksize = stackSize;
	return CreateThread(&threadParam);
}
