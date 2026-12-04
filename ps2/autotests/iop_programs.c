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
AT_CONSOLE(at_kernel_iop_eventflag_delete, "kernel/iop/eventflag/delete.expected");
AT_CONSOLE(at_kernel_iop_eventflag_poll, "kernel/iop/eventflag/poll.expected");
AT_CONSOLE(at_kernel_iop_interrupt_register, "kernel/iop/interrupt/register.expected");
AT_CONSOLE(at_kernel_iop_interrupt_release, "kernel/iop/interrupt/release.expected");
AT_CONSOLE(at_kernel_iop_libc_sprintf, "kernel/iop/libc/sprintf.expected");
AT_CONSOLE(at_kernel_iop_libc_strtok, "kernel/iop/libc/strtok.expected");
AT_CONSOLE(at_kernel_iop_messagebox_poll, "kernel/iop/messagebox/poll.expected");
AT_CONSOLE(at_kernel_iop_messagebox_receive, "kernel/iop/messagebox/receive.expected");
AT_CONSOLE(at_kernel_iop_messagebox_send, "kernel/iop/messagebox/send.expected");
AT_CONSOLE(at_kernel_iop_thread_cancelwakeup, "kernel/iop/thread/cancelwakeup.expected");
AT_CONSOLE(at_kernel_iop_thread_create, "kernel/iop/thread/create.expected");
AT_CONSOLE(at_kernel_iop_thread_delete, "kernel/iop/thread/delete.expected");
AT_CONSOLE(at_kernel_iop_thread_releasewait, "kernel/iop/thread/releasewait.expected");
AT_CONSOLE(at_kernel_iop_thread_stat, "kernel/iop/thread/stat.expected");
AT_CONSOLE(at_kernel_iop_vpool_create, "kernel/iop/vpool/create.expected");
AT_CONSOLE(at_kernel_iop_vpool_pallocate, "kernel/iop/vpool/pallocate.expected");

AT_IRX(cpu_alu);
AT_IRX(cpu_branch);
AT_IRX(cpu_branchdelay);
AT_IRX(cpu_hilodelay);
AT_IRX(cpu_lsu);
AT_IRX(cpu_lsudelay);
AT_IRX(cpu_muldiv);
AT_IRX(kernel_eventflag_delete);
AT_IRX(kernel_eventflag_poll);
AT_IRX(kernel_interrupt_register);
AT_IRX(kernel_interrupt_release);
AT_IRX(kernel_libc_sprintf);
AT_IRX(kernel_libc_strtok);
AT_IRX(kernel_messagebox_poll);
AT_IRX(kernel_messagebox_receive);
AT_IRX(kernel_messagebox_send);
AT_IRX(kernel_thread_cancelwakeup);
AT_IRX(kernel_thread_create);
AT_IRX(kernel_thread_delete);
AT_IRX(kernel_thread_releasewait);
AT_IRX(kernel_thread_stat);
AT_IRX(kernel_vpool_create);
AT_IRX(kernel_vpool_pallocate);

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

const AtIopProgram AT_IOP_KERNEL[] = {
    AT_IOP("kernel/iop/eventflag/delete", kernel_eventflag_delete, at_kernel_iop_eventflag_delete),
    AT_IOP("kernel/iop/eventflag/poll", kernel_eventflag_poll, at_kernel_iop_eventflag_poll),
    AT_IOP("kernel/iop/interrupt/register", kernel_interrupt_register, at_kernel_iop_interrupt_register),
    AT_IOP("kernel/iop/interrupt/release", kernel_interrupt_release, at_kernel_iop_interrupt_release),
    AT_IOP("kernel/iop/libc/sprintf", kernel_libc_sprintf, at_kernel_iop_libc_sprintf),
    AT_IOP("kernel/iop/libc/strtok", kernel_libc_strtok, at_kernel_iop_libc_strtok),
    AT_IOP("kernel/iop/messagebox/poll", kernel_messagebox_poll, at_kernel_iop_messagebox_poll),
    AT_IOP("kernel/iop/messagebox/receive", kernel_messagebox_receive, at_kernel_iop_messagebox_receive),
    AT_IOP("kernel/iop/messagebox/send", kernel_messagebox_send, at_kernel_iop_messagebox_send),
    AT_IOP("kernel/iop/thread/cancelwakeup", kernel_thread_cancelwakeup, at_kernel_iop_thread_cancelwakeup),
    AT_IOP("kernel/iop/thread/create", kernel_thread_create, at_kernel_iop_thread_create),
    AT_IOP("kernel/iop/thread/delete", kernel_thread_delete, at_kernel_iop_thread_delete),
    AT_IOP("kernel/iop/thread/releasewait", kernel_thread_releasewait, at_kernel_iop_thread_releasewait),
    AT_IOP("kernel/iop/thread/stat", kernel_thread_stat, at_kernel_iop_thread_stat),
    AT_IOP("kernel/iop/vpool/create", kernel_vpool_create, at_kernel_iop_vpool_create),
    AT_IOP("kernel/iop/vpool/pallocate", kernel_vpool_pallocate, at_kernel_iop_vpool_pallocate),
};
const size_t AT_IOP_KERNEL_COUNT = sizeof(AT_IOP_KERNEL) / sizeof(AT_IOP_KERNEL[0]);
