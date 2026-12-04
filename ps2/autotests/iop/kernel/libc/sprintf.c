// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/libc/sprintf.c (97469ff) in this program's C (docs/Autotests.md, "The port"): an IOP
// module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../../at_iop.h"

//vsprintf is not reliable on a real PS2, we can't use it. We rely on this macro instead.
#define EXECUTE_TEST(output, format, ...) sprintf(output, format, __VA_ARGS__); AtPrintf("%s: %s\n", format, output);

int AtIopMain(int argc, char **argv) {
	AtPrintf("-- TEST BEGIN\n");
	
	char buffer[256];

	EXECUTE_TEST(buffer, "%d", 32);
	EXECUTE_TEST(buffer, "%03d", 45);
	EXECUTE_TEST(buffer, "%3d", 12);
	EXECUTE_TEST(buffer, "%3.3d", 87);
	EXECUTE_TEST(buffer, "%+6d", 948);
	EXECUTE_TEST(buffer, "%+6d", -948);
	EXECUTE_TEST(buffer, "%6d", -948);
	EXECUTE_TEST(buffer, "%06d", -948);
	EXECUTE_TEST(buffer, "%+06d", 948);
	EXECUTE_TEST(buffer, "%u", -948);
	EXECUTE_TEST(buffer, "%s%3.3d", "myfile", 0);
	EXECUTE_TEST(buffer, "%x", 0xdeadbeef);
	EXECUTE_TEST(buffer, "%X", 0xDEADBEEF);
	EXECUTE_TEST(buffer, "%08x", 23);
	EXECUTE_TEST(buffer, "%8x", 12);
	EXECUTE_TEST(buffer, "%p", (void*)0x01234567);
	EXECUTE_TEST(buffer, "%c", 'j');
	
	AtPrintf("-- TEST END\n");
	return 0;
}
