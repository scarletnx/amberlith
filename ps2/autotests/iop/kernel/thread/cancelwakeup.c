// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/thread/cancelwakeup.c (97469ff) in this program's C (docs/Autotests.md, "The port"):
// an IOP module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../../at_iop.h"
#include <thbase.h>
#include "thread-common.h"

#define STACK_SIZE 0x800

void doCancelWakeupThread(int threadId) {
	int result = CancelWakeupThread(threadId);
	if(result >= 0) {
		AtSchedf("succeeded -> result: %d\n", result);
	} else {
		AtSchedf("failed -> result: %d\n", result);
	}
}

void nullThreadProc(u32 param) {
	//Do nothing
}

void cancelThreadProc(u32 param) {
	AtSchedf("  cancel wakeup self thread: ");
	doCancelWakeupThread(TH_SELF);
	
	AtSchedf("  cancel wakeup self thread after cancelling: ");
	doCancelWakeupThread(TH_SELF);
}

int generateDeletedThreadId() {
	int threadId = createTestThread((void*)&nullThreadProc, 64, STACK_SIZE);
	StartThread(threadId, 0);
	
	//Let the thread execute (terminate doesn't seem to work properly otherwise)
	DelayThread(1);
	
	TerminateThread(threadId);
	DeleteThread(threadId);
	
	return threadId;
}

int AtIopMain(int argc, char **argv) {
	AtPrintf("-- TEST BEGIN\n");
	
	{
		AtSchedf("self thread:\n");
		
		int threadId = createTestThread((void*)&cancelThreadProc, 64, STACK_SIZE);
		
		StartThread(threadId, 0);
		WakeupThread(threadId);
		WakeupThread(threadId);
		WakeupThread(threadId);
		WakeupThread(threadId);
		DelayThread(100);
		
		TerminateThread(threadId);
		DeleteThread(threadId);
		
		AtFlushSchedf();
	}
	
	{
		AtSchedf("standard usage:\n");
		
		int threadId = createTestThread((void*)&nullThreadProc, 64, STACK_SIZE);
		StartThread(threadId, 0);
		
		AtSchedf("  cancel wakeup after starting: ");
		doCancelWakeupThread(threadId);
		
		WakeupThread(threadId);
		WakeupThread(threadId);
		WakeupThread(threadId);
		
		AtSchedf("  cancel wakeup after wakeups: ");
		doCancelWakeupThread(threadId);
		
		AtSchedf("  cancel wakeup after cancelling: ");
		doCancelWakeupThread(threadId);
		
		TerminateThread(threadId);
		DeleteThread(threadId);
		
		AtFlushSchedf();
	}
	
	{
		int deletedThreadId = generateDeletedThreadId();
		
		AtSchedf("corner cases:\n");
		
		AtSchedf("  cancel wakeup with invalid thread id: ");
		doCancelWakeupThread(deletedThreadId);
		
		AtFlushSchedf();
	}
	
	AtPrintf("-- TEST END\n");
	
	return 0;
}
