// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/vpool/pallocate.c (97469ff) in this program's C (docs/Autotests.md, "The port"): an
// IOP module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../../at_iop.h"
#include <thpool.h>
#include "vpl-common.h"

static const s32 g_allocSizes[] = {
	0x80, 0x81, 0x82, 0x83, 
	0x84, 0x85, 0x86, 0x87, 
	0x88, 0x89, 0x8A, 0x8B,
	0x8C, 0x8D, 0x8E, 0x8F,
	0x100, 0x800, 0x1000, 0x8000,
	-0x1, -0x5, -0x8, -0x80
};

void doAllocate(u32 vplId, s32 size) {
	void *ptr = pAllocateVpl(vplId, size);
	s32 result = (s32)ptr;
	if(result >= 0) {
		AtPrintf("  succeeded -> ");
		printVpl(vplId);
		FreeVpl(vplId, ptr);
	} else {
		AtPrintf("  failed -> result (%d)\n", result);
	}
} 

void testSingleAllocs() {
	iop_vpl_param vplParam = {};
	vplParam.attr   = VA_THFIFO;
	vplParam.option = 0;
	vplParam.size   = 0x1000;
	
	s32 vplId = CreateVpl(&vplParam);
	
	s32 i = 0;
	for(i = 0; i < ARRAY_SIZE(g_allocSizes); i++) {
		s32 allocSize = g_allocSizes[i];
		AtPrintf("  allocate %d bytes:\n", allocSize);
		AtPrintf("  "); doAllocate(vplId, allocSize);
	}
	
	DeleteVpl(vplId);
}

void testMultiAllocs() {
	iop_vpl_param vplParam = {};
	vplParam.attr   = VA_THFIFO;
	vplParam.option = 0;
	vplParam.size   = 0x1000;
	
	s32 vplId = CreateVpl(&vplParam);
	
	pAllocateVpl(vplId, 0x800);
	pAllocateVpl(vplId, 0x400);
	pAllocateVpl(vplId, 0x200);
	pAllocateVpl(vplId, 0x100);
	
	s32 i = 0;
	for(i = 0; i < ARRAY_SIZE(g_allocSizes); i++) {
		s32 allocSize = g_allocSizes[i];
		AtPrintf("  allocate %d bytes:\n", allocSize);
		AtPrintf("  "); doAllocate(vplId, allocSize);
	}
	
	DeleteVpl(vplId);
}

int AtIopMain(int argc, char **argv) {
	AtPrintf("-- TEST BEGIN\n");
	
	AtPrintf("single allocations:\n");
	testSingleAllocs();
	
	AtPrintf("multiple allocations:\n");
	testMultiAllocs();
	
	AtPrintf("alloc from invalid vpl:\n");
	doAllocate(~0, 0x100);
	
	AtPrintf("alloc negative from invalid vpl:\n");
	doAllocate(~0, -0x80);
	
	AtPrintf("-- TEST END\n");
	return 0;
}
