// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/vpool/vpl-common.c (97469ff) in this program's C (docs/Autotests.md, "The port"): what
// its folder's programs share, linked into each one's module (ps2.mk). The suite's notice is in
// ps2/autotests/LICENSE.md.

#include "../../at_iop.h"
#include <thpool.h>
#include "vpl-common.h"

void printVpl(s32 vplId) {
	iop_vpl_info_t vplInfo;
	memset(&vplInfo, 0, sizeof(iop_vpl_info_t));
	s32 result = ReferVplStatus(vplId, &vplInfo);
	if(result >= 0) {
		AtPrintf("attr: %x, option: %x, wait threads: %d, size: %d, free size: %d\n", 
			vplInfo.attr, vplInfo.option, vplInfo.numWaitThreads, vplInfo.size, vplInfo.freeSize);
	} else {
		AtPrintf("failed (%d)\n", result);
	}
}
