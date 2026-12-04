// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/thread/create.c (97469ff) in this program's C (docs/Autotests.md, "The port"): an IOP
// module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../../at_iop.h"
#include <thbase.h>

void nullThreadProc(u32 param) {
	//Do nothing
}

void printThreadInfo(s32 threadId) {
	iop_thread_info_t threadStat;
	memset(&threadStat, 0, sizeof(iop_thread_info_t));
	s32 result = ReferThreadStatus(threadId, &threadStat);
	if (result >= 0) {
		AtPrintf("attr: %08x, option: %08x, stack size: %08x, init prio: %02x, curr prio: %02x, status: %02x, ", 
			threadStat.attr, threadStat.option, threadStat.stackSize, 
			threadStat.initPriority, threadStat.currentPriority, threadStat.status);
		if(threadStat.entry == &nullThreadProc) {
			AtPrintf("entry: &nullThreadProc");
		} else {
			AtPrintf("entry: %08x", threadStat.entry);
		}
		AtPrintf("\n");
	} else {
		AtPrintf("refer failed -> result: %d\n", result);
	}
}


void createThread(s32 attr, void *entry, s32 prio, s32 stackSize, u32 option) {
	iop_thread_t threadParam;
	memset(&threadParam, 0, sizeof(iop_thread_t));
	threadParam.attr      = attr;
	threadParam.thread    = entry;
	threadParam.priority  = prio;
	threadParam.stacksize = stackSize;
	threadParam.option    = option;
	
	s32 thId = CreateThread(&threadParam);
	
	if(thId > 0) {
		AtPrintf("  succeeded -> ");
		printThreadInfo(thId);
		DeleteThread(thId);
	} else {
		AtPrintf("  failed -> result: %d\n", thId);
	}
}

int AtIopMain(int argc, char **argv) {
	AtPrintf("-- TEST BEGIN\n");
	
	AtPrintf("valid:\n");
	createThread(TH_C, &nullThreadProc, 10, 0x800, 0x01234567);
	
	AtPrintf("huge stack size (~0):\n");
	createThread(0, &nullThreadProc, 10, ~0, 0);
	
	AtPrintf("small stack size (300):\n");
	createThread(0, &nullThreadProc, 10, 300, 0);
	
	AtPrintf("invalid attr (~0):\n");
	createThread(~0, &nullThreadProc, 10, 0x800, 0);
	
	//TH_NO_FILLSTACK and TH_CLEAR_STACK are defined in ps2sdk, but don't seem to be supported
	//(Might be due to BIOS version differences)
	
	AtPrintf("known attribute (TH_NO_FILLSTACK):\n");
	createThread(TH_NO_FILLSTACK, &nullThreadProc, 10, 0x800, 0);
	
	AtPrintf("known attribute (TH_CLEAR_STACK):\n");
	createThread(TH_CLEAR_STACK, &nullThreadProc, 10, 0x800, 0);
	
	AtPrintf("known valid attributes (TH_UMODE | TH_ASM | TH_C):\n");
	createThread(TH_UMODE | TH_ASM | TH_C, &nullThreadProc, 10, 0x800, 0);
	
	AtPrintf("invalid entry point (NULL):\n");
	createThread(0, NULL, 10, 0x800, 0);
	
	AtPrintf("invalid entry point (3):\n");
	createThread(0, (void*)3, 10, 0x800, 0);
	
	AtPrintf("invalid entry point (~3):\n");
	createThread(0, (void*)~3, 10, 0x800, 0);
	
	AtPrintf("invalid priority (0):\n");
	createThread(0, &nullThreadProc, 0, 0x800, 0);
	
	AtPrintf("invalid priority (127):\n");
	createThread(0, &nullThreadProc, 127, 0x800, 0);
	
	AtPrintf("-- TEST END\n");
	return 0;
}
