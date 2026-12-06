# On the GameCube

## Index

* [The DOL](#the-dol)
  * [Build it](#build-it)
  * [Run it](#run-it)
  * [What it runs](#what-it-runs)
* [Where it leaves its report](#where-it-leaves-its-report)

## The DOL

`gc/` is Amberlith's GameCube frontend ([Frontends](Frontends.md)): one DOL for the Gekko that holds the judge and
the libc and clocks families' cases. It runs the same C as the NRO (`source/portable.txt`) and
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
one a field.

The mode is `quick libc clocks`, compiled in. No socket suite: the frontend brings up no network. No
support step: it writes files, and the GameCube has nowhere to keep them. The run is on a thread with a 1 MiB stack
of its own, as libogc's main thread has 64 KiB.

## Where it leaves its report

On the expansion interface's UART (channel 0, device 1, the address 0x800400, as libogc's `WriteUARTN` drives it),
every line in pieces of at most 254 bytes, each ending in a newline, as the PS2's are
([On the PS2](PS2.md#where-it-leaves-its-report)), then `AMBERLITH DONE` with the counts. A USB Gecko in slot B gets
the same bytes. There is no file: the report says so in a note.
