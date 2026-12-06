# On the PS1

## Index

* [The EXE](#the-exe)
  * [Build it](#build-it)
  * [Run it](#run-it)
  * [What it runs](#what-it-runs)
  * [What fits in its memory](#what-fits-in-its-memory)
  * [Its disc](#its-disc)
* [Where it leaves its report](#where-it-leaves-its-report)

## The EXE

`ps1/` is Amberlith's PS1 frontend ([Frontends](Frontends.md)): one PS-X EXE for the R3000A that holds the judge and
the libc family's cases, the same C the NRO runs (`source/portable.txt`), in the GBA's shape: the report alone, its
mode compiled in. Every machine that runs it writes the same report, so a case that passes on the console and fails in
an emulator names something the emulator does differently.

### Build it

```sh
tools/ps1-toolchain.sh /opt/ps1-toolchain              # once: binutils, GCC and newlib from their sources
make -f ps1.mk PS1_TOOLCHAIN=/opt/ps1-toolchain        # build-ps1/amberlith.exe
```

`tools/ps1-toolchain.sh` builds the toolchain the CI keeps between runs: binutils 2.45, GCC 15.2.0 for C and newlib
4.6.0, for `mipsel-none-elf`, MIPS I without a floating-point unit (`-march=r3000 -msoft-float`), every library with
`-G0` and a section for each function. GNU's two tarballs are held to their signatures and GNU's keyring, newlib's to
the sha512 sourceware publishes, before anything is unpacked. It needs a host C and C++ compiler, GMP, MPFR and MPC's
headers, `curl` and `gpgv`.

The program is C23 with GNU's extensions (`-std=gnu23 -Wall -Wextra -Werror`) on newlib, with no SDK: what newlib
leaves to a system is `ps1/`'s.

- `ps1/start.S` clears the zeroed data, sets the stack at the top of the RAM and calls `main`; its value goes to the
  BIOS's `exit`, A(06h). The BIOS calls are jumps to `0xA0` with their number in `$t1`.
- `ps1/posix.c` gives newlib its system calls: standard output and error to the BIOS's TTY, `putchar`, A(3Ch); the
  heap from the program's end up to the stack. Files, folders, the clock, threads and sockets fail with `ENOSYS`.
- `ps1/include` declares the folders and sockets newlib leaves to a system, for the engine to compile; `ps1.mk` opens
  the declarations newlib keeps behind `_POSIX_TIMERS`, `_POSIX_MONOTONIC_CLOCK` and `_POSIX_THREADS`.
- `ps1/exe.ld` lays the program out from `0x80010000`, and `tools/ps1-exe.py` makes the PS-X EXE the BIOS loads, as
  psx-spx's "CDROM File Formats" lays it out: a header of 2048 bytes (`PS-X EXE`, the initial PC at `0x10`, the load
  address at `0x18` and the size at `0x1C`, a whole number of 2048-byte sectors, every other field zero), then the
  program. The CI checks it is the very file PSn00bSDK's `elf2x` (v0.24) makes of the same ELF.

The build names itself from `VERSION` and git as the NRO's does ([Versions](Versions.md)), so a report's folder is the
commit's.

### Run it

- On a console: sent through a serial cable by a loader, or from a disc. The report goes out the BIOS's TTY.
- In xspe's PS1 machine: `kit --headless --no-gpu --exe build-ps1/amberlith.exe > out.txt`, then
  `python3 tools/ps2-report.py out.txt -o report.jsonl`, which reads the PS1's TTY as it reads the PS2's.

No screens: the run starts by itself and leaves once its report is closed.

### What it runs

The judge's selfcheck, the libc and clocks families' references and the ported suite's judge's, the libc suite, the C
library alone (newlib) ([libc](families/Libc.md)), and the clocks family ([clocks](families/Clocks.md)): root counter
2 at an eighth of the CPU clock, kept to 64 bits, and root counter 0 at the CPU clock, counted against counter 1,
which counts the lines and which the vertical blank sets to nought; the counters' modes are put back after. Then
ps1tests: the ported programs of ps1-tests, a console's own suite, each judged against what a console printed for it
([The port](Autotests.md#the-port)); they write the DMA's, the GPU's and the SPU's registers and the sound RAM, turn
the coprocessors' bits in SR off and on, and two of them point the exception vector at `0x80000080` to a handler of
their own; each puts back what it changed ([ps1-tests on the PS1](Autotests.md#ps1-tests-on-the-ps1)). Then
ps1bios, the BIOS's Kanji font: where B(51h) Krom2RawAdd puts charsets 2 and 3 and their glyphs
([ps1bios](families/Kernel.md#ps1bios)). Then ps1cd, the CD-ROM controller through its registers, with its IRQ masked:
the interrupts that answer each command and their order, the TOC of the program's own disc, a read's rate and Pause's
time ([ps1cd](families/Fs.md#ps1cd)); run from the EXE alone, with no disc in the drive, it runs its first case and
skips the rest. Then ps1cycles, the CPU's cost of an instruction, a loop timed with root counter 2 at the CPU clock
from the instruction cache and from RAM uncached ([ps1cycles](families/Cpu.md#ps1cycles)). Last, ps1card, a file of its
own made on the memory card in slot 1, found again by its name and erased ([ps1card](families/Fs.md#ps1card)); it
touches no other file, and none on a card that is full or already holds one of its name. The mode `quick libc clocks
cpu kernel fs`, compiled in. No system suite: the PS1 has no threads, and the C library no clock. No socket suite: it
has no network.

### What fits in its memory

The PS1 has 2 MiB of RAM, the first 64 KiB the BIOS's. The program runs from `0x80010000`, the stack is the top 64 KiB,
and the link is held to leave the heap at least 64 KiB between them; `ps1.mk` says what the code, the constants, the
data and the zeroed data take. So the frontend differs from the others as the GBA's does:

- **No runner, no files.** The run is the report alone, as on the GBA, with `BASELINE_CASES_MAX` at 16.
- **The judge's other steps stay out.** Its support step keeps more than the PS1's memory, and `RunReference` holds
  every family's references; the PS1's reference step is `RunReferenceLibc`, `RunReferenceClocks` and
  `RunReferenceAutotests`, and the link leaves the rest out.

### Its disc

```sh
tools/mkpsxiso.sh ~/mkpsxiso                                   # once: mkpsxiso v2.30 from its source
make -f ps1.mk disc MKPSXISO=~/mkpsxiso/bin/mkpsxiso         # build-ps1/disc/amberlith.cue and amberlith.bin
python3 tools/disc-check.py ps1 build-ps1/disc/amberlith.cue build-ps1/amberlith.exe
```

A CUE and a BIN of raw 2352-byte sectors, one data track in mode 2, written by mkpsxiso
(https://github.com/Lameguy64/mkpsxiso, GPL-2.0), the tool PSn00bSDK makes discs with, which `tools/mkpsxiso.sh`
builds at its release v2.30, held to the commit its tag names. The track holds `AMBERLIT.EXE` (the EXE, under a name
of eight and three) and the `SYSTEM.CNF` the BIOS reads, `BOOT = cdrom:\AMBERLIT.EXE;1`, `TCB = 4`, `EVENT = 10`,
`STACK = 801FFFF0` (the stack `ps1/start.S` sets is its own all the same), system and application `PLAYSTATION`, its
files' dates the commit's. No licence data is on it: a console's own drive asks for it, an emulator does not
(`kit build-ps1/disc/amberlith.cue`). `tools/disc-check.py` reads it back as the BIOS would, each sector checked on the
way (its sync pattern, its address, mode 2 form 1 and its EDC): the primary volume descriptor, `SYSTEM.CNF`, and the
file its `BOOT` names, which must be the EXE byte for byte. Each release carries the two in one zip,
`amberlith-ps1-disc-<version>.zip`, the CUE naming the BIN ([Releases](Releases.md)).

## Where it leaves its report

On the BIOS's TTY, every line in pieces of at most 254 bytes, each ending in a newline, as the PS2's are
([On the PS2](PS2.md#where-it-leaves-its-report)), then `AMBERLITH DONE` with the counts. xspe prints the TTY as the
program writes it; a console sends it out its serial port. There is no file: the report says so in a note.
