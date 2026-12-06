# On the GameCube

## Index

* [The DOL](#the-dol)
  * [Build it](#build-it)
  * [Run it](#run-it)
  * [What it runs](#what-it-runs)
  * [No console has run it yet](#no-console-has-run-it-yet)
* [Where it leaves its report](#where-it-leaves-its-report)

## The DOL

`gc/` is Amberlith's GameCube frontend ([Frontends](Frontends.md)): one DOL for the Gekko that holds the judge, the
libc and clocks families' cases and the GameCube's own suites. It runs the same C as the NRO (`source/portable.txt`) and
has the PS1's shape: the report alone, its mode compiled in. Every machine that runs it writes the same report, so a
case that passes on the console and fails in an emulator names something the emulator does differently.

### Build it

```sh
make -f gc.mk                     # build-gc/amberlith.dol, with DEVKITPRO set
```

devkitPPC and libogc, as devkitPro's installer or its container `devkitpro/devkitppc` sets them up. The program is
C23 with GNU's extensions (`-std=gnu23 -Wall -Wextra -Werror`) for libogc's headers, built for the Gekko as
devkitPPC's `gamecube_rules` builds (`-mogc -mcpu=750 -meabi -mhard-float`). `elf2dol` makes the DOL of the ELF.
The build names itself from `VERSION` and git as the NRO's does ([Versions](Versions.md)).

### Run it

- On a console: from a loader that starts a DOL (Swiss, or a serial or network loader). The report goes out the
  expansion interface's UART, and to a USB Gecko in memory card slot B when one answers.
- In xspe's GameCube machine: `kit --no-gpu --deterministic --frames 3600 build-gc/amberlith.dol > out.txt`, then
  `python3 tools/ps2-report.py out.txt -o report.jsonl`, which reads the UART's lines after xspe's `exi uart: ` as it
  reads the PS2's after `tty: `.

The screen shows the version, then each step's name as it starts; the program stays on its last screen once the
report is closed, as there is nothing to return to.

### What it runs

The judge's selfcheck, then the libc and clocks families' references. Then the libc suite, the C library alone
(newlib), and the system suite, the C library's threads and clock over libogc's
([libc](families/Libc.md)). Then the clocks family ([clocks](families/Clocks.md)): the time base, at a quarter of
the 162 MHz bus clock, `clock_gettime(CLOCK_MONOTONIC)` and `time()`, against the video interface's retrace interrupt,
one a field. Then the GameCube's own suites:

- **gccpu**, the Gekko's own instructions ([the processor](families/Cpu.md)): the paired singles' quantized
  loads and stores, the paired arithmetic, moves, compares and estimates, and the 32-bit integer unit;
- **gcoea**, its operating environment ([the processor](families/Cpu.md)): the system call and program
  exceptions, HID2's enable bits, the cached and uncached mirrors of memory, and the decrementer;
- **gchw**, the console's interfaces as libogc drives them ([kernel](families/Kernel.md#gchw)): the video
  interface's display interrupt, the SRAM's checksums, a controller's type, and ARAM's DMA;
- **gcgx**, the graphics processor as libogc's GX drives it ([graphics](families/Graphics.md#gcgx)): triangles,
  depth, scissor, blending and the alpha test read back from the EFB, the texture environment's stages, every
  texture format, and the EFB's copies to textures and to the XFB.

The mode is `quick libc clocks cpu kernel graphics`, compiled in. No socket suite: the frontend brings up no network. No
support step: it writes files, and the GameCube has nowhere to keep them. The run is on a thread with a 1 MiB stack
of its own, as libogc's main thread has 64 KiB.

### No console has run it yet

Every answer of the GameCube's suites is this program's reading of the documents each case names: IBM's PowerPC
750CL User's Manual (the paired singles are the Gekko's extension), the 32-bit PowerPC Programming Environments
manual, libogc's sources for the hardware's registers and for GX, YAGCD and devkitPro's texture encoder for the
texture formats, and ITU-R BT.601 for the field rates and the XFB. None was checked on a console yet: until one is,
each is a claim about the console, and a case that fails there points at the reading as much as at the machine.
xspe's GameCube machine passes every case of the first three suites but two skips: libogc's newlib has no
`pthread_key_create` (the system suite's thread keys), and no document gives `CLOCK_MONOTONIC`'s step. It fails
every gcgx case: it runs no GX command yet, so no draw-done token comes back.

Dolphin 2609b ran the DOL as a check of this program, not as a judge, with its CPU's reads of the EFB on
(`[Hacks] EFBAccessEnable = True` in `GFX.ini`, off by default) and the copies written to memory
(`EFBToTextureEnable` and `XFBToTextureEnable` off). Every gcgx case passes on one of its renderers at least: 40 of
41 on its software renderer, whose display copy writes zeros to memory, and 40 of 41 on OpenGL, whose box filter
leaves 8 of 64 texels one below the mean in one channel. Of the first three suites it fails what it does not
describe: HID2's enable bits, a quantized store's infinity, NaN and denormal, the decrementer, and `cmpw`'s CR field
takes a summary overflow that `mtxer 0` cleared.

## Where it leaves its report

On the expansion interface's UART (channel 0, device 1, the address 0x800400, as libogc's `WriteUARTN` drives it),
every line in pieces of at most 254 bytes, each ending in a carriage return and a newline (Dolphin logs a line at
the first), as the PS2's are ([On the PS2](PS2.md#where-it-leaves-its-report)), then `AMBERLITH DONE` with the
counts. A USB Gecko in slot B gets the same bytes. There is no file: the report says so in a note.
