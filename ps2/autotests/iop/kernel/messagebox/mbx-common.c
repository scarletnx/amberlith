// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/messagebox/mbx-common.c (97469ff) in this program's C (docs/Autotests.md, "The port"):
// what its folder's programs share, linked into each one's module (ps2.mk). The suite's notice is in
// ps2/autotests/LICENSE.md.

#include "../../at_iop.h"
#include <thbase.h>
#include <thmsgbx.h>
#include "mbx-common.h"

u32 getThreadPriority(s32 threadId) {
	iop_thread_info_t threadInfo = {};
	ReferThreadStatus(threadId, &threadInfo);
	return threadInfo.currentPriority;
}

void printMbx(s32 mbxId) {
	iop_mbx_status_t mbxInfo;
	memset(&mbxInfo, 0, sizeof(iop_mbx_status_t));
	s32 result = ReferMbxStatus(mbxId, &mbxInfo);
	if (result >= 0) {
		MSG* message = (MSG*)mbxInfo.topPacket;
		u32 i = 0;
		//reserved[0] and reserved[1] from iop_mbx_status_t are not 
		//logged because they are not set by ReferMbxStatus
		AtPrintf("attr: %x, option: %x, wait threads: %d, messages: %d", 
			mbxInfo.attr, mbxInfo.option, mbxInfo.numWaitThreads, mbxInfo.numMessage);
		if (mbxInfo.numMessage != 0) {
			AtPrintf(" -> ");
		}
		for (i = 0; i < mbxInfo.numMessage; i++) {
			AtPrintf("{ payload: %d, priority: %d }", message->payload, message->header.priority);
			if((i + 1) != mbxInfo.numMessage) {
				AtPrintf(", ");
			}
			message = (MSG*)message->header.next;
		}
		AtPrintf("\n");
	} else {
		AtPrintf("  failed (%d)\n", result);
	}
}
