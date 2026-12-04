// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/kernel/iop/libc/strtok.c (97469ff) in this program's C (docs/Autotests.md, "The port"): an IOP
// module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../../at_iop.h"

const char *getStringRep(const char *str) {
	return str ? str : "null";
}

void doStrtok(char *s, const char *delim)
{
	AtPrintf("strtok('%s', '%s') -> ", getStringRep(s), getStringRep(delim));
	char *result = strtok(s, delim);
	AtPrintf("'%s'\n", getStringRep(result));
}

int AtIopMain(int argc, char **argv) {
	AtPrintf("-- TEST BEGIN\n");
	
	{
		char inputString[] = "val1, val2,   val3,val4";
		static const char delim[] = ", ";
		
		doStrtok(inputString, delim);
		doStrtok(NULL, delim);
		doStrtok(NULL, delim);
		doStrtok(NULL, delim);
		doStrtok(NULL, delim);
	}
	
	{
		char inputString[] = "val1,val2,val3,val4";
		doStrtok(inputString, NULL);
		doStrtok(NULL, NULL);
	}
	
	doStrtok(NULL, NULL);
	
	AtPrintf("-- TEST END\n");
	return 0;
}
