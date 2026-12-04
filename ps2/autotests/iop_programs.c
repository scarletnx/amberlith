// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The ported IOP programs of ps2autotests: each one's module, an array ps2.mk
// makes of the IRX it builds from ps2/autotests/iop/ (bin2c's NAME and
// size_NAME), and what the console printed for it, the suite's .expected as it
// is (ISC, ps2/autotests/LICENSE.md), taken whole by the assembler.

#include "autotests.h"

#define AT_CONSOLE(symbol, path)                                               \
  asm(".section .rodata\n"                                                     \
      ".balign 4\n"                                                            \
      ".type " #symbol ", @object\n" #symbol ":\n"                             \
      ".incbin \"ps2/autotests/expected/" path "\"\n"                          \
      ".byte 0\n"                                                              \
      ".size " #symbol ", . - " #symbol "\n"                                   \
      ".previous\n");                                                          \
  extern const char symbol[]

#define AT_IRX(name)                                                           \
  extern unsigned char at_iop_##name##_irx[];                                  \
  extern unsigned int size_at_iop_##name##_irx

AT_CONSOLE(at_cpu_iop_alu, "cpu/iop/alu.expected");
AT_CONSOLE(at_cpu_iop_branch, "cpu/iop/branch.expected");
AT_CONSOLE(at_cpu_iop_branchdelay, "cpu/iop/branchdelay.expected");
AT_CONSOLE(at_cpu_iop_hilodelay, "cpu/iop/hilodelay.expected");
AT_CONSOLE(at_cpu_iop_lsu, "cpu/iop/lsu.expected");
AT_CONSOLE(at_cpu_iop_lsudelay, "cpu/iop/lsudelay.expected");
AT_CONSOLE(at_cpu_iop_muldiv, "cpu/iop/muldiv.expected");

AT_IRX(cpu_alu);
AT_IRX(cpu_branch);
AT_IRX(cpu_branchdelay);
AT_IRX(cpu_hilodelay);
AT_IRX(cpu_lsu);
AT_IRX(cpu_lsudelay);
AT_IRX(cpu_muldiv);

#define AT_IOP(path, name, console)                                            \
  {path, at_iop_##name##_irx, &size_at_iop_##name##_irx, console}

const AtIopProgram AT_IOP_CPU[] = {
    AT_IOP("cpu/iop/alu", cpu_alu, at_cpu_iop_alu),
    AT_IOP("cpu/iop/branch", cpu_branch, at_cpu_iop_branch),
    AT_IOP("cpu/iop/branchdelay", cpu_branchdelay, at_cpu_iop_branchdelay),
    AT_IOP("cpu/iop/hilodelay", cpu_hilodelay, at_cpu_iop_hilodelay),
    AT_IOP("cpu/iop/lsu", cpu_lsu, at_cpu_iop_lsu),
    AT_IOP("cpu/iop/lsudelay", cpu_lsudelay, at_cpu_iop_lsudelay),
    AT_IOP("cpu/iop/muldiv", cpu_muldiv, at_cpu_iop_muldiv),
};
const size_t AT_IOP_CPU_COUNT = sizeof(AT_IOP_CPU) / sizeof(AT_IOP_CPU[0]);
