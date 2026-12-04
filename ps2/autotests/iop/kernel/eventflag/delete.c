// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/eventflag/delete.c (97469ff) in this program's C (docs/Autotests.md, "The port"): an
// IOP module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../../at_iop.h"
#include <kerr.h>
#include <thevent.h>
#include <thbase.h>

#define STACK_SIZE 0x800

typedef struct {
	int eventFlagId;
	s32 waitEventFlagResult;
} WAIT_THREAD_PARAMS;

void waitThreadProc(WAIT_THREAD_PARAMS* params) {
	params->waitEventFlagResult = WaitEventFlag(params->eventFlagId, ~0, WEF_OR | WEF_CLEAR, NULL);
}

int createTestThread(void *entry, int prio, u32 stackSize) {
	iop_thread_t threadParam;
	memset(&threadParam, 0, sizeof(iop_thread_t));
	threadParam.attr      = TH_C;
	threadParam.thread    = entry;
	threadParam.priority  = prio;
	threadParam.stacksize = stackSize;
	return CreateThread(&threadParam);
}

int getThreadPriority(int threadId) {
	iop_thread_info_t threadStat;
	memset(&threadStat, 0, sizeof(iop_thread_info_t));
	int result = ReferThreadStatus(threadId, &threadStat);
	if (result >= 0) {
		return threadStat.currentPriority;
	} else {
		return -1;
	}
}

int createTestEventFlag() {
	iop_event_t eventFlagParams;
	memset(&eventFlagParams, 0, sizeof(eventFlagParams));
	return CreateEventFlag(&eventFlagParams);
}

int generateDeletedEventFlagId() {
	int eventFlagId = createTestEventFlag();
	DeleteEventFlag(eventFlagId);
	return eventFlagId;
}

void doDeleteEventFlag(int eventFlagId) {
	int result = DeleteEventFlag(eventFlagId);
	if(result == KE_OK) {
		AtSchedf("succeeded\n");
	} else {
		AtSchedf("failed -> result: %d\n", result);
	}
}

int AtIopMain(int argc, char **argv) {
	AtPrintf("-- TEST BEGIN\n");
	
	{
		AtSchedf("unused event flag:\n");
		
		int eventFlagId = createTestEventFlag();
		
		AtSchedf("  delete after creation: ");
		doDeleteEventFlag(eventFlagId);
		
		AtFlushSchedf();
	}
	
	{
		AtSchedf("used event flag:\n");
		
		int eventFlagId = createTestEventFlag();
		
		WAIT_THREAD_PARAMS waitThreadParams;
		waitThreadParams.eventFlagId         = eventFlagId;
		waitThreadParams.waitEventFlagResult = 0;
		
		int currentThreadPriority = getThreadPriority(TH_SELF);
		int threadId = createTestThread((void*)&waitThreadProc, currentThreadPriority - 1, STACK_SIZE);
		StartThread(threadId, &waitThreadParams);
		
		AtSchedf("  delete while thread is waiting: ");
		doDeleteEventFlag(eventFlagId);
		
		AtSchedf("  WaitEventFlag returned: %d\n", waitThreadParams.waitEventFlagResult);
		
		//DeleteThread should succeed since WaitEventFlag will abort due to the
		//event flag being deleted and the thread being put in a dormant state
		int deleteThreadResult = DeleteThread(threadId);
		AtSchedf("  DeleteThread returned: %d\n", deleteThreadResult);
	}
	
	{
		AtSchedf("corner cases:\n");
		
		AtSchedf("  delete with invalid id: ");
		doDeleteEventFlag(0);
		
		AtSchedf("  delete with deleted id: ");
		int eventFlagId = generateDeletedEventFlagId();
		doDeleteEventFlag(eventFlagId);
		
		AtFlushSchedf();
	}
	
	AtPrintf("-- TEST END\n");
	
	return 0;
}
