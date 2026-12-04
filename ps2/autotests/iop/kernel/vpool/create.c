// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/vpool/create.c (97469ff) in this program's C (docs/Autotests.md, "The port"): an IOP
// module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../../at_iop.h"
#include <thpool.h>
#include "vpl-common.h"

void createVpl(u32 attr, u32 option, s32 size) {
	iop_vpl_param vplParam = {};
	vplParam.attr   = attr;
	vplParam.option = option;
	vplParam.size   = size;
	
	s32 vplId = CreateVpl(&vplParam);

	if(vplId > 0) {
		AtPrintf("  succeeded -> ");
		printVpl(vplId);
		DeleteVpl(vplId);
	} else {
		AtPrintf("  failed -> result: %d\n", vplId);
	}
}

int AtIopMain(int argc, char **argv) {
	AtPrintf("-- TEST BEGIN\n");
	
	AtPrintf("valid:\n");
	createVpl(VA_THFIFO | VA_MEMBTM, 0x1234, 0x2000);
	
	AtPrintf("bad attr (2):\n");
	createVpl(2, 0x1234, 0x2000);
	
	AtPrintf("bad attr (~0):\n");
	createVpl(~0, 0x1234, 0x2000);
	
	AtPrintf("bad alloc (huge):\n");
	createVpl(VA_THFIFO | VA_MEMBTM, 0x1234, 0x20000000);
	
	AtPrintf("bad alloc (negative):\n");
	createVpl(VA_THFIFO | VA_MEMBTM, 0x1234, -0x2000);
	
	AtPrintf("bad attr & bad alloc:\n");
	createVpl(~0, 0x1234, -0x2000);
	
	AtPrintf("-- TEST END\n");
	return 0;
}
