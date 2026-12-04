// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/messagebox/poll.c (97469ff) in this program's C (docs/Autotests.md, "The port"): an
// IOP module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../../at_iop.h"
#include <thmsgbx.h>
#include "mbx-common.h"

typedef struct {
	s32 id;
	s32 mbxId;
} THREAD_PARAM;

void basicPollingTest() {
	static const int msgCount = 3;
	int i = 0;
	MSG msg[msgCount];
	
	iop_mbx_t mbxInfo = {};
	mbxInfo.option = 0;
	mbxInfo.attr   = MBA_THFIFO | MBA_MSFIFO;
	s32 mbxId = CreateMbx(&mbxInfo);
	
	{
		s32 result = PollMbx(NULL, mbxId);
		AtPrintf("  polling from empty box: %d\n", result);
	}
	
	for (i = 0; i < msgCount; i++) {
		memset(&msg[i], 0, sizeof(MSG));
		msg[i].header.priority = msgCount - i;
		msg[i].payload         = i + 1;
		SendMbx(mbxId, &msg[i]);
	}
	
	AtPrintf("  box contents before polling: ");
	printMbx(mbxId);
	
	{
		MSG* msg = NULL;
		s32 result = PollMbx((void**)&msg, mbxId);
		AtPrintf("  polling from non-empty box: %d, message: %d\n", 
			result, msg->payload);
	}
	
	AtPrintf("  box contents after polling: ");
	printMbx(mbxId);
	
	DeleteMbx(mbxId);
}

int AtIopMain(int argc, char **argv) {
	AtPrintf("-- TEST BEGIN\n");
	
	AtPrintf("basic polling:\n");
	basicPollingTest();

	AtPrintf("invalid params:\n");
	{
		s32 result = PollMbx(NULL, ~0);
		AtPrintf("  polling message from invalid box: %d\n", result);
		
		//Polling into a null pointer seems to work (returns 0 and message is dequeued)
		//but it will probably have dangerous side effects because memory at address 0
		//will be modified.
		//result = PollMbx(NULL, mbxId);
	}
	
	AtPrintf("-- TEST END\n");
	return 0;
}
