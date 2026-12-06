# On the PS2

## Index

* [The ELF](#the-elf)
  * [Build it](#build-it)
  * [Run it](#run-it)
  * [What it runs](#what-it-runs)
  * [Its floats](#its-floats)
  * [Its errno](#its-errno)
  * [Its memory card](#its-memory-card)
  * [Its disc](#its-disc)
  * [The IOP](#the-iop)
* [Where it leaves its report](#where-it-leaves-its-report)

## The ELF

`ps2/` is Amberlith's PS2 frontend ([Frontends](Frontends.md)): one ELF for the Emotion Engine that holds the engine
and the libc family's cases, the same C the NRO runs (`source/portable.txt`). Every machine that runs it writes the
same report, so a case that passes on the console and fails in an emulator names something the emulator does
differently.

### Build it

```sh
export PS2DEV=/usr/local/ps2dev PS2SDK=$PS2DEV/ps2sdk   # where ps2dev's release is unpacked
make -f ps2.mk                                          # build-ps2/amberlith.elf and build-ps2/AMBERLITH.ELF
```

It needs ps2dev's release `v2.0.0`, the one the CI installs, held to its hash: GCC 15.2.0 for the EE
(`mips64r5900el-ps2-elf`), newlib 4.6.0 and ps2sdk. C only, in C23 with GNU's `asm` (`-std=gnu23 -Wall -Wextra
-Werror`) for ps2sdk's headers, taken as the system's (`-isystem`); this program's own code holds to
[Code style](CodeStyle.md) all the same. The code goes without a small-data section (`-G0`), as ps2sdk's link script
wants, each function and object in a section of its own, so the link keeps only what the PS2's steps reach.
`AMBERLITH.ELF` is the same program without its symbols, the one a launcher starts.

The build names itself from `VERSION` and git as the NRO's does ([Versions](Versions.md)), so a report's folder is the
commit's.

### Run it

- On a console: from a launcher such as uLaunchELF, with a memory card in slot 1 for the report.
- In xspe's PS2 machine: `kit --headless --deterministic build-ps2/AMBERLITH.ELF > out.txt`, then
  `python3 tools/ps2-report.py out.txt -o report.jsonl`.

No screens to choose from: the screen names each step as it starts (ps2sdk's debug screen), and a run leaves once its
report is closed, whatever the mode file says, as the DS's does.

### What it runs

The judge first, always, with the references of the suites the PS2 runs, the libc and clocks families'; then libc, the
C library alone (ps2sdk's newlib), and system, its threads and clock ([libc](families/Libc.md)). No socket suite yet:
the network adapter's modules are not brought up. Then the clocks family ([clocks](families/Clocks.md)): timer 1 at
a 256th of the bus clock, kept to 64 bits, timer 0 at the bus clock, ps2sdk's `GetTimerSystemTime`, the EE core's
Count and the C library's clocks, counted against the GS's VSINT, NTSC's fields since `init_scr` puts the GS there;
the family takes timers 0 and 1 and puts their modes back, ps2sdk's timer keeping 2 and the kernel 3. The PS2's own suites (the vector units, the GS) come after these as they
are written.

Then the console's own suite, ps2autotests, as the ELF carries it ([The port](Autotests.md#the-port)): the step
`ps2autotests` (the cpu family), the cpu area's programs for the EE and then the seven for the IOP, and the step
`ps2autotests-kernel` (the kernel family), the sixteen IOP programs of its kernel area. Each IOP program is a module
the EE loads, and every wait for it has a limit: a program that hangs is skipped as `crashed`, with the step it hung
in, and the one after it runs ([Its IOP programs](Autotests.md#its-iop-programs)). The iop step is last
([The IOP](#the-iop)).

The main thread's stack is the 128 KiB ps2sdk's link script gives it, and the judge's journal checks keep up to
296 KiB in one frame (`t_journal.c`'s `CheckReading`), so `main` runs the engine on a thread with a 1 MiB stack.

### Its floats

The EE's floating-point unit is single precision and not IEEE 754's: no denormals, no infinities or NaNs, and its
results rounded toward zero (the EE Core manual's FPU chapter). GCC uses it for `float` and does `double` in software,
and its `float` follows the unit: `INFINITY` is the largest value, `0x7FFFFFFF`, and the compiler says it has no NaN
(`__FLT_HAS_QUIET_NAN__` is 0). So the judge's three selfcheck cases about a NaN are skipped there, `unavailable`, with
what `0 / 0` gave; its unit in the last place is made from a value's exponent bits, never from `INFINITY`. A case
whose expected value comes from IEEE arithmetic can fail on the console for that alone; what the console gives is the
reference an emulator is held to.

The unit's multiplier gives some exact products one unit low: a console's `mul.s` of 1 by `0x3FFFFFFF` is
`0x3FFFFFFE`, of `0x3FFFFFFF` by 1 `0x3FFFFFFF` (ps2autotests' cpu/ee_fpu/muldiv), the radix-4 Booth tree of PCSX2's
pull request 12001 (`PS2Float.cpp`), which matched a console on 65,536 multiply-adds there. Through it, newlib's
`logf(10)` as this ELF computes it (fdlibm's, its constants truncated by the compiler) loses a unit in `3 *
0x3F317180`, `0x4005151F` where the product is `0x40051520`, and gives `0x40135D8C`, 2 units below the correctly
rounded `0x40135D8E` (xspe's R5900 description, instruction by instruction). So libc's libm case holds a float to 2
units here, a double to 1 (doubles are software, IEEE's), and its line names that bound and the functions past 1 unit,
on a pass too: the case's name keeps the 1 ulp the reports of earlier versions compare by. No console has run it: the
bound is derived.

### Its errno

A program built against ps2sdk's headers has two errnos. ps2sdk's `common/include/errno.h`, which the build finds
before newlib's, makes `errno` a global of its own (`extern int errno`), and ps2sdk's libcglue (`open`, `mkdir`, ...)
sets that one; newlib's own functions set the field `__errno()` points at, `_REENT->_errno`, as their library was
built. So `strtod` and `strtol` past their range return the clamped value and leave `errno` at 0: libc's case of them
fails on a console for that alone, with no system call between the store and the read for a machine to change, and an
emulator is held to that failure. Its line then says what the library's own errno held. Fixed in ps2sdk, it would
pass with no change here.

### Its memory card

What this program writes on the card in slot 1 (`mc0:/AMBERLITH/`) follows MCMAN's rules as ps2sdk's mcman
(`iop/memorycard/mcman`, a homebrew reimplementation of the console's MCMAN, not the ROM's own module) has them; no
console has run them, so they are derived:

- A name between slashes is kept in 32 bytes: a longer one is stored cut and not found again (mcman_getdirinfo
  compares the whole name). The picture writer cuts a stem to 19 bytes, room for its longest suffix,
  `-expected.pam`, and numbers two that come out alike; a root with a longer name is refused, and the support
  suite's case for it names the length given and the 32. The longest root is made of names of 32 bytes, a level
  each.
- An open with O_CREAT makes a file anew, over one that is there (mcman_open2), and newlib's `fopen(path, "a")`
  asks for O_CREAT: a file added to is opened as it is and its end sought, and made only when there is none
  (`source/append.h`).

### Its disc

```sh
make -f ps2.mk disc        # build-ps2/amberlith.iso, with xorriso
python3 tools/disc-check.py ps2 build-ps2/amberlith.iso build-ps2/AMBERLITH.ELF
```

An ISO 9660 image of 2048-byte sectors, volume `AMBERLITH`, holding `AMBERLIT.ELF` (the program without its symbols,
under a name of eight and three, as the format's first level allows) and the `SYSTEM.CNF` the boot ROM reads,
`BOOT2 = cdrom0:\AMBERLIT.ELF;1`, `VER = 1.00`, `VMODE = NTSC`. Its dates are the commit's (`SOURCE_DATE_EPOCH`), so
a commit makes the same image again. An emulator boots it as a disc (`kit build-ps2/amberlith.iso`); a console's own
drive asks for what only a pressed disc carries, so on a console the ELF goes through a launcher.
`tools/disc-check.py` reads it back as the boot ROM would: the primary volume descriptor, `SYSTEM.CNF`, and the file
its `BOOT2` names, which must be the ELF byte for byte. Each release carries it as `amberlith-ps2-<version>.iso`
([Releases](Releases.md)).

### The IOP

The last step, `iop` (the kernel family), asks the I/O processor through the SIF: SMFLAG once the EE's RPC is up, a
test module of Amberlith's own (`ps2/iop/amberlith_iop.c`, built with ps2dev's IOP compiler and held in the ELF)
loaded from a buffer with three arguments, what the module saw at its start, the errors of a module that is missing
or no module at all, and buffers of 0 to 65536 bytes sent to the module's RPC server and back reversed. Every
wait for the IOP ends after 120 vertical blanks (two seconds of the EE's clock where none arrives), and a case that
waited that long says so and how many went by: on a machine that runs no IOP code, the module never answers. The
loads go through `ps2/iopload.c` as ps2autotests' IOP programs do, each wait with its limit: a load that hangs is its
case's `crashed`, with the step it hung in ([Its IOP programs](Autotests.md#its-iop-programs)), and the next case runs.

What ps2sdk documents is judged by it (CMDINIT in SMFLAG, which its `sceSifInitCmd` waits for, a resident module's
start, an error for a missing module); what only a console can say (the whole of SMFLAG, `argv[0]` of a module from a
buffer, which error a missing module gives) is skipped as `unreferenced`, with the value, until a console's run gives
the reference.

## Where it leaves its report

`mc0:/AMBERLITH/` on the memory card in slot 1, laid out as `sdmc:/amberlith/` is on the Switch
([The report](Report.md)): the mode file, the crash list and `runs/<commit>/report.jsonl`, with the IOP's card
modules loaded from the console's ROM (`rom0:SIO2MAN`, `rom0:MCMAN`). Every line also goes to the EE's serial port, in
pieces of at most 254 bytes, each ending in a newline: xspe prints each after `tty: `, and a console with a serial
cable sends it out at 38400 baud. `tools/ps2-report.py` joins the pieces back into the report. Where the card takes
no file, the run's report is on the serial port alone.
