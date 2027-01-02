# The libc family

The C library and what it asks of the system under it, the same cases on every frontend ([Frontends](../Frontends.md)):
`source/tests/t_libc.c`. Each case holds the library to what the C standard or POSIX defines, never to what one
library chose where the standard lets it choose (strerror's words, the sign a NaN prints with, `%a`'s first digit),
so the console's newlib, Android's bionic and a PC's glibc all pass, and an emulator or a translation layer that
answers otherwise is wrong. The word `libc` runs it ([The mode file](../ModeFile.md)); on the console only when named,
on Android in every run that names no family, and the host build runs it every time.

<!-- counts: family libc -->
| Suite | Cases | With a judge | Console | Driver | Reference | Emulator | Spec | Without one | Not yet known |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| libc | 10 | 10 | 0 | 0 | 0 | 0 | 10 | 0 | 0 |
| system | 13 | 13 | 0 | 0 | 0 | 0 | 13 | 0 | 0 |
| socket | 3 | 3 | 0 | 0 | 0 | 0 | 3 | 0 | 0 |
| **All** | **26** | **26** | **0** | **0** | **0** | **0** | **26** | **0** | **0** |
<!-- /counts -->

Three suites, by what each needs from the machine; a frontend runs the ones its machine has:

- **libc**, the library alone: `snprintf` of integers with widths, precisions and flags, and of floats
  rounded to their precision with infinities and NaNs as C words them (`%F` left out, which its line says, by a newlib
  built without C99's formats, PSL1GHT's and VitaSDK's: [the PS3's C library](../PS3.md#its-c-library)); `sscanf`; `strtod` and `strtol` on hex floats,
  overflow with `ERANGE` and base 0's prefixes; the string functions; `qsort` and `bsearch`; `qsort` of sixteen
  three-byte records, four to a key, held to every record whole and kept once with the keys in order and the ties in
  any order the library chose (the judge is `source/libcref.c`); `setjmp` and `longjmp`
  (1 for 0); `gmtime_r` and `strftime` of a fixed time in the C locale, which a program starts in whatever its
  environment says; and libm, each function within 1 ulp of its correctly rounded result, a float on the PS2 within 2,
  which its line names, on a pass too ([its floats](../PS2.md#its-floats)), and on the PS3 sin and cos exactly as
  its libm, newlib's mathfp, gives them, derived ([its C library](../PS3.md#its-c-library)) (tier ulp; the table is
  `source/libcmath.h`, which `tools/libc-math.py` computes in decimal at 100 digits).
- **system**, threads, clocks, POSIX signals/syscalls and memory-ordering litmus tests: four threads adding under one mutex, a key's destructor for each and
  each thread's own thread-local; the monotonic clock over a 20 ms sleep; `pthread_cond_timedwait`
  (`ETIMEDOUT`) and `pthread_cond_broadcast` waking two waiters; POSIX signals (`sigaction` with
  `SA_SIGINFO`, `sigprocmask`/`sigpending`, `SA_RESETHAND`, and `pthread_kill` to a worker thread);
  `sigsuspend` returning `EINTR` with the old mask restored and a clean `poll` afterward;
  `SA_RESTART` restarting a blocked pipe `read`, a plain handler yielding `EINTR`, and `nanosleep`
  always returning `EINTR` with remaining time; POSIX file I/O (`open`, `write`, `lseek`, `read`,
  `fstat`, `stat`, `unlink`), `/dev/zero`, and `/dev/null`; and six C11/AArch64 memory-ordering
  litmus tests (`SB`, `MP`, `MP_REL_ACQ`, `MP_HALF`, `WRC` across three threads, and spin-loop
  visibility), judged by `source/posixref.c` and `source/litmusref.c` (with unavailable POSIX or
  atomic features cleanly skipped on bare-metal C libraries).
- **socket**, the network stack on loopback (`PlatformSocketsOpen` first; a machine without it skips
  them as `unavailable`): a TCP connection that echoes, a UDP datagram there and back, and a connection to a closed
  port refused with `ECONNREFUSED`. A machine that refuses a stream socket while it says its network is off (Eden in
  its flight mode, its default) skips the two TCP cases as `unavailable`, with the errno and what the machine said
  ([The net family](Net.md#a-machine-with-its-network-off)); refused with the network on, they fail.

Android adds a fourth to the family, **bionic**, Java cases on native code: what the standard leaves to the library
as bionic words it (`-nan`, `strerror`), and the system under it (the loader, `mmap`, `/proc/self`, signals,
properties, the UTF-8 locale) ([On Android](../Android.md)).
