// SPDX-FileCopyrightText: Copyright 2014 ps2autotests project contributors
// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: ISC

// ps2autotests' tests/cpu/iop/branch.c (97469ff) in this program's C (docs/Autotests.md, "The port"): an IOP
// module of its own, its printf caught (at_iop.h). The suite's notice is in ps2/autotests/LICENSE.md.

#include "../at_iop.h"

enum BranchResultFlags {
	BRANCH_SKIPPED = 0,
	BRANCH_FOLLOWED = 1,
	BRANCH_SET_RA = 2,
	BRANCH_DELAY_SLOT = 4,
};

static alignas(16) u32 C_ZERO[4] = {0, 0, 0, 0};
static alignas(16) u32 C_S16_MAX[4] = {0x7FFF, 0, 0, 0};
static alignas(16) u32 C_S16_MIN[4] = {0xFFFF8000, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF};
static alignas(16) u32 C_S32_MAX[4] = {0x7FFFFFFF, 0, 0, 0};
static alignas(16) u32 C_S32_MIN[4] = {0x80000000, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF};
static alignas(16) u32 C_S64_MAX[4] = {0xFFFFFFFF, 0x7FFFFFFF, 0, 0 };
static alignas(16) u32 C_S64_MIN[4] = {0, 0x80000000, 0xFFFFFFFF, 0xFFFFFFFF};
static alignas(16) u32 C_NEGONE[4] = {0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF};
static alignas(16) u32 C_ONE[4] = {1, 0, 0, 0};
static alignas(16) u32 C_GARBAGE1[4] = {0x1337, 0x1338, 0x1339, 0x133A};
static alignas(16) u32 C_GARBAGE2[4] = {0xDEADBEEF, 0xDEADBEEE, 0xDEADBEED, 0xDEADBEEC};

#define BRRO(OP, result, rs, rt) \
	asm volatile ( \
		".set push\n" \
        ".set noreorder\n" \
		"" \
		"lui %0, 0\n" \
		"or $t9, $0, $ra\n" \
		"" \
		#OP " %1, %2, " #OP "_branch%=\n" \
		"ori %0, %0, 4\n" \
		"" \
		"b " #OP "_skip%=\n" \
		"nop\n" \
		"" \
		#OP "_branch%=:\n" \
		"ori %0, %0, 1\n" \
		"" \
		#OP "_skip%=:\n" \
		"beq $t9, $ra, " #OP "_done%=\n" \
		"nop\n" \
		"" \
		"or $ra, $0, $t9\n" \
		"ori %0, %0, 2\n" \
		"" \
		#OP "_done%=:\n" \
		"" \
		".set reorder\n" \
        ".set pop\n" \
		: "=&r"(result) : "r"(rs), "r"(rt) : "$25" \
	);

#define BRO(OP, result, rs) \
	asm volatile ( \
		".set push\n" \
        ".set noreorder\n" \
		"" \
		"lui %0, 0\n" \
		"or $t9, $0, $ra\n" \
		"" \
		#OP " %1, " #OP "_branch%=\n" \
		"ori %0, %0, 4\n" \
		"" \
		"b " #OP "_skip%=\n" \
		"nop\n" \
		"" \
		#OP "_branch%=:\n" \
		"ori %0, %0, 1\n" \
		"" \
		#OP "_skip%=:\n" \
		"beq $t9, $ra, " #OP "_done%=\n" \
		"nop\n" \
		"" \
		"or $ra, $0, $t9\n" \
		"ori %0, %0, 2\n" \
		"" \
		#OP "_done%=:\n" \
		"" \
		".set reorder\n" \
        ".set pop\n" \
		: "=&r"(result) : "r"(rs) : "$25" \
	);

#define BO(OP, result) \
	asm volatile ( \
		".set push\n" \
        ".set noreorder\n" \
		"" \
		"lui %0, 0\n" \
		"or $t9, $0, $ra\n" \
		"" \
		#OP " " #OP "_branch\n" \
		"ori %0, %0, 4\n" \
		"" \
		"b " #OP "_skip\n" \
		"nop\n" \
		"" \
		#OP "_branch:\n" \
		"ori %0, %0, 1\n" \
		"" \
		#OP "_skip:\n" \
		"beq $t9, $ra, " #OP "_done\n" \
		"nop\n" \
		"" \
		"or $ra, $0, $t9\n" \
		"ori %0, %0, 2\n" \
		"" \
		#OP "_done:\n" \
		"" \
		".set reorder\n" \
        ".set pop\n" \
		: "=&r"(result) : : "$25" \
	);

#define BRR(OP, result) \
	asm volatile ( \
		".set push\n" \
        ".set noreorder\n" \
		"" \
		"lui %0, 0\n" \
		"la $t8, " #OP "_branch\n" \
		"or $t9, $0, $0\n" \
		"" \
		#OP " $t9, $t8\n" \
		"ori %0, %0, 4\n" \
		"" \
		"b " #OP "_skip\n" \
		"nop\n" \
		"" \
		#OP "_branch:\n" \
		"ori %0, %0, 1\n" \
		"" \
		#OP "_skip:\n" \
		"beq $t9, $0, " #OP "_done\n" \
		"nop\n" \
		"" \
		"ori %0, %0, 2\n" \
		"" \
		#OP "_done:\n" \
		"" \
		".set reorder\n" \
        ".set pop\n" \
		: "=&r"(result) : : "$24", "$25" \
	);

#define BR(OP, result) \
	asm volatile ( \
		".set push\n" \
        ".set noreorder\n" \
		"" \
		"lui %0, 0\n" \
		"la $t8, " #OP "_branch\n" \
		"or $t9, $0, $ra\n" \
		"" \
		#OP " $t8\n" \
		"ori %0, %0, 4\n" \
		"" \
		"b " #OP "_skip\n" \
		"nop\n" \
		"" \
		#OP "_branch:\n" \
		"ori %0, %0, 1\n" \
		"" \
		#OP "_skip:\n" \
		"beq $t9, $ra, " #OP "_done\n" \
		"nop\n" \
		"" \
		"or $ra, $0, $t9\n" \
		"ori %0, %0, 2\n" \
		"" \
		#OP "_done:\n" \
		"" \
		".set reorder\n" \
        ".set pop\n" \
		: "=&r"(result) : : "$24", "$25" \
	);

#define SET_U32(rd, i) \
	asm volatile ( \
		"lui %0, %1\n" \
		"ori %0, %0, %2\n" \
		: "+r"(rd) : "K"((i >> 16) & 0xFFFF), "K"(i & 0xFFFF) \
	);

#define SET_M(rd, p) \
	rd = *(u32 *)(p);

static inline void PRINT_BRANCH(const u32 result, int newline) {
	AtPrintf("%s, ", (result & BRANCH_FOLLOWED) != 0 ? "followed" : "skipped");
	AtPrintf("%s, ", (result & BRANCH_SET_RA) != 0 ? "set ra" : "ignored ra");
	AtPrintf("%s", (result & BRANCH_DELAY_SLOT) != 0 ? "ran delay slot" : "skipped delay slot");
	if (newline) {
		AtPrintf("\n");
	}
}

#define BRRO_OP_DO_II(OP, s, t) \
	SET_U32(rs, s); SET_U32(rt, t); \
	BRRO(OP, res, rs, rt); \
	AtPrintf("  %s %d, %d: ", #OP, (u32)rs, (u32)rt); PRINT_BRANCH(res, 1);

#define BRRO_OP_DO_MM(OP, s, t) \
	SET_M(rs, s); SET_M(rt, t); \
	BRRO(OP, res, rs, rt); \
	AtPrintf("  %s %s, %s: ", #OP, #s, #t); PRINT_BRANCH(res, 1);

#define TEST_BRRO_FUNC(OP) \
static void test_##OP() { \
	u32 res; \
	register u32 rs = 0, rt = 0; \
	 \
	AtPrintf("%s:\n", #OP); \
	 \
	BRRO_OP_DO_II(OP, 0, 0); \
	BRRO_OP_DO_II(OP, 0, 1); \
	BRRO_OP_DO_II(OP, 1, 1); \
	BRRO_OP_DO_II(OP, 1, 0); \
	BRRO_OP_DO_II(OP, 2, 2); \
	BRRO_OP_DO_II(OP, 0xFFFFFFFF, 1); \
	BRRO_OP_DO_II(OP, 0xFFFFFFFF, 0xFFFFFFFF); \
	 \
	BRRO_OP_DO_MM(OP, C_ZERO, C_ZERO); \
	BRRO_OP_DO_MM(OP, C_ZERO, C_ONE); \
	BRRO_OP_DO_MM(OP, C_ONE, C_ZERO); \
	BRRO_OP_DO_MM(OP, C_ONE, C_ONE); \
	BRRO_OP_DO_MM(OP, C_ONE, C_NEGONE); \
	BRRO_OP_DO_MM(OP, C_S16_MAX, C_S16_MAX); \
	BRRO_OP_DO_MM(OP, C_S16_MIN, C_S16_MIN); \
	BRRO_OP_DO_MM(OP, C_S32_MAX, C_S32_MAX); \
	BRRO_OP_DO_MM(OP, C_S32_MIN, C_S32_MIN); \
	BRRO_OP_DO_MM(OP, C_S64_MAX, C_S64_MAX); \
	BRRO_OP_DO_MM(OP, C_S64_MIN, C_S64_MIN); \
	BRRO_OP_DO_MM(OP, C_GARBAGE1, C_GARBAGE2); \
	 \
	AtPrintf("\n"); \
}

#define BRO_OP_DO_I(OP, s) \
	SET_U32(rs, s); \
	BRO(OP, res, rs); \
	AtPrintf("  %s %d: ", #OP, (u32)rs); PRINT_BRANCH(res, 1);

#define BRO_OP_DO_M(OP, s) \
	SET_M(rs, s); \
	BRO(OP, res, rs); \
	AtPrintf("  %s %s: ", #OP, #s); PRINT_BRANCH(res, 1);

#define TEST_BRO_FUNC(OP) \
static void test_##OP() { \
	u32 res; \
	register u32 rs = 0; \
	 \
	AtPrintf("%s:\n", #OP); \
	 \
	BRO_OP_DO_I(OP, 0); \
	BRO_OP_DO_I(OP, 1); \
	BRO_OP_DO_I(OP, 2); \
	BRO_OP_DO_I(OP, 0xFFFFFFFF); \
	BRO_OP_DO_I(OP, 0x7FFFFFFF); \
	BRO_OP_DO_I(OP, 0x80000000); \
	 \
	BRO_OP_DO_M(OP, C_ZERO); \
	BRO_OP_DO_M(OP, C_ONE); \
	BRO_OP_DO_M(OP, C_NEGONE); \
	BRO_OP_DO_M(OP, C_S16_MAX); \
	BRO_OP_DO_M(OP, C_S16_MIN); \
	BRO_OP_DO_M(OP, C_S32_MAX); \
	BRO_OP_DO_M(OP, C_S32_MIN); \
	BRO_OP_DO_M(OP, C_S64_MAX); \
	BRO_OP_DO_M(OP, C_S64_MIN); \
	BRO_OP_DO_M(OP, C_GARBAGE1); \
	BRO_OP_DO_M(OP, C_GARBAGE2); \
	\
	AtPrintf("\n"); \
}

#define TEST_BO_FUNC(OP) \
static void test_##OP() { \
	u32 res; \
	 \
	AtPrintf("%s:\n", #OP); \
	 \
	BO(OP, res); \
	AtPrintf("  %s: ", #OP); PRINT_BRANCH(res, 1); \
	\
	AtPrintf("\n"); \
}

#define TEST_BRR_FUNC(OP) \
static void test_##OP() { \
	u32 res; \
	 \
	AtPrintf("%s:\n", #OP); \
	 \
	BRR(OP, res); \
	AtPrintf("  %s: ", #OP); PRINT_BRANCH(res, 1); \
	\
	AtPrintf("\n"); \
}

#define TEST_BR_FUNC(OP) \
static void test_##OP() { \
	u32 res; \
	 \
	AtPrintf("%s:\n", #OP); \
	 \
	BR(OP, res); \
	AtPrintf("  %s: ", #OP); PRINT_BRANCH(res, 1); \
	\
	AtPrintf("\n"); \
}

TEST_BRRO_FUNC(beq);
TEST_BRO_FUNC(bgez);
TEST_BRO_FUNC(bgezal);
TEST_BRO_FUNC(bgtz);
TEST_BRO_FUNC(blez);
TEST_BRO_FUNC(bltz);
TEST_BRO_FUNC(bltzal);
TEST_BRRO_FUNC(bne);
TEST_BO_FUNC(j);
TEST_BO_FUNC(jal);
TEST_BRR_FUNC(jalr);
TEST_BR_FUNC(jr);

int AtIopMain(int argc, char *argv[]) {
	AtPrintf("-- TEST BEGIN\n");

	test_beq();
	test_bgez();
	test_bgezal();
	test_bgtz();
	test_blez();
	test_bltz();
	test_bltzal();
	test_bne();
	test_j();
	test_jal();
	test_jalr();
	test_jr();

	AtPrintf("-- TEST END\n");

	return 0;
}
