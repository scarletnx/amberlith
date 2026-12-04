// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/cpu/iop/branchdelay.c (97469ff) in this program's C (docs/Autotests.md, "The port"): an IOP
// module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../at_iop.h"

void __attribute__((noinline)) test_beq() {
	register int result = -1;

	// This is technically not valid MIPS anyway.
	// But it seems to always take target 2?
	asm volatile (
		".set push\n"
        ".set    noreorder\n"

		"li      $t0, 0\n"
		"beq     $t0, $t0, target1_%=\n"
		"beq     $t0, $t0, target2_%=\n"
		"beq     $t0, $t0, target3_%=\n"
		"beq     $t0, $t0, target4_%=\n"
		"beq     $t0, $t0, target5_%=\n"
		"beq     $t0, $t0, target6_%=\n"
		"nop\n"

		"li      %0, -1\n"
		"j       skip_%=\n"
		"nop\n"

		"target1_%=:\n"
		"li      %0, 1\n"
		"j       skip_%=\n"
		"nop\n"

		"target2_%=:\n"
		"li      %0, 2\n"
		"j       skip_%=\n"
		"nop\n"

		"target3_%=:\n"
		"li      %0, 3\n"
		"j       skip_%=\n"
		"nop\n"

		"target4_%=:\n"
		"li      %0, 4\n"
		"j       skip_%=\n"
		"nop\n"

		"target5_%=:\n"
		"li      %0, 5\n"
		"j       skip_%=\n"
		"nop\n"

		"target6_%=:\n"
		"li      %0, 6\n"
		"j       skip_%=\n"
		"nop\n"

		"skip_%=:\n"

		".set    reorder\n"
        ".set pop\n"
		: "+r"(result) : : "$8"
	);

	/* This seems to be somewhat determistic, but only for specific code. */
	/*AtPrintf("beq: delay branch: %08x\n", result);*/
	AtPrintf("beq: delay branch did not crash\n");
}

void __attribute__((noinline)) test_jal() {
	register int result = -1;

	asm volatile (
		".set push\n"
        ".set    noreorder\n"

		"move    $t2, $ra\n"
		"li      $t0, 0\n"
		"jal     target2_%=\n"
		"li      $ra, 2\n"

		"target1_%=:\n"
		"li      %0, 1\n"
		"j       skip_%=\n"
		"nop\n"

		"target2_%=:\n"
		"move    %0, $ra\n"

		"skip_%=:\n"
		"move    $ra, $t2\n"

		".set    reorder\n"
        ".set pop\n"
		: "+r"(result) : : "$8", "$10"
	);

	AtPrintf("jal: ra order: %08x\n", result);
}

void __attribute__((noinline)) test_jalr_ra_order() {
	register int result = -1;

	asm volatile (
		".set push\n"
        ".set noreorder\n"

		"move    $t2, $ra\n"
		"la      $t0, target2_%=\n"
		"jalr    $t0\n"
		"li      $ra, 2\n"

		"target1_%=:\n"
		"li      %0, 1\n"
		"j       skip_%=\n"
		"nop\n"

		"target2_%=:\n"
		"move    %0, $ra\n"

		"skip_%=:\n"
		"move    $ra, $t2\n"

		".set    reorder\n"
        ".set pop\n"
		: "+r"(result) : : "$8", "$10"
	);

	AtPrintf("jalr: ra order: %08x\n", result);
}

void __attribute__((noinline)) test_jalr_non_ra_value() {
	register u32 result = -1;

	asm volatile (
		".set push\n"
        ".set noreorder\n"

		"move    $t2, $ra\n"
		"la      $t1, target2_%=\n"
		"ori     %0, $0, 0\n"
		"jalr    %0, $t1\n"
		"nop\n"

		"target1_%=:\n"
		"j       skip_%=\n"
		"nop\n"

		"target2_%=:\n"
		"nop\n"

		"skip_%=:\n"
		"move    $ra, $t2\n"

		".set    reorder\n"
        ".set pop\n"
		: "+r"(result) : : "$9", "$10"
	);

	if (result > 0x100 && result <= 0x7ffffffc) {
		AtPrintf("jalr: non-ra: OK\n");
	} else {
		AtPrintf("jalr: non-ra: %08x\n", result);
	}
}

void __attribute__((noinline)) test_jalr_non_ra_order() {
	register int result = -1;

	asm volatile (
		".set push\n"
        ".set noreorder\n"

		"move    $t2, $ra\n"
		"la      $t1, target2_%=\n"
		"jalr    %0, $t1\n"
		"li      %0, 1\n"

		"target1_%=:\n"
		"j       skip_%=\n"
		"nop\n"

		"target2_%=:\n"
		"nop\n"

		"skip_%=:\n"
		"move    $ra, $t2\n"

		".set    reorder\n"
        ".set pop\n"
		: "+r"(result) : : "$9", "$10"
	);

	AtPrintf("jalr: non-ra order: %08x\n", result);
}

void __attribute__((noinline)) test_jalr_rs_rd_match() {
	register int result = -1;

	asm volatile (
		".set push\n"
        ".set noreorder\n"

		"move    $t2, $ra\n"
		"la      $t0, target2_%=\n"
		// jalr $t0, $t0, which GAS refuses (rd the same as rs), as its word, the one the suite's
		// branchdelay.irx holds
		".word 0x01004009\n"
		"nop\n"

		"target1_%=:\n"
		"li      %0, 1\n"
		"j       skip_%=\n"
		"nop\n"

		"target2_%=:\n"
		"li      %0, 2\n"

		"skip_%=:\n"
		"move    $ra, $t2\n"

		".set    reorder\n"
        ".set pop\n"
		: "+r"(result) : : "$8", "$10"
	);

	AtPrintf("jalr: rs/rd match: %08x\n", result);
}

void __attribute__((noinline)) test_jalr_clobber() {
	register int result = -1;

	asm volatile (
		".set push\n"
        ".set noreorder\n"

		"move    $t2, $ra\n"
		"la      $t0, target2_%=\n"
		"jalr    $t0\n"
		"ori     $t0, $0, 5\n"
		"nop\n"

		"target1_%=:\n"
		"li      %0, 1\n"
		"j       skip_%=\n"
		"nop\n"

		"target2_%=:\n"
		"li      %0, 2\n"

		"skip_%=:\n"
		"move    $ra, $t2\n"

		".set    reorder\n"
        ".set pop\n"
		: "+r"(result) : : "$8", "$10"
	);

	AtPrintf("jalr: clobber rs: %08x\n", result);
}

static void test_jalr() {
	test_jalr_ra_order();
	test_jalr_non_ra_value();
	test_jalr_non_ra_order();
	test_jalr_rs_rd_match();
	test_jalr_clobber();
}

void __attribute__((noinline)) test_bltzal() {
	register int result = -1;

	asm volatile (
		".set push\n"
        ".set    noreorder\n"

		"move    $t2, $ra\n"
		"subu    $t0, $0, 1\n"
		"bltzal  $t0, target2_%=\n"
		"li      $ra, 2\n"

		"target1_%=:\n"
		"li      %0, 1\n"
		"j       skip_%=\n"
		"nop\n"

		"target2_%=:\n"
		"move    %0, $ra\n"

		"skip_%=:\n"
		"move    $ra, $t2\n"

		".set    reorder\n"
        ".set pop\n"
		: "+r"(result) : : "$8", "$10"
    );

	AtPrintf("bltzal: ra order: %08x\n", result);
}

void __attribute__((noinline)) test_bgezal() {
	register int result = -1;

	asm volatile (
		".set push\n"
        ".set    noreorder\n"

		"move    $t2, $ra\n"
		"li      $t0, 0\n"
		"bgezal  $t0, target2_%=\n"
		"li      $ra, 2\n"

		"target1_%=:\n"
		"li      %0, 1\n"
		"j       skip_%=\n"
		"nop\n"

		"target2_%=:\n"
		"move    %0, $ra\n"

		"skip_%=:\n"
		"move    $ra, $t2\n"

		".set    reorder\n"
        ".set pop\n"
		: "+r"(result) : : "$8", "$10"
    );

	AtPrintf("bgezal: ra order: %08x\n", result);
}

int AtIopMain(int argc, char *argv[]) {
	AtPrintf("-- TEST BEGIN\n");

	test_beq();

	test_jal();
	test_jalr();
	test_bltzal();
	test_bgezal();

	AtPrintf("-- TEST END\n");

	return 0;
}
