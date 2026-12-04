// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/thread/delete.c (97469ff) in this program's C (docs/Autotests.md, "The port"): an IOP
// module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../../at_iop.h"
#include <kerr.h>
#include <thbase.h>
#include "thread-common.h"

#define STACK_SIZE 0x800

void nullThreadProc(u32 param) {
	//Do nothing
}

void sleepThreadProc(u32 param) {
	SleepThread();
}

void doDeleteThread(int threadId) {
	int result = DeleteThread(threadId);
	if(result == KE_OK) {
		AtSchedf("succeeded\n");
	} else {
		AtSchedf("failed -> result: %d\n", result);
	}
}

int AtIopMain(int argc, char **argv) {
	AtPrintf("-- TEST BEGIN\n");
	
	int currentThreadPriority = getThreadPriority(TH_SELF);
	
	{
		AtSchedf("self thread:\n");
		
		AtSchedf("  delete (with TH_SELF): ");
		doDeleteThread(TH_SELF);
		
		AtSchedf("  delete (with current tid): ");
		doDeleteThread(GetThreadId());
		
		AtFlushSchedf();
	}
	
	{
		AtSchedf("low prio thread:\n");
		
		int threadId = createTestThread((void*)&nullThreadProc, currentThreadPriority + 1, STACK_SIZE);
		AtSchedf("  delete before start: ");
		doDeleteThread(threadId);
		
		threadId = createTestThread((void*)&nullThreadProc, currentThreadPriority + 1, STACK_SIZE);
		StartThread(threadId, 0);
		AtSchedf("  delete after start: ");
		doDeleteThread(threadId);
		
		//Let the thread execute (terminate doesn't seem to work properly otherwise)
		DelayThread(1);
		
		TerminateThread(threadId);
		AtSchedf("  delete after terminate: ");
		doDeleteThread(threadId);
		
		AtSchedf("  delete after delete: ");
		doDeleteThread(threadId);
		
		AtFlushSchedf();
	}
	
	{
		AtSchedf("waiting thread:\n");
		
		int threadId = createTestThread((void*)&sleepThreadProc, currentThreadPriority - 1, STACK_SIZE);
		StartThread(threadId, 0);
		
		AtSchedf("  delete after start: ");
		doDeleteThread(threadId);
		
		TerminateThread(threadId);
		AtSchedf("  delete after terminate: ");
		doDeleteThread(threadId);
		
		AtFlushSchedf();
	}
	
	{
		AtSchedf("corner cases:\n");
		
		AtSchedf("  delete with invalid tid: ");
		doDeleteThread(~0);

		AtFlushSchedf();
	}
	
	AtPrintf("-- TEST END\n");
	
	return 0;
}
