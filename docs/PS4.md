# On the PS4

## Index

* [The program](#the-program)
  * [Build it](#build-it)
  * [Run it](#run-it)
  * [What it runs](#what-it-runs)
  * [Its cores](#its-cores)
  * [A test program for the PS4 that was there already](#a-test-program-for-the-ps4-that-was-there-already)
  * [No console has run it yet](#no-console-has-run-it-yet)
* [Where it leaves its report](#where-it-leaves-its-report)

## The program

`ps4/` is Amberlith's PS4 frontend ([Frontends](Frontends.md)): one x86-64 program for the console's Jaguar cores,
built with the OpenOrbis PS4 Toolchain, whose code holds the engine and the libc and clocks families' cases, the same
C the NRO runs (`source/portable.txt`). `ps4.mk` makes it two ways: `amberlith.elf`, with its symbols, for a
debugger, and `eboot.bin`, the fake-signed program (OpenOrbis's `create-fself`) a console with homebrew enabled and an
emulator start. Every machine that runs it writes the same report, so a case that passes on the console and fails in
an emulator names something the emulator does differently.

### Build it

```sh
export OO_PS4_TOOLCHAIN=$HOME/OpenOrbis/PS4Toolchain   # where OpenOrbis's release is unpacked
make -f ps4.mk                                         # build-ps4/eboot.bin
```

It needs OpenOrbis's release, which unpacks in a folder of the user's with no root, and a clang and an ld.lld of
LLVM 18 or newer (`make -f ps4.mk CC=... LD=...` names others). The CI builds with its v0.5.4
(`toolchain-llvm-18.tar.gz`), held to the release's SHA-256, and the runner's clang and lld. The way the CI installs
it:

```sh
curl -sSfL -o toolchain.tar.gz \
  https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/download/v0.5.4/toolchain-llvm-18.tar.gz
echo "3c7cd5bb593ca74fa1c13fd59f3938dc0fc07985167f7275063019e63abe4526  toolchain.tar.gz" | sha256sum -c -
tar xzf toolchain.tar.gz              # ./OpenOrbis/PS4Toolchain
export OO_PS4_TOOLCHAIN=$PWD/OpenOrbis/PS4Toolchain
```

The program is C23 (`-std=c23 -Wall -Wextra -Werror`), built for the Jaguar as OpenOrbis's samples build
(`--target=x86_64-pc-freebsd12-elf -march=btver2 -fPIC`), with OpenOrbis's headers as the system's (`-isystem`). Its C
library is OpenOrbis's musl, linked in, whose system calls are libkernel's own functions, which the system binds by
their NIDs when it loads the program; nothing else is linked. The build names itself from `VERSION` and git as the
NRO's does ([Versions](Versions.md)), so a report's folder is the commit's.

### Run it

- On a console with homebrew enabled: through a loader that starts an `eboot.bin`. OpenOrbis's package of a
  program asks for files of the system's (`sce_sys/about/right.sprx`) that this repository does not carry, so there
  is no package yet.
- In xspe (scarletnx/xspe): `kit --headless --fs-root DIR build-ps4/eboot.bin`, the mode file at
  `DIR/ps4/data/amberlith/mode`.

The program has no screens yet: a run leaves when its report is closed, whatever the mode file says, and a detailed
run says so in a note.

### What it runs

The judge first, always, every reference included; then the libc family whole: libc, the C library alone
(OpenOrbis's musl); system, its threads (pthreads, libkernel's) and its clock; socket, libkernel's sockets on loopback,
which need nothing brought up ([libc](families/Libc.md)). Then the clocks family ([clocks](families/Clocks.md)):
`clock_gettime(CLOCK_MONOTONIC)`, the one source whose rate a public document gives, `CLOCK_REALTIME`, `time()`, the
time-stamp counter (`sceKernelReadTsc`, its rate as `sceKernelGetTscFrequency` reports it), libkernel's process time
counter (`sceKernelGetProcessTimeCounter`, as `sceKernelGetProcessTimeCounterFrequency` reports it) and its process
time (`sceKernelGetProcessTime`). Their rates are counted against the monotonic clock, not yet against the display's
vertical blanks: the video out's are the next.

### Its cores

A program on the PS4 runs on the cores of the APU's eight the system lets it have, so the frontend asks the system
which (libkernel's `cpuset_getaffinity`, FreeBSD's, for the process; OpenOrbis's musl answers ENOSYS to
`sched_getaffinity`) and names that many
(`cores` in its `RunnerFrontend`, [The cores](Frontends.md#the-cores)): every case the engine can share out is shared
over them. The report says how many it was given, or the errno of a refusal, with which the cases spread nothing.

### A test program for the PS4 that was there already

No public test suite of the PS4 was found to port, as ps2autotests and ps1-tests were for the PS2 and the PS1
([Consoles' own test suites](Autotests.md)). OpenOrbis's release carries three test programs (`tests/`: a function
pointer, thread-local storage and a timing of malloc's lock), which print what they did and hold it to no expected
answer, and its samples, which show a feature each. The engine's cases ask the same of the C library and its threads
with answers that are checked, so neither is taken; the samples are where the next suites (the pad, the video out,
the GPU) start from.

### No console has run it yet

Every answer here is the engine's, held to the same documents as on every other machine. Until a console has run it,
each is a claim about the PS4, and a case that fails there points at the reading as much as at the machine.

## Where it leaves its report

`/data/amberlith/`, the folder a homebrew program may write, laid out as `sdmc:/amberlith/` is on the Switch
([The report](Report.md)): the mode file, the crash list and `runs/<commit>/report.jsonl`. Every line also goes to
standard output, which the system's log, a loader's console and an emulator print.
