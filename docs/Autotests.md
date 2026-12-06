# Consoles' own test suites

## Index

* [What the runner does](#what-the-runner-does)
* [Known differences](#known-differences)
* [The suites](#the-suites)
  * [The Game Boy's](#the-game-boys)
  * [AccuracyCoin](#accuracycoin)
  * [The NES's test ROMs](#the-ness-test-roms)
* [Running one](#running-one)
* [What it writes](#what-it-writes)
* [The port](#the-port)
  * [Its IOP programs](#its-iop-programs)
  * [ps1-tests on the PS1](#ps1-tests-on-the-ps1)

## What the runner does

Some consoles have test suites of their own: programs written for the console, run on it, whose output on the console
was saved beside them as `.expected`, or whose verdict the console gives itself (the Game Boy's and the NES's,
below). `tools/autotests.py` runs such a suite under an emulator and judges each program
by that output, as the suite's own runner does, so an emulator's run of the suite reads like any of Amberlith's
reports and goes to RecompReady. The suite is fetched at the commit the tool pins (or read from a checkout at it), and
nothing of it is copied into Amberlith: only the results are written.

A program passes when its output is the console's: text, with CRLF read as LF, as the suites' own runners compare. It
fails when the two differ, its line naming the first line where they part. It is a crash when the emulator did not
start, ended on a signal or with an error before the output matched, or was stopped at the time limit: a program that
could not be judged is never a skip. A ps3autotests program runs from a copy of its folder as its `/app_home`, as the
PS3 gives a program its own folder there: the files it opens beside it (`lv2/sys_process` reads its `PARAM.SFO`) and
the `output.txt` it writes are there. Everything the emulator printed for a program is kept in its folder under
`--work`, as `emulator.log`.

## Known differences

A few programs print what no machine is asked to give: words the console's stack or firmware held, bytes its system
never documented, a race its timing decided. The runner lists them (`KNOWN` in the tool) by program, line and the part
of the line they are in, from where they are documented, and still compares every other byte: a program whose every
difference is one of them is a `fail` with `known` (the reason) and `known_from` (where it is documented), and one with
any other difference is a plain `fail` naming the first of those. Neither is ever a pass. The summary's `known` counts
the first kind, which `failed` holds too.

| Program | Where | Why |
|---|---|---|
| ps3autotests `cpu/ppu_float_arithmetic`, `cpu/ppu_float_conversion` | the low word of each line its single-precision blocks print | a 4-byte float printed as a u64, its low word what the console's stack held |
| ps3autotests `lv2/sys_process` | the file descriptors' count on lines 20 and 21; line 27 | the console still counts a descriptor after `fclose`; 64 undocumented bytes for `_sys_process_get_paramsfo` |
| ps3autotests `rsx/methods_sce_driver` | the flip status's top hex digit on lines 78, 94, 111 and 127 | the console's vblank raced the test and cleared the queued bit |

They are xspe's, which registers these programs as failures it expects, each with its reason
(`tests/sys/ps3/auto/tests.cmake`, scarletnx/xspe at 7250ce7b).

## The suites

| Suite | Pinned at | Licence | Programs | Output |
|---|---|---|---|---|
| [ps2autotests](https://github.com/unknownbrackets/ps2autotests) | `97469ff` | ISC | 78 in the repository, 55 for the EE (`.elf`) and 23 for the IOP (`.irx`) | standard output, from its `-- TEST BEGIN` line to its `-- TEST END` line, as `gentest.py` cuts the loader's lines around them |
| [ps3autotests](https://github.com/RPCS3/ps3autotests) | `b5cff06` | GPL-2.0 | 18 in the repository: the 16 its `run-tests.py` runs, and the two RSX programs it does not list (`rsx/methods_pfifo_puller`, `rsx/methods_sce_driver`), as xspe runs them | the console's TTY or the `output.txt` a program writes, as `run-tests.py` says for each |
| [pspautotests](https://github.com/hrydgard/pspautotests) | `e614d1e` | none given | 735, in the repository | standard output, the blank lines at its end not counted, as PPSSPP's headless compares it (`headless/Compare.cpp`): 31 of the `.expected` files end without their last newline |
| [mooneye-test-suite](https://github.com/Gekkio/mooneye-test-suite) | game-boy-test-roms `v7.0` | MIT | `acceptance/`, `emulator-only/`, `misc/`: 111, those of the emulator's model | the link port's bytes |
| [blargg](https://github.com/retrio/gb-test-roms) | game-boy-test-roms `v7.0` | none given | 9, 8 of them on a DMG | the last picture |
| [dmg-acid2](https://github.com/mattcurrie/dmg-acid2) | game-boy-test-roms `v7.0` | MIT | 1 | the last picture |
| [cgb-acid2](https://github.com/mattcurrie/cgb-acid2) | game-boy-test-roms `v7.0` | MIT | 1, on a CGB | the last picture |
| [accuracycoin](https://github.com/100thCoin/AccuracyCoin) | `a4807f1` | MIT | 1, its 147 tests a case each | the NES's RAM, $400-$4FF |
| [nes-test-roms](https://github.com/christopherpow/nes-test-roms) | `95d8f62` | none given | the ones of 14 folders that report at $6000 | the NES's PRG RAM, $6000-$60FF |

Only ps2autotests' licence lets its code come into Amberlith (GPL-3.0); the others are run where they are, ps3autotests
and pspautotests until their authors settle it.

### The Game Boy's

The Game Boy's suites come built, from one release of c-sp's collection,
[game-boy-test-roms](https://github.com/c-sp/game-boy-test-roms/releases/tag/v7.0) `v7.0`, which the tool pins by the
zip's SHA-256 and unpacks under `--work` (or reads from `--suite-dir`, the zip itself). Their programs judge themselves
on the console, so a program's verdict is what its authors checked there, for the model the emulator is (`--model`,
default `dmg`: a DMG of SoC revision A, B or C; `dmg0`, `mgb`, `sgb`, `sgb2`, `cgb`, `agb`, `ags`):

- **mooneye-test-suite**: a program whose name gives the models it passes on (mooneye's
  [Test naming](https://github.com/Gekkio/mooneye-test-suite#test-naming): `boot_regs-sgb`, `di_timing-GS` for the
  DMG, MGB, SGB and SGB2) runs only for one of them; the others are left out, and stderr counts them. A program passes
  when the link port sends `03 05 08 0D 15 22` (its registers B, C, D, E, H, L at its end) and fails on six `42`s; the
  tool stops the emulator as soon as either came, and a program with neither within mooneye's 120 seconds is a crash.
  `manual-only/` (judged by eye), `madness/` and `utils/` are not run.
- **blargg** and **dmg-acid2**: a program runs for the seconds c-sp's notes give it for the model (cpu_instrs 55 on a
  DMG, dmg_sound 36, oam_bug 21, ...; dmg-acid2 2), and its last picture (`{screen}`, a PPM or a PNG) passes when it is
  the console's, the release's PNG for the model, pixel for pixel, in the release's shades (`#000000`, `#555555`,
  `#AAAAAA`, `#FFFFFF` for a DMG). A fail names how many pixels differ and the first, with both colours. A program with
  no screen for the model (`cgb_sound` on a DMG) is left out.
- **cgb-acid2**: the Color's picture test, a `.gbc`, runs only for `--model cgb`, 2 seconds. Its screen is the CGB's,
  each 5-bit colour component as `(c << 3) | (c >> 2)`, the conversion its README gives the emulator.

### AccuracyCoin

AccuracyCoin is one NES program of 147 tests (and 5 DRAW screens, which test nothing and are left out), each of which
writes its verdict to one byte of RAM, as its README says: bits 0 and 1 the verdict (1 passed, 2 failed, 3 still
running) and bits 2 to 7 a code, a failure's error or a pass's other accepted behaviour (the light blue number on its
screen). The tool reads the tests from the table in `AccuracyCoin.asm` at the pin (`TestPages:`: each test's page,
name and result address) and the error codes' sentences from its README, then runs the program once with Start
pressed on its first page, which runs every test (`{pad}`: a pad script, in xspe's form, that presses Start at frame 60
and lets go at 70), for 90 emulated seconds (`--seconds`): on an emulator that runs all 147 tests to a verdict
(xspe's NES), the last ones give theirs about 70 seconds in, and 60 left its last 10 unrun. Each test is a case
named by its page and its name (`CPU Behavior/Open Bus`, `Unofficial Instructions: SLO/$03 SLO indirect,X`): a
pass, a pass with `by its accepted behaviour N`, a fail with `error N:` and the README's sentence, or a crash when
its byte is 00 (it did not run), 03 or FF (it did not finish) or the emulator printed no byte there. The memory comes
from the emulator's lines `PREFIX ADDRESS WORD` (`--memory-prefix`, default xspe's `peek `): each word's four bytes
from the address, the lowest first.

### The NES's test ROMs

christopherpow's collection gathers the NES's test programs, most of them blargg's. Those that report at `$6000`
(blargg's readme.txt, "Output at $6000") are the cases: each program in `instr_test-v5`, `instr_misc`, `instr_timing`,
`cpu_dummy_writes`, `cpu_exec_space`, `cpu_interrupts_v2`, `apu_test`, `ppu_vbl_nmi`, `mmc3_test_2`, `oam_read`,
`oam_stress`, `ppu_open_bus`, `ppu_read_buffer` and `sprdma_and_dmc_dma`. Left out: `mmc3_test_2`'s `6-MMC3_alt`,
which tests the MMC3A that no iNES mapper 4 image names, `mmc3_test` (`mmc3_test_2` is its later form), and the
folders whose programs only draw. Each runs for 40 emulated seconds (`--seconds`), and its memory from `$6000`
(`--memory-prefix`, as AccuracyCoin's) gives the verdict:
- `$6001-$6003` must hold DE B0 61, which the program writes once it reports. Without them it is a crash (`no verdict`).
- `$6000` is the status: 0 a pass; `$80`, still running, a crash (`it did not finish`); `$81`, asking for the reset
  button, a crash, as the runner presses none; anything else a fail naming the status and the program's text from
  `$6004` (its lines joined by ` / `).

## Running one

    tools/autotests.py ps3autotests --emulator "kit --no-gpu --deterministic --tty {tty} --fs-root {root} {program}" \
        --report ps3autotests.jsonl --recomp ps3autotests.json --build-commit <the emulator's commit>

For the Game Boy, xspe's kit of a Game Boy build:

    tools/autotests.py mooneye-test-suite --emulator "kit --no-gpu --deterministic --frames {frames} --serial {serial} {program}"
    tools/autotests.py blargg --emulator "kit --headless --deterministic --frames {frames} --shot {program}" \
        --screen-file kit-shot.ppm

For AccuracyCoin, xspe's kit of a NES build, its memory from `--peek` at the end:

    tools/autotests.py accuracycoin --emulator "kit --no-gpu --deterministic --frames {frames} --pad-script {pad} --peek 0x400 {program}"
    tools/autotests.py nes-test-roms --emulator "kit --no-gpu --deterministic --frames {frames} --peek 0x6000 {program}"

`--emulator` is the emulator's command line, its words formatted with `{program}` (the program's path), `{tty}` (a file
for the guest's console output), `{root}` (an empty folder for the guest's files) and `{work}` (the program's folder
under `--work`); for the Game Boy's suites also `{serial}` (a file for the link port's bytes), `{screen}` (where it
leaves its last picture, `--screen-file` in `{work}`, default `screen.ppm`), `{seconds}` and `{frames}` (how long the
program runs, at 59.73 frames a second, the NES's 60.10); for AccuracyCoin `{pad}`. `--only` takes the programs whose names start with its words (`cpu/`, `lv2/sys_process`);
`--timeout` (default 60 seconds) bounds each; `--programs` takes them from another folder laid out as the suite's
`tests/`, as one built from its sources would be; `--output-prefix` reads the guest's console from an emulator that
prints it among its own lines, the lines that start with it (xspe's PS2 kit: `--output-prefix "tty: "`).

## What it writes

`--report` writes one case a program, its suite the suite's name and its name the program's path in the suite, judged
exactly against the console's output (`"expected_from":"console"`), then the summary with its `known` count
([The report](Report.md)).
`--recomp` writes the run as RecompReady's `recomp-run/1`, its build the emulator's (`--project`, default `xspe`,
`--build-kind`, `--build-commit`, `--pr`, `--tag`) and its machine (`--machine-key`, `--machine-kind`,
`--machine-cpu`).

## The port

ps2autotests' licence (ISC) lets its programs come into Amberlith, so the PS2's build carries them: `ps2/autotests/`,
each program a case of the suite `ps2autotests` (the cpu family for its cpu area), named as the suite names it
(`cpu/ee_fpu/compare`), run as the suite's own `main` runs it (a thread of its own at priority 0x40 with a 32 KiB
stack, the caller waiting on a semaphore) with its `printf` caught, and judged exactly against the console's output
for the suite's build of it, its `.expected`, which the ELF carries as the suite has it
(`ps2/autotests/expected/`, the suite's notice in `ps2/autotests/LICENSE.md`). The judge (`source/autotestsref.c`,
held by the reference suite on every frontend) reads CRLF as LF and leaves out the decimal the C library writes after
each float's bits (`3f800000/+1.00`): the bits are the machine's answer, the decimal the console's library's reading
of them, which wrote an infinity as `NaN` and 2^64 as `18446744073709558264.00`, and newlib writes in its own way.

Each program is the suite's in this program's C, every asm as the suite wrote it. Where GCC 15 and the n32 ABI need it,
and only there:

- the o32 names of its temporaries are numbered (`$t6` is `$14`), since n32 has no `$t6`, and a VU register takes
  the `$` GAS 2.4x wants and no leading zero (`$vi1` for the suite's `vi01`, `$vf1`), which the suite's GAS took
  without; an immediate the suite passed where a register goes keeps none;
- a block that sets `.set noreorder` is wrapped in `.set push` and `.set pop`, since the compiler's code after it
  counts on the assembler's reordering;
- an asm that stores through a pointer clobbers memory, and a register it writes is clobbered;
- a `u128`, which GCC 3.2 kept in one 128-bit register and GCC 15 does not, is a 16-byte slot, loaded with `lq` before
  the suite's instruction and stored back with `sq` after it (`ps2/autotests/cpu/ee.h`); a slot keeps its upper 64
  bits from one case to the next, as the console's output shows its registers kept them;
- the console's C library wrote `NaN` for any value whose exponent is all ones (`fcr.c`'s results);
- a value that is where the suite's build laid its code out is derived in this build from the architecture's rule, and
  the judge holds its line to that instead of the console's (`AtDerive`): `cpu/ee/branchdelay`'s `jalr: non-ra`,
  the jalr's return address, is the jalr's own address plus 8 (the console printed `001003f8`). A failing case's
  detail names the derived line;
- a register's upper half that an instruction keeps is set up as the console's output shows it before that
  instruction, and each line checks it survived: `madd` writes `rd`'s low 64 bits alone and keeps bits 64 to 127,
  which `cpu/ee/muldiv`'s first `madd` cases print as `00000001 00000001` (the upper words of `C_ONEONEONEONE`, which
  `divu1`'s `rt` left in the register the suite's build gave `madd`'s `rd`), so its `rd` starts with them;
- an instruction GAS 2.4x refuses is written as its word: `jalr $8, $8` (rd the same as rs) as the suite's
  `branchdelay.elf` holds it; `mfpc` above counter 1, `mtpc` 30 and 31, `mfps` 31 and `mtps` 15 as
  `ee_cop0/performance.elf` holds them; `div1` and `divu1` with two operands as MMI's opcode with `div`'s and `divu`'s
  funct through `$t8` and `$t9`, as the suite writes its `div`.

### Its IOP programs

The suite's programs for the I/O processor are each a module of its own, as the suite built them (`ps2/autotests/iop/`,
built with ps2dev's IOP compiler and held in the ELF as the iop step's test module is). The seven of `cpu/iop` are cases
of `ps2autotests`, after the EE's programs. The sixteen of `kernel/iop` (`eventflag`, `interrupt`, `libc`, `messagebox`,
`thread`, `vpool`, each folder's shared file linked into its modules) are a suite of their own, `ps2autotests-kernel`,
the kernel family, since a suite has one family; its step runs after the cpu area's and before the iop step ([On the
PS2](PS2.md#the-iop)).

The EE puts a module in the IOP's memory and has LOADFILE start it, as ps2sdk's `SifExecModuleBuffer` does (the heap's
server for the memory, the SIF's DMA for the copy, LOADFILE's load of a module in a buffer), with the EE address its
output goes to as the module's argument (`amberlith.out=`). The module's start (`at_iop.c`) sends that address a head
that says it began, runs the suite's `_start` with its `printf` caught in a 16 KiB buffer by sysclib's `vsprintf` (the
console's longest output for an IOP program is 12038 bytes), sends the output there with sifman's DMA and returns the
program's own value, so a program that returns 0 stays resident, as on the console. The EE judges the text as it judges
an EE program's. The programs run back to back in one IOP session, where the suite's runner booted the IOP for each.

Each program is the suite's in this program's C, every asm as the suite wrote it, its o32 register names included, since
the IOP's GCC is o32. Where this build differs, and only there:

- `printf`, `schedf` and `flushschedf` are `AtPrintf`, `AtSchedf` and `AtFlushSchedf`, and the program's `_start` is
  `AtIopMain`, which `at_iop.c`'s start calls with the same arguments;
- a block that sets `.set noreorder` is wrapped in `.set push` and `.set pop`, every register it names is clobbered, and
  a `register u32` the suite left without a value starts at 0;
- an instruction GAS refuses is written as its word: `jalr $t0, $t0` as the suite's `branchdelay.irx` holds it;
- ps2sdk's IOP `libkernel.a` is empty, so each folder's `imports.lst` names every function its programs call, those of
  `at_iop.c` included.

**Every wait for the IOP has a limit.** Each is polled (`ps2/iopload.c`, which the iop step's loads go through too),
counting vertical blanks and the EE's cycles: two seconds for a bind, the memory's allocation and the module's copy, ten
for the load and the program's run. A
program that reaches one is a `skip` with the reason `crashed`, its detail naming the step it hung in, and the program
after it runs:

```json
{"type":"case","suite":"ps2autotests-kernel","name":"kernel/iop/interrupt/register","tier":"none","result":"skip","reason":"crashed","detail":"hung in the run: the module's start began and did not return within the wait's limit of 600 vertical blanks, or 10 seconds of COP0 Count"}
```

| step | what did not come back |
|---|---|
| `bind` | a bind to the heap's server or to LOADFILE |
| `allocation` | the heap's answer to the call for the module's memory |
| `copy` | the SIF's transfer of the module to the IOP |
| `load` | LOADFILE took the call, and the module's start did not begin: no head came |
| `run` | the start's head came, and the start did not return |
| `answer` | the program's output came, and LOADFILE's answer did not |
| `release` | the heap's answer to the release of the module a late answer left in the IOP's memory |

It counts in `crashed` and does not go on the crash list: nothing ended the program, and the next run starts the case
again. The hung module stays on the IOP with its call. Its load keeps its clients, its call's buffer and the block its
output would land in, so an answer that comes late writes nothing of another program's, and the next program loads
through another; a load whose answer has come is used again. Four loads are kept (ps2sdk has 32 RPC packets, and a call
without its answer holds one), and a program that finds each still waiting is not loaded and is skipped as `depends`,
naming the first.

Whether the programs after a hung one run is the machine's loader's to say. On a machine that starts each module on a
thread of its own, as xspe's does, they run. Where LOADFILE's server answers one call at a time and the hung start
holds it, which a console's is taken to do, the next programs' starts never begin: each is `crashed` in the
`load` step, its detail naming the program it waits behind, until the four loads are taken, and the rest are `depends`.
No console has run a program that hangs.

### ps1-tests on the PS1

[ps1-tests](https://github.com/JaCzekanski/ps1-tests) (MIT, at `f727802`) keeps beside most of its programs a
`psx.log`, what a console printed for it, and the PS1's build carries the programs whose log a second run would print
again: `ps1/ps1tests/`, each program a case of the suite `ps1tests`, named as the suite names it (`dma/otc-test`), its
`printf` caught, and judged exactly against its `psx.log`, which the EXE carries as the suite has it
(`ps1/ps1tests/expected/`, the suite's notice in `ps1/ps1tests/LICENSE.md`), by the judge the PS2's port has.

| Program | What it asks |
|---|---|
| `cpu/code-in-io` | whether a function copied to the RAM, the scratchpad and the I/O ports runs there or its fetch is a bus error |
| `cpu/cop` | which coprocessors' instructions raise an exception with the coprocessor's bit in SR clear, and with it set |
| `dma/dpcr` | whether DMA channel 4 reads the sound RAM with its enable bit in DPCR set and with it clear |
| `dma/otc-test` | DMA channel 6: the ordering table it writes, the control bits it ignores and the ones it keeps |
| `gpu/gp0-e1` | whether GP0(E1h), GPUSTAT and a textured polygon's texture page are one register |
| `gpu/mask-bit` | the mask bit GP0(E6h) sets on a pixel and holds a pixel by |
| `spu/memory-transfer` | the sound RAM written through the FIFO and by DMA channel 4 and read back by it, the time a transfer of 1024 bytes takes, the control bits SPUSTAT copies |

Each program is the suite's in this program's C, every test as the suite wrote it and under the suite's name for it,
which the console's output prints. Where this build differs, and only there:

- the suite's programs are C++ on PSn00bSDK, which is not this program's to carry (MPL-2.0); what they take from it
  and from the suite's `common/` is written here over the registers as psx-spx maps them (`ps1/ps1tests/hw.c`): the
  reads and writes, the DMA's control words, the GPU's reset and display, and a primitive's words sent to GP0 once
  GPUSTAT says the GPU takes a command, as the SDK's `DrawPrim` sends them;
- no machine instruction is written in the C: each instruction a program asks about, each access to COP0 and each
  BIOS call is a function of an assembly file beside it (`bios.S`, `cop0.S`, `cpu_cop_code.S`,
  `cpu_code_in_io_code.S`), which the C calls;
- the suite learns of an exception from the BIOS, by hooking its A(40h) and reading its thread's block; here the
  general exception vector at `0x80000080` jumps to the port's own handler while `cpu/cop` or `cpu/code-in-io` runs
  (`exception.c`, `cop0.S`), which does as the suite's does: it notes the exception's code and goes on after the
  instruction, or at `$ra` for a bus error on a fetch. An interrupt and a system call it leaves to the BIOS, by the
  jump the vector held, which is put back after;
- `dma/dpcr` and `spu/memory-transfer` start from what the SDK's `ResetGraph` and `SpuInit` leave: DPCR at
  `0x3B333B33` and then channel 4 enabled in it at priority 3 (the `0x3B3B3B33` `dma/dpcr`'s log prints), the SPU's
  transfer control at 4 and its control at `0xC001`;
- `cpu/code-in-io`'s code in the RAM goes to two words of the port's own data, by their address in KUSEG: the suite's
  `0x00040000` is inside this program. A buffer DMA writes is the port's data and not on a test's stack, since a
  transfer DPCR held back ends after its test returned, and is aligned to a word;
- `cpu/code-in-io` calls its code at every address once the scratchpad's call raised the exception the console's did.
  On a machine where it did not, whose program has failed by then, the calls after it are made only where the two
  words read back as written, and a test whose call is not made prints a failing line: a processor that fetches what
  an I/O port reads runs it, and nothing says where to;
- every wait has a limit (`PT_WAIT` looks, or the suite's own count where it has one), so a machine that never answers
  fails its program's line and does not hang the run;
- a program prints its name without the empty line the suite's `main` prints before it, which no saved `psx.log`
  starts with, and returns where the suite's loops forever. What a log holds that its program does not print is the
  port's to add: `cpu/cop`'s log has `% ` before each line, the mark of the tool that saved it, which the runner puts
  before each line of the program's output, and `dma/dpcr`'s ends with an empty line, which the port prints;
- a program leaves what it changed as it found it: DPCR, DICR and the DMA channels' registers, SR, the exception
  vector, the word at address 0 (`cpu/cop`'s stores write it), the scratchpad's two words, voice 0's registers, the
  SPU's control, transfer address and control and its bus timing, root counter 2's mode; the MDEC, which took
  `cpu/code-in-io`'s two words as a command with no function, is reset. Not put back: the interrupts the word written
  to I_STAT acknowledged, and the sound RAM's bytes at `0x1000` (1024) and `0x2000` (16);
- a test the console's log has no line for is not run: `dma/otc-test`'s `testOtcBigTransfer` and
  `testOtcControlBitsAfterTransferWithChopping`, which the suite's `main.cpp` calls and its `psx.log`, saved in the
  commit that added both (`ff1144c`), names neither as passed nor as failed; `spu/memory-transfer`'s
  `testDMAWriteToRamSyncMode0` and `testDMAReadToRamSyncMode0`, added (`850acdc`) after its log was saved (`0b83b35`).

Two of `spu/memory-transfer`'s lines are a time held to a bound, not a number: `testDMAWriteTiming` and
`testDMAReadTiming` pass when root counter 2 gives the transfer of 1024 bytes between a tenth and 1.1 times 16 cycles
a byte, and when the transfer did not end before the first look. The log keeps the verdict and not the count, so the
port holds a machine to the suite's bound; what the count has of this build is the loop's last turn.

A program whose log is a measurement is not ported this way, since the console itself prints other numbers at its next
run, and a build by another compiler others again: `timers`, `timer-dump`, `cpu/access-time`, `dma/chopping`,
`dma/chain-looping`, `gpu/bandwidth`, `gpu/gpustat` and the CD-ROM's. Each needs a judge of its own, holding what its
log fixes.
