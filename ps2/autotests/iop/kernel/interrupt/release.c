// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/interrupt/release.c (97469ff) in this program's C (docs/Autotests.md, "The port"): an
// IOP module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../../at_iop.h"
#include <intrman.h>

void intrHandler(int value) {
}

void testNormalOperation() {
	int oldStat = 0;

	AtPrintf("normal operation:\n");

	CpuSuspendIntr(&oldStat);
	{
		//Remove any previously registered handler
		ReleaseIntrHandler(IOP_IRQ_VBLANK);
		
		RegisterIntrHandler(IOP_IRQ_VBLANK, 0, (void *)&intrHandler, NULL);
		int resultValidHandler = ReleaseIntrHandler(IOP_IRQ_VBLANK);
		
		AtPrintf("  release after handler registered: %d\n", resultValidHandler);

		RegisterIntrHandler(IOP_IRQ_VBLANK, 0, NULL, NULL);
		int resultNullHandler = ReleaseIntrHandler(IOP_IRQ_VBLANK);

		AtPrintf("  release after null handler was registered: %d\n", resultNullHandler);
	}
	CpuResumeIntr(oldStat);
}

void testReleaseAfterRelease() {
	int oldStat = 0;

	AtPrintf("release after release:\n");

	CpuSuspendIntr(&oldStat);
	{
		//Remove any previously registered handler
		ReleaseIntrHandler(IOP_IRQ_VBLANK);
		
		RegisterIntrHandler(IOP_IRQ_VBLANK, 0, (void *)&intrHandler, NULL);
		ReleaseIntrHandler(IOP_IRQ_VBLANK);
		int result = ReleaseIntrHandler(IOP_IRQ_VBLANK);
		AtPrintf("  release after handler released: %d\n", result);
	}
	CpuResumeIntr(oldStat);
}

void testInvalidParams() {
	int oldStat = 0;

	AtPrintf("invalid params:\n");

	CpuSuspendIntr(&oldStat);
	{
		int invalidIntrLineResult = ReleaseIntrHandler(~0);
		AtPrintf("  invalid interrupt line: %d\n", invalidIntrLineResult);
	}
	CpuResumeIntr(oldStat);
}

int AtIopMain(int argc, char **argv) {
	AtPrintf("-- TEST BEGIN\n");
	
	testNormalOperation();
	testReleaseAfterRelease();
	testInvalidParams();

	AtPrintf("-- TEST END\n");
	
	return 0;
}
