# The processor

<!-- counts: family cpu -->
| Suite | Cases | With a judge | Console | Driver | Reference | Emulator | Spec | Without one | Not yet known |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| cpu | 38 | 36 | 0 | 0 | 25 | 0 | 11 | 0 | 2 |
| ppu | 4 | 4 | 4 | 0 | 0 | 0 | 0 | 0 | 0 |
| spu | 12 | 12 | 12 | 0 | 0 | 0 | 0 | 0 | 0 |
| ps2autotests | 31 | 31 | 31 | 0 | 0 | 0 | 0 | 0 | 0 |
| **All** | **85** | **83** | **47** | **0** | **25** | **0** | **11** | **0** | **2** |
<!-- /counts -->

- **gccpu**, the Gekko's own instructions, on the GameCube's DOL only (`gc/gccpu/`): the paired singles, the extension
  IBM's PowerPC 750CL manual describes and the Gekko is the first of, and its 32-bit integer unit. Each case hands the
  processor its operands from memory, as singles through GQR0 or as integers through a GQR the case sets, and stores
  what it gave back the same way, so the bits compared are the processor's own; interrupts are off while a GQR of the
  case's is set, which it puts back to nought after, as libogc leaves them all at boot. Every answer is worked out by
  hand in the case's comments, from the 750CL manual (section 2.3.4.3 and chapter 12) and the 32-bit Programming
  Environments manual (chapter 8):

  - the quantized loads (`psq_l`), I x 2^-S for each type, u8, u16, s8 and s16, and LD_SCALE from -2 to 4; W 1 loading
    1.0 into the second half; type 0 passing two singles unconverted whatever the scale says;
  - the quantized stores (`psq_st`), F x 2^S rounded toward zero and clamped to the type's range: the manual's own
    table 2-48 for 100.0 at ST_SCALE 2 (255, 400, 127 and 400), a negative value to an unsigned type, the infinities
    and the NaNs at the end their sign gives, a single denormal of type 0 stored as 0.0, and W 1 storing one value;
  - the single loads and stores in paired-single mode: `lfs` into both halves, `stfs` of the first;
  - `ps_add`, `ps_sub`, `ps_mul` and `ps_div`, each half rounded to a single (1 + 2^-24 ties to 1.0); the merges, the
    sums, the scalar multiplies and the fused ones, `ps_sel` with -0.0 taken as nought, the sign moves, and the
    compares into two CR fields;
  - the estimates, `fres`, `frsqrte`, `ps_res` and `ps_rsqrte`, each within one part in 4096 of the exact value, as
    the manual bounds them: the bounds are the nearest representable values inside, worked out in exact rational
    arithmetic (tier bound);
  - the integer unit: `addc` and `subfc` and XER[CA], `addo.` and XER[OV] and [SO] with CR0, `cmpw` against `cmplw`,
    `mulhw` against `mulhwu`, a wrapping `rlwinm` mask, and `srawi`'s carry.

  The suite's lines say `spec`. No console has run them yet ([On the
  GameCube](../GameCube.md#no-console-has-run-it-yet)).

- **gcoea**, the Gekko's operating environment, on the GameCube's DOL only (`gc/gcoea/`). For its exception cases the
  suite puts a handler of its own in libogc's exception table (`PPCExcptSetHandler`), with interrupts off, and
  libogc's back after; the handler records SRR0 and SRR1 as libogc's entry saved them and returns past the instruction
  for a program exception. The answers: the 32-bit Programming Environments manual's tables 6-14 and 6-17, the 750CL
  manual's table 2-7 for HID2, and libogc's `tuxedo/early_init.S` for the BATs:

  - `sc`: one system call exception, SRR0 the instruction after it, SRR1 the MSR's bits 16 to 23, 25 to 27, 30 and 31
    with bits 1 to 4 and 10 to 15 clear (the bits the manual leaves to the implementation are not compared);
  - with HID2[PSE] clear, `ps_add` and `psq_l` each an illegal instruction: a program exception at it, SRR1[12] set
    and the other cause bits clear; with HID2[LCE] clear, `dcbz_l` the same (HID2 put back after, the instruction
    cache invalidated each time, as the manual asks);
  - a word written through the cached mirror at 0x8xxxxxxx and flushed reads the same through the uncached one at
    0xcxxxxxxx, and one written there reads the same back once the line is invalidated;
  - the decrementer counting down as fast as the time base counts up, within one tick over a loop (tier bound).

  The suite's lines say `spec`.

- **ppu** and **spu**, the PS3's own (see [On the PS3](../PS3.md#its-cores)): the PPU's two hardware threads on one
  word (lwarx/stwcx. and ldarx/stdcx. under contention, a reservation the other thread's store takes, a writer's data
  before its flag), and a group of six SPU threads beside them (DMA, the inbound mailbox and a fifth word for it
  while four wait, which takes the fourth's place as a console answered, the first signal register,
  getllar/putllc against the PPU's lwarx/stwcx., and Wimsy's texels with the PPU's code). The word deterministic
  skips them as asked.

  The spu suite then asks the SPU its own instructions, each alone in a stub of the SPU program
  (`ps3/spu/spu_ops.S`) between its operands' registers and the return, so no compiler stands between a row and
  its instruction. The PPU hands every thread rows of operands (`source/spuref.c`: a fixed pseudo-random
  sequence, with the bits an instruction reads its count or its mask from walked through every value), each
  thread puts back register RT for each, and all six threads' answers are compared with the reference's, which
  is the pseudocode of each instruction's page in the Synergistic Processor Unit Instruction Set Architecture,
  version 1.2, and which `tools/spu-expect.py` works out apart:

  - `fsmb`, `fsmh`, `fsm` and `fsmbi`, a mask of bytes, halfwords or words from the rightmost 16, 8 or 4 bits
    of the preferred word, or from the immediate; `gbb`, `gbh` and `gb`, the rightmost bit of each byte,
    halfword or word gathered in the right of the preferred word, the rest nought, on rows where every other
    bit says the opposite (x86's PMOVMSKB gathers the leftmost); and `sumb`, RB's four bytes summed in each
    word's left half and RA's in its right: 848 rows;
  - the quadword shifts and rotates by a register, `shlqbi`, `shlqby`, `shlqbybi`, `rotqbi`, `rotqby`,
    `rotqbybi`, `rotqmbi`, `rotqmby` and `rotqmbybi`, each with all 256 values of the byte its count is read
    from: bits 29 to 31 of RB's preferred word for a count of bits, 27 to 31 or 28 to 31 for one of bytes, 24
    to 28 or 25 to 28 for the forms that take a bit count's bytes, a left shift of sixteen bytes or more
    leaving nothing, and the three right shifts by nought less the count, modulo 8 or 32: 2,304 rows;
  - the same by an immediate, `shlqbii`, `shlqbyi`, `rotqbii`, `rotqbyi`, `rotqmbii` and `rotqmbyi`, with each
    of I7's 128 values, of which the count reads the rightmost 3, 5 or 4 bits: 768 rows;
  - the indirect branches: `bi` lands at its target whatever is in the bits the SPU does not read, the
    rightmost two and those past the local store's 256 KiB (seven targets); `bisl` leaves the address of the
    next instruction in its link register's preferred word and nought in the other three, which the case sets
    beforehand (three); `biz`, `binz`, `bihz`, `bihnz`, `brhz` and `brhnz` are taken or not by RT's preferred
    word or its right half, on eight registers whose other words say the opposite;
  - `heq`, `hgt`, `hlgt`, `heqi`, `hgti` and `hlgti` with 25 pairs whose condition does not hold, each one a
    machine with a wrong rule stops on (a signed compare for a logical one or the reverse, an immediate not
    extended by its leftmost bit, a register compared whole): every thread goes past them all. What lv2 does
    with a thread whose halt's condition holds only a console can say, and no case asks it yet;
  - and how a group's join says it ended, as lv2's calls are documented (PSL1GHT's `sys/spu.h`): cause 2 when
    every thread left by its own exit, cause 1 and the status a thread gave when one left by the group's exit
    (the `stop` with 0x101 under it) while the others waited, cause 4 and the PPU's value when the PPU ended
    it. The join is on a PPU thread of its own, and the PPU ends a group whose join did not come back in 10
    s, so a machine that never ends one fails, never hangs.

  A thread that never comes back from a branch or a halt is named in the case's line with the instruction it
  was at, and the group is ended after 10 s. Each answer is this program's reading of the instruction set,
  and a console (HEN 4.92, 2026-12-06) gave every one: the lines say `console`. Left out on purpose: `dfceq`,
  `dfcgt`, `dfcmeq`, `dfcmgt` and `dftsv`, which the instruction set's version 1.2 adds as optional (GCC
  builds them only for `-march=celledp`, the PowerXCell 8i): the console's SPU has none of them, each stops
  the thread as a word that is no instruction does, and the cases that ask that are not written yet.

- **cpu**, on the processor and in every mode, since it needs no device. Three count
  leading zeros over the sixteen 8-bit, eight 16-bit and four 32-bit lanes of one vector register,
  loaded from memory so a translator cannot fold the answer away, and compared exactly with the
  reference. The 16-bit case is there because a translator that widened the lanes to count them
  lost the upper half on hosts with AVX-512: lanes four to seven came back as 0xfff0.

  Six more are defects a fuzzer found in Eden's translator, run against Unicorn (reden's dynarmic
  tests), each checked against what the architecture defines: SDIV and UDIV by zero give zero, on
  32 and 64 bits; FRINTX rounds to nearest with ties to even and raises Inexact; FRINTA rounds a
  halfway value away from zero; SQSHLU saturates 8, 16 and 64-bit lanes and sets QC, FPSR cleared
  and read around each shift; FCVTZS and FCVTZU with 64 fraction bits scale by 2^64 and saturate;
  and SM4EKEY and SM4E give the SM4 standard's worked example. The expected values come from
  references in integer arithmetic, never from the processor's floating point, which is what is
  being judged.

  One more calls 48 functions the translator has never seen, each a single straight-line block of
  160 operations between loading and storing seventeen general and sixteen vector registers: more
  live values than an x86-64 host has registers, so a translator's register allocator spills, and
  a mistake in its bookkeeping shows as a wrong word. The operations are drawn by a fixed
  pseudo-random sequence from add, subtract, the logical operations, shifts and rotates, multiply,
  multiply-add and high multiply, ADDS followed by CSEL on each of fourteen conditions, CLZ, and
  vector add, multiply, shifts and logic with moves between the two register files.
  `tools/jit-blocks.py` writes the functions and the state each must leave
  (`source/jitblocks.c`), from the architecture's rules restated in Python, sharing no code with
  the program; Unicorn agreed with all 48 states when they were written. Each block is called
  twice: the first call is where an emulator compiles it, the second only runs it, and a note
  says what both took and what compiling cost a block, here under Eden's x86-64 build:

  ```json
  {"type":"note","text":"cpu compile: 48 blocks of 160 operations, first calls 14993 us, second calls 2 us, 312316 ns a block to compile"}
  ```

  The note is for comparing two builds of one emulator on one machine; the verdict is the state.
  On the console the two calls differ by a cold instruction cache and nothing more.

  Three cover base AdvSIMD instructions dynarmic has no translation for, found by sampling the
  instruction groups recompiled games execute and keeping what a Cortex-A57 runs (Unicorn's model)
  and dynarmic refuses: SQRSHL and UQRSHL on every lane width and as scalars, sixteen instructions;
  SQDMLAL, SQDMLSL and SQDMULL as vectors, by element, in their upper-half forms and as scalars,
  twenty six; SQRSHRN, UQRSHRN and SQRSHRUN as scalars, eighteen. Each stores its register and
  FPSR, checked against references in integer arithmetic (`source/cpuref.c`), with inputs that
  saturate in 35 of the 60 and round in the rest. Eden logs the exception and skips the
  instruction, so the program goes on with the register never written: the cases fail there
  rather than end the program. The instructions sit in `source/cpugaps.c`, apart from the case,
  so their machine code can be run on Unicorn against the same references before a console sees
  them.

  Seven hold the floating point rules a translator emulates in software or hands to a host whose
  own instructions differ, each lane against the Arm ARM's pseudocode worked out in integer
  arithmetic (`source/cpufpref.c`, Armv8.0 as the Cortex-A57 has it), and FPSR's five cumulative
  flags read after every register, so a lane that raised the wrong one is told apart:
  FRECPE and FRSQRTE on four registers of singles, normal, at the edges of the exponent (2^127
  and 2^126, whose estimates are denormal; denormals under and over 2^-128, where FRECPE overflows
  to an infinity), noughts, infinities, negative values and NaNs quiet and signalling; URECPE
  and URSQRTE, all ones below their ranges; FRECPX, which has only a scalar form, the largest
  exponent for noughts and denormals; FCVTN and FCVTL with FPCR.AHP set, where exponent 31 is a
  number (0x7c00 is 65536), a value past 131008 or an infinity saturates to 0x7fff with Invalid and
  no Inexact, and a NaN becomes nought; FCVTN of four NaNs with DN clear, keeping each payload's
  top nine bits, and set, giving 0x7e00; and FMAX, FMIN, FMAXNM and FMINNM on eight pairs: a quiet
  NaN against a number either way round, a signalling NaN against a quiet one either way (the
  signalling one wins, quieted, even second), the two noughts both ways (+0 the maximum, -0 the
  minimum), denormals of either sign and an infinity. The references agreed with Unicorn's
  AArch64 on 122,510 inputs, flags included, before a console saw them.
  ScarletNX fa431b5 passes all seven. Under Eden 6a9235c22d five pass: FRSQRTE raises Inexact on
  the normal register, which the pseudocode never does (`common/fp/op/FPRSqrtEstimate.cpp`, or the
  host's own estimate behind it), and FCVTN of a signalling NaN to half leaves Invalid clear
  (`common/fp/op/FPConvert.cpp`).

  Sixteen more are what ScarletNX's translator tests hold its code to, asked of the processor. SSHL
  and USHL, SRSHL and URSHL, SQSHL and UQSHL by a register, every lane width as vectors and the
  scalars each has, sixty forms in three cases, on the gap cases' inputs and on two more rows of
  64-bit lanes shifted by 64 and -64, 127 and -128, bits above the low byte that count for nothing;
  against `CpuRefShiftLane` in `source/cpuref.c`, QC included. CRC32B to CRC32X and CRC32CB to
  CRC32CX on four accumulators and data words, against the bit by bit definition (`CpuRefCrc32`),
  which the judge holds to the standard check values. FRINTN, FRINTP, FRINTM, FRINTZ and FRINTA on
  sixteen singles (halves either side of an even and an odd integer both ways, noughts under a half
  of both signs, which keep their sign, 2^23 - 0.5 and 2^23 + 1, the least denormal, infinity, NaNs
  quiet and signalling with payloads), then FRINTI and FRINTX under each of FPCR's four rounding
  modes, FRINTX alone raising Inexact (`CpuRefRoundSingle` in `source/cpufpref.c`). FMADD and FMSUB
  on rows worked out by hand from FPMulAdd: a product exact only when fused ((1 + 2^-23)(1 - 2^-24)
  - 1 is 2^-24 - 2^-47, where rounding the product first gives nought), an inexact one, 2 max - max
  with no overflow midway, and the signs of nought; and the NaN rules, where nought times infinity
  plus a quiet NaN is the default NaN with Invalid, not the quiet NaN, and a signalling addend wins
  over a quiet multiplicand. FCMEQ, FCMGE and FCMGT with NaN lanes false and Invalid raised by a
  signalling NaN alone for equality and by any NaN for the ordered compares. FADD, FSUB, FMUL and
  FDIV on four lanes at once, one a tie that rounds to even with Inexact, one a quiet NaN that keeps
  its payload, one a signalling NaN quieted with Invalid, one -0 against -0 (-0, +0, +0 and the
  default NaN). A signalling NaN stored from b, h, s, d and q registers keeps its bits and touches
  no byte past it. LDXP and STXP swap a 128-bit pair, and STXP after CLREX fails and leaves the
  pair. And CNTFRQ_EL0 says 19.2 MHz while 100 ms asleep counts at that rate on CNTPCT_EL0, the
  count libnx reads, a wake up to a second late allowed. The shift, CRC and rounding references, the
  fused rows, the compares and the lanes agreed with Unicorn's AArch64 on 98,161 checks, every input
  the cases use among them.
  ScarletNX 9bef605 passes all sixteen. Under Eden 6a9235c22d fourteen pass: FRINTN, FRINTP, FRINTM,
  FRINTZ, FRINTA and FRINTI raise Inexact where they round, which only FRINTX does (dynarmic's
  `backend/x64/emit_x64_floating_point.cpp`, `EmitFPRound`, takes ROUNDSS or ROUNDSD for every
  rounding but FRINTX's, read at reden 44395ac49c, and the host's precision flag reaches FPSR).

  The last two read system registers a game may reach from EL0: CNTVCT_EL0, the virtual count,
  which has to move forward with the physical one, and DAIF, which holds nothing outside its four
  mask bits. dynarmic has no translation for either and reaches UNREACHABLE, which ends the
  program, and the console's kernel may refuse EL0 either of them, which a console run settles.

  The cases run in this page's order, and every one runs in every mode. Some end the program on a
  machine that gets them wrong: the two registers under dynarmic, SM4 on the console, whose
  processor lacks it, and on a translator that cannot compile it, and the conversions on a
  translator that cannot compile them without SSE4.1, which calls a null pointer there. Each says
  it started before its instruction, so such a machine loses that case alone: the next launch
  skips it as crashed and goes on with the one after ([When the program ends in the
  middle](../Crashes.md)). Console build only, since its cases are AArch64 instructions.

  A line whose answer Unicorn's AArch64 agreed with says `reference`: the six the fuzzer found, the 48 blocks, the seven
  floating point rules and the shifts, CRCs, roundings, fused rows, compares and lanes. The count leading zeros, the
  three gap cases, the stores of a NaN, the exclusive pair, the counter's frequency and the two system registers,
  whose answers only the Arm ARM gives here, say `spec` ([Where an answer comes from](../Report.md)).

- **ps1cycles**, on the PS1's EXE only (`ps1/ps1cycles/`): the R3000A's cost of an instruction as a program sees it,
  a loop of 63 instructions (its count's decrement, 60 NOPs, the branch and its delay slot) timed with root counter
  2 at the CPU clock, with interrupts off (EnterCriticalSection), as the difference between 2n and n passes so the
  call around them drops out. Run at its own address in KSEG0 once to fill the instruction cache, then timed there,
  it should cost 1 cycle an instruction (between 0.990 and 1.050): psx-spx's R3000A runs an instruction a cycle and
  its i-cache holds 4096 bytes of KUSEG and KSEG0 code. Run at its KSEG1 mirror, which bypasses the cache, each
  instruction is a fetch from RAM, and psx-spx's "DRAM Hyper Page mode" gives a CPU DRAM access as "1 opcode cycle
  plus 6 waitstates, ie. 7 cycles in total" (between 6.5 and 7.5). Both lines say `spec`; no console has run them
  yet. A machine that costs every instruction the same, wherever it comes from, fails one of the two or both.
  Then the data side, with the same timing, from the cache: a loop of 30 loads of one word, each followed by an add
  of the loaded register in its load delay slot, and 33 other instructions at 1 cycle, gives a load's cost. From the
  scratchpad, psx-spx's data cache used as fast RAM, a load is its own cycle (between 0.990 and 1.050); from RAM,
  which no data cache serves, a CPU DRAM access, 7 cycles (between 6.5 and 7.5); from the BIOS ROM through KSEG1,
  the access time "Memory Control"'s formula gives for the Delay/Size and COM_DELAY the program reads there, within
  a cycle (29 for the BIOS's 0013243Fh and 00031125h); from I_STAT, an I/O port, the cost no document gives yet,
  said as `unreferenced`. Four stores in a row to RAM, with 56 NOPs after them in each pass, cost a cycle each, as
  psx-spx's write queue holds 4 words (between 0.990 and 1.050 an instruction). Sixteen in a row, more than it
  holds, wait for it to empty, at a rate no document gives: that case says a store's cost over the run,
  `unreferenced`, so a console's run gives the number. A load from RAM with 6 instructions that do not need its
  value before an add that does says whether those instructions wait for the load (14 cycles a group) or run while
  it waits (down to 8), which no document gives either, `unreferenced`. Last, the multiplier and the GTE: an
  operation followed at once by a read of its result (MFLO, MFC2), 30 a pass, gives how long the read waits beside
  the two instructions' own cycles, which psx-spx's "Multiply/divide" gives as 6, 9 or 13 for a multiply by rs's
  size (MULTU and MULT, three each) and 36 for DIVU and DIV, and its GTE command list as each command's cycles:
  RTPS 15, RTPT 23, NCLIP 8, AVSZ3 5, MVMVA 8, SQR 5, NCDS 19, NCCT 39 (each within a cycle). Then DMA: an OTC
  burst of 2000h words starts, 4095 instructions run from the cache, and a read of the counter follows, all without
  a RAM access, after a first round of the same code that fills the cache. psx-spx's "CPU Operation during DMA" keeps the CPU running on its cache during a transfer and holds
  a RAM or port read until the transfer's end, and its "DMA Transfer Rates" gives OTC a word a cycle: the read comes
  at the burst's end, from 8192 cycles and below 10240, where a CPU that stops for the whole burst takes 12287.
