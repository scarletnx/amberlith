# The kernel family

## Index

* [How a case runs](#how-a-case-runs)
* [The cases](#the-cases)
* [The open questions](#the-open-questions)
* [What Eden does](#what-eden-does)
* [The judge, pinned](#the-judge-pinned)
* [svc](#svc)
* [ctr-svc](#ctr-svc)
* [gchw](#gchw)
* [ps1bios](#ps1bios)
* [lv2](#lv2)
* [prx](#prx)

<!-- counts: family kernel -->
| Suite | Cases | With a judge | Console | Driver | Reference | Emulator | Spec | Without one | Not yet known |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| sched | 8 | 7 | 0 | 0 | 0 | 0 | 7 | 1 | 0 |
| svc | 22 | 21 | 0 | 0 | 21 | 0 | 0 | 1 | 0 |
| lv2 | 4 | 4 | 4 | 0 | 0 | 0 | 0 | 0 | 0 |
| prx | 4 | 4 | 0 | 0 | 0 | 0 | 4 | 0 | 0 |
| ps2autotests-kernel | 15 | 14 | 14 | 0 | 0 | 0 | 0 | 0 | 1 |
| iop | 9 | 0 | 0 | 0 | 0 | 0 | 0 | 6 | 3 |
| **All** | **62** | **50** | **18** | **0** | **21** | **0** | **11** | **8** | **4** |
<!-- /counts -->

Two suites. The first, sched, is the kernel's scheduler as a program sees it: threads of chosen
priorities on one core, a mutex of the kernel's between them, and a thread in a loop with no
supervisor call holding the core. Only the word `kernel` runs it (see [The mode
file](../ModeFile.md)), since no console has yet shown that its cases never hang; the start screen
has no row for it, and a file that names it keeps it whatever the screen changes.

- **sched**: one says threads start on the core and at the priority asked (none
  tier); the seven after it each run a handful of threads and judge the order they ran in
  (position tier: which came first is the verdict, the time it took is not). If the first fails,
  the seven are skipped as `depends`.

A game hung at boot under a machine whose kernel lacked two of these rules: a thread spinning
with no supervisor call on core 0, at 45, held the core while a thread of 43 and the owner (46)
of a mutex a thread of 44 wanted both waited, and cores 1 and 2 sat idle. The three rules:

- **R1, inheritance.** The owner of a kernel mutex runs at the best priority among the threads
  waiting for it, down a chain of owners, and goes back to its own when it hands the mutex over.
- **R2, preemption.** A thread that becomes ready at a better priority takes its core at once,
  even from a thread in a loop with no supervisor call.
- **R3, migration.** A ready thread whose affinity mask holds an idle core runs there, rather than
  wait behind its own core's owner.

## How a case runs

Every thread of a case runs on core 1, alone in its mask unless the case says otherwise. A
watchdog runs on core 2 at priority 40, sleeping a millisecond at a time; after a second it tells
every loop to stop, and the case fails and goes on. The main thread, which waits blocked for the
threads to exit, is put on core 0 for the whole family and back where it was after: it runs at 44
there, and a thread spinning at a better priority on its core would starve it. No spinning thread
ever shares a core with the main thread (which spins itself, alone on core 0, while the yield of
the sixth case is read) or the watchdog, and every loop ends when the flag it reads is set or the
watchdog says stop, so a machine without one of the rules fails a case rather than hang the run.
The main thread waits for each thread up to a second past the watchdog; every thread is closed at
the end of its case, passed or failed. A thread that never exits keeps its stack and its handle,
the case says so, and the rest of the family is skipped: none is expected to, since every thread
that waits on a mutex waits for one whose owner runs once the loops stop. No case is in the hang
table for that reason.

The mutexes are libnx's `Mutex`, which marks its owner in the word it waits on and blocks in
`svcArbitrateLock`, so a thread waiting for one is a kernel waiter its owner can inherit from. The
priorities are the ones the hang showed: the waiter 44, the spinner 45, the owner 46; a thread
that preempts, or that the main thread starts on its own core, is 43, the end of a chain and the
thread behind the one that yields 50; the first case says if any of them is refused.

The thread behind the one that yields and the one the main thread starts are made by
`svcCreateThread` alone, as the step they take first is the verdict. A thread of libnx's runs
libnx's entry before its own, which loops and takes a lock all its threads share: a machine can
take the core back there, and a thread that holds the lock can stop it.

Each thread notes the steps it takes, with the system counter, in one trace (`SchedTrace` in
`source/schedref.h`, written with atomic stores); `SchedJudge` reads it once all of them exited.
The line gives the verdict, then every step in the order it happened and its time in ms:

```text
the flag 49.9 ms after the thread of 44 asked, while the thread of 45 spun: the owner ran at 44; held 0.0, spinning 0.2, asked 0.3, woke 50.0, got 50.1, flag set 50.1, flag seen 50.2, unlocked 50.3
no flag before the watchdog (1000 ms): the owner (46) never ran after its sleep while the thread of 44 waited for its mutex and the thread of 45 spun: it did not inherit 44; held 0.0, spinning 0.2, asked 0.3, watchdog 1000.0, stopped 1000.1, woke 1000.2, got 1000.3, flag set 1000.3, unlocked 1000.4
```

## The cases

| case | the threads | passes when | rule |
|---|---|---|---|
| threads start on the core and at the priority asked | 50 on core 0, 43 on core 1, 40 on core 2, each reading its core and priority | each reads its own; none tier | |
| the owner of a mutex runs at the priority of the thread waiting for it | the owner (46) locks and sleeps 50 ms; the spinner (45) reads a flag; the waiter (44) asks for the mutex and sets the flag once it has it | the spinner sees the flag before the watchdog | R1, R2 |
| the inherited priority passes down a chain of owners | the end (50) locks a second mutex and sleeps 50 ms; the owner (46) locks the first and waits for the second; the spinner (45); the waiter (44) asks for the first | the flag before the watchdog: the end of the chain ran at 44 | R1, R2 |
| a thread that becomes ready at a better priority takes the core from one spinning | the spinner (45); a thread of 43 sleeps 10 ms, then sets the flag | the flag before the watchdog; the line says how long after the sleep began | R2 |
| the owner goes back to its own priority when it hands the mutex over | as the first case | the mutex changes hands before the watchdog, the spinner sees the flag before the owner runs again, and the owner then reads 46 | R1; Q1 |
| a thread behind a spinning one moves to an idle core of its mask | the spinner (45); a thread of 46 with mask 0 to 2 and core 1 ideal reads its core and sets the flag | the flag before the watchdog, read on core 0 or 2 | R3 |
| svcSleepThread(0) leaves the thread on its core | a thread of 44, mask 0 and 1, spins until a thread of 50 (core 1 only) is ready behind it, with the main thread spinning on core 0: no core of its mask is idle; then reads its core, svcSleepThread(0), its core; then, the main thread blocked, its core until it changes or for 20 ms, svcSleepThread(-1), its core; then alone, mask 0 to 2, its core, svcSleepThread(-1), its core | its core is the same before and after svcSleepThread(0), the thread of 50 did not run before that call was back, every core read is in its mask, and the thread of 50 runs | Q2, Q3 |
| a thread started at a better priority on the caller's core runs before svcStartThread returns | the main thread (44, core 0) starts a thread of 43 on core 0 | the thread of 43 ran before the main thread was back from `svcStartThread` | R2 |

What moves the thread of the sixth case has to be the yield alone. The kernel moves a running
thread with another ready behind it to a core of its mask that falls idle, whatever the thread calls
meanwhile (Q3 B), and two cores change hands around the case: the main thread leaves core 0 as it
blocks, and the watchdog takes and leaves core 2 every millisecond. So the main thread keeps core 0
until the yield is read, and core 2 is out of the thread's mask.

Cases 1, 2 and 4 need R2 as well as R1: whatever happens on a core while a thread spins there
without a supervisor call, another core or a timer has to take the core from it. When the
preemption case fails, they cannot tell R1 apart, and their lines say which step never came.

## The open questions

- **Q1.** `svcGetThreadPriority` of an owner while a better thread waits for its mutex: A the
  priority it runs at (44), B its own (46). The owner reads it right after its sleep, while the
  waiter waits; the fourth case's line says which.
- **Q2.** `svcSleepThread(-1)` alone on a core, with idle cores in the mask: A the thread moves, B
  it stays (it only moves when its core has another thread ready). The sixth case's alone half says.
- **Q3.** A thread running on a core where another is ready, with an idle core in its mask:
  A it stays until it yields; B an idle core
  takes it at once, with no yield, which is what the scheduler reden ports does
  (`k_scheduler.cpp:284-308`, an idle core migrates the top thread of a core that has a next one).
  The sixth case's thread reads it after its `svcSleepThread(0)`: the main thread blocks, core 0
  falls idle, and the thread watches its core for 20 ms. The case passes under either answer, and
  its line says which one fit.

One note after the family adds up the answers of the cases that passed:

```json
{"type":"note","text":"sched: the passing cases answer Q1 A, Q2 B, Q3 B"}
```

## What Eden does

Read in reden at 75c12299a6, `src/core/hle/kernel/` unless said otherwise. Every case should pass;
read in the code, not run.

- R1: `svcArbitrateLock` waits in `KConditionVariable::WaitForAddress`, which makes the waiter a
  waiter of the owner (`k_condition_variable.cpp:184`); `KThread::AddWaiter` (`k_thread.cpp:1075`)
  inherits when the waiter is better, and `RestorePriority` (`k_thread.cpp:1023-1072`) takes the
  best waiter's priority and walks on to the owner of whatever lock the owner waits on
  (`thread = lock_owner`, 1071): the chain. Handing the mutex over removes the waiter
  (`RemoveWaiterByKey`, 1094) and restores the priority again.
- Q1: `svcGetThreadPriority` answers `GetPriority()`, the priority the thread runs at
  (`svc/svc_thread.cpp:177`): A.
- R2: a scheduler update that leaves another core needing a new thread interrupts it
  (`RescheduleCores`, `k_scheduler.cpp:886-892`), and `PhysicalCore::Interrupt` signals its CPU to
  stop (`physical_core.cpp:233-254`), loop or not.
- R3 and Q3: on every update, each idle core takes the first thread of its suggested queue that is
  not running, and failing that the running thread of a core that has another ready
  (`k_scheduler.cpp:249-311`): a thread behind the spinner moves (R3), and so does a running thread
  with a thread behind it (Q3 B).
- The started thread: `svcStartThread` makes it runnable under the scheduler's lock (`KThread::Run`,
  `k_thread.cpp:1154`), which as it is let go of switches the calling core to its best thread
  (`KScheduler::EnableScheduling`, `k_scheduler.cpp:61-79`), so a better one runs before the caller is
  back.
- Q2: `svcSleepThread` with 0, -1 and -2 yields without migration, with migration and to any
  thread (`svc/svc_thread.cpp:133-138`); the yield with migration puts the thread at the back of
  its queue and pulls a suggested thread from another core onto its own
  (`k_scheduler.cpp:716-802`); it never moves the thread itself, so alone it stays: B.

## The judge, pinned

The `reference` suite holds `source/schedref.c` on traces made to order, nine cases in both
builds: what each case leaves on a machine with the rules and on one without each of them (the
owner never waking, the waiter never getting the core, a chain one level deep, the sleeper never
back, the thread of 46 waiting behind the spinner, `svcSleepThread(0)` moving the thread or giving
its core to the thread of 50, `svcStartThread` returning before the thread it started ran), Q1 to
Q3 from the cores and priorities read, a case that could not set up, and the note. Mutations of the
order test, the owner's drop back, the yield checks, the start check, the migrated core and the Q3
answer each fail it.

## svc

<!-- counts: suite svc -->
**22 cases**: 21 with a judge (exact 21; expected from another reference 21), 1 without one.
<!-- /counts -->

After sched, in the same family and under the same word. The kernel's answers to
the supervisor calls a game makes around its handles, its events and its memory, where the console's
kernel decides each result and an emulator's kernel can return another. Every case compares the
result code, and where there is one the index or the memory state, with the console kernel's answer,
which Atmosphere's mesosphere follows result for result and libnx's notes give: exact. A line names
the code it got and the one it wanted (`TimedOut (0xea01)`), by `source/svcref.c`, pinned by the
reference suite. The first case makes two events, each a writable and a readable end, and a third
whose readable end it closes (none tier); if it fails, the rest do not run.

| case | the call | expected |
|---|---|---|
| no handles, 5 ms | `svcWaitSynchronization(&i, NULL, 0, 5 ms)` | TimedOut, after 4.5 ms or more |
| no handles, 0 | the same with a timeout of 0 | TimedOut |
| 65 handles | 65 copies of a readable event's handle | OutOfRange (the most is 64) |
| a closed handle | a readable event and a handle closed before | InvalidHandle, the whole wait |
| the writable end | a readable event and another's writable end | InvalidHandle: no object to wait on |
| the thread's pseudo-handle | a readable event and 0xffff8000 | InvalidHandle: a wait resolves no pseudo-handle |
| two signaled | both events signaled | index 0, the lowest |
| the second signaled | only the second | index 1 |
| a pending cancel, 0 | `svcCancelSynchronization` of the thread's own handle, then a wait with a timeout of 0 | TimedOut, the cancel left pending |
| the cancel used | a wait of 1 s, then one of 1 ms | Cancelled at once (under 0.5 s), then TimedOut |
| `svcResetSignal` | of a signaled readable end, then a wait, then again | success, TimedOut, then InvalidState |
| `svcClearEvent` | of a signaled event's writable end, then a wait | success, then TimedOut |
| `svcSignalEvent` of the readable end | | InvalidHandle |
| a handle closed twice | `svcCloseHandle` of a readable end, twice | success, then InvalidHandle |
| the process's pseudo-handle | `svcCloseHandle(0xffff8001)` | InvalidHandle |
| the heap | `svcQueryMemory` at the heap region's start | heap (5), read and write, no attribute |
| the code | at this suite's own function | read and execute |
| the read-only data | at a constant string | read only |
| the heap's step | `svcSetHeapSize` to the heap plus a page | InvalidSize: the heap goes in steps of 2 MiB |
| `svcMapMemory` | two heap pages onto a place `virtmemFindStack` gives | the source heap with no permission and locked (libnx's borrowed), the view stack memory (0xb) to read and write, reading the source's words |
| what the view wrote | every word written through the view, then `svcUnmapMemory` | every word in the source, which reads and writes again with no attribute |
| `svcWaitForAddress` misaligned | `&word + 2`, `WaitIfLessThan`, 0, 0 | InvalidAddress |
| `svcWaitForAddress` bad type | `&word`, type 7, 0, 0 | InvalidEnumValue |
| `svcWaitForAddress` mismatch | `word == 0`, `WaitIfEqual`, 5, -1 | InvalidState |
| `svcWaitForAddress` timeout 0 | `word == 0`, `WaitIfLessThan`, 1, 0 | TimedOut |
| `svcSignalToAddress` bad type | `&word`, type 9, 0, 1 | InvalidEnumValue |
| `svcSignalToAddress` mismatch | `word == 0`, `SignalAndIncrementIfEqual`, 7, 1 | InvalidState, `word` kept at 0 |
| `svcSignalToAddress` increment | `word == 7`, `SignalAndIncrementIfEqual`, 7, 1 | success, `word` incremented to 8 |
| `svcConnectToNamedPort` long name | `"twelve-chars"` (12 non-NUL bytes) | OutOfRange |
| `svcConnectToNamedPort` absent port | `"nosuch"` | NotFound |
| `svcSendSyncRequest` closed handle | a handle closed before | InvalidHandle |
| `svcSetThreadPriority` out of range | current thread, priority 70 | InvalidPriority |
| `svcSetThreadCoreMask` empty mask | current thread, ideal -3, mask 0 | InvalidCombination |
| `svcSetThreadCoreMask` ideal outside mask | current thread, ideal 2, mask 0x3 | InvalidCombination |
| `svcStartThread` closed handle | a handle closed before | InvalidHandle |

The code and data cases check the permission alone: the console's loader maps a homebrew program as
a module (types 8 and 9) and an emulator as the program (3), and both are right. The heap step case
asks for more than the heap has, so a kernel that took the size would grow the heap or run out of
memory rather than take pages from under the program. The source pages are never touched while they
are mapped, since the console gives them no permission.

Eden 6a9235c22d and ScarletNX fa431b5 pass all twenty two, one run each: what is left to say is the
console's own answer, which every expectation here already is in mesosphere. Their lines say `reference`, a kernel
written to the console's and independent of every emulator; the sched cases' rules, R1 to R3, are the
specification's reading and say `spec` ([Where an answer comes from](../Report.md)).

In an emulator a failure points at the supervisor call's checks (Eden's `hle/kernel/svc/`:
`svc_synchronization.cpp`, `svc_event.cpp`, `svc_memory.cpp`, `svc_query_memory.cpp`), the
handle table's lookups (`k_handle_table.h`, `GetMultipleObjects`, which resolves no pseudo-handle),
the wait's order of checks (`k_synchronization_object.cpp`: a signaled object, then a timeout of
0, then a pending cancel), and the page table's states (`k_page_table_base.cpp`, `MapMemory`).

The reference suite holds two cases on `source/svcref.c`: six kernel results against the codes
switchbrew's error page gives (module 1, the description from bit 9), and a line's name for a known
code, for success and for a code it does not know.

## ctr-svc

The 3DS's own (`3ds/ctrsvc.c`), after the clocks family, under the word `kernel`. The ARM11 kernel's
calls that tell a program about a handle, a thread and its process, and the process's data cache
calls: each case asks with a handle of the kind the call takes and with one of another kind, so a
kernel that answers every handle alike fails it. No console has run them yet: the answers are
Azahar's kernel's (`src/core/hle/kernel/svc.cpp` at c9e1e946a0, the codes from its `errors.h`), and
libctru's `svc.h` says the same of `svcGetThreadInfo`. The line names each result it got and the one
it wanted.

| case | the calls | expected |
|---|---|---|
| process id of a thread | `svcGetProcessIdOfThread` of this thread, then of an event | this process's id (`svcGetProcessId`); 0xd8e007f7 |
| thread info | `svcGetThreadInfo` type 0 of this thread, then of an event | 0xd8e007ed (no type is a program's); 0xd8e007f7 |
| handle info | `svcGetHandleInfo` 0 of this process twice across a sleep of 2 ms, then 1, 3, and handle 0 | the tick the process was created at, the same twice and no later than `svcGetSystemTick`; 1 answered; 0xd8e007ed; 0xd8e007f7 |
| data cache | flush, store and invalidate a block on this process, flush on this thread, store on an event | 0, 0, 0; 0xd8e007f7 twice |

Luma3DS answers some of these calls with more (`svcGetThreadInfo` 0x10000, a thread's TLS); a case
asks only what the stock kernel answers, so a console with Luma gives the same lines.

## gchw

The GameCube's interfaces as its SDK, libogc, drives them, on the GameCube's DOL only (`gc/gchw/`). The answers are
what libogc's sources do with each interface, and the television standards' field rates:

- the video interface's display interrupt 0 (DI0, `video.c` sets it at the frame's middle line and DI1 at its
  first, one retrace a field): with interrupts off, its status comes once a frame, two fields apart on an interlaced
  screen (1351350 ticks of the 40.5 MHz time base on NTSC, 60000 / 1001 fields a second by ITU-R BT.601), within a
  hundredth of a frame; the processor interface's cause register shows it as its bit 8 (`tuxedo/interrupt.c`) and
  clears it once DI0's status is written clear (tier bound; a non-interlaced screen is skipped, no standard giving
  its rate);
- the SRAM, read from the expansion interface's IPL device as `system.c` reads it: its checksum the sum of its
  halfwords 6 to 9 and its inverse checksum the sum of their complements (`__buildchecksum`);
- a standard controller in port 1 answering the type command with 09 00 (`si.h`'s `SI_GC_CONTROLLER`), asked again
  while libogc answers busy; skipped with no controller there;
- 64 bytes taken to ARAM by its DMA and brought back by it, the same bytes (`aram.c`'s `AR_Init` and `AR_StartDMA`).

The suite's lines say `spec`. No console has run them yet ([On the GameCube](../GameCube.md#no-console-has-run-it-yet)).

## ps1bios

The PS1 BIOS's Kanji font, which Japanese programs draw their text from (the SDK's `Krom2Tim` reads it through
B(51h) Krom2RawAdd), asked on the PS1's EXE only (`ps1/ps1bios/`). psx-spx's "BIOS Character Sets" places its 16x15
charsets in the ROM, 1Eh bytes a glyph: charset 2, the Shift-JIS codes 8140h to 84BEh, from BFC66000h; charset 3,
889Fh to 9872h, from BFC69D68h; then charset 4, the 8x15 ASCII, from BFC7F8DEh. Krom2RawAdd gives a code's glyph
address, -1 for an error; B(53h) Krom2Offset its glyph's index in its charset. Each case asks once and compares one
answer, so the suite has no judge; a glyph is read only when its address is in the ROM's charsets.

| case | asks | passes when |
|---|---|---|
| charset 2's first code | Krom2RawAdd(8140h) | BFC66000h |
| charset 3's first code | Krom2RawAdd(889Fh) | BFC69D68h |
| charset 3's last code | Krom2RawAdd(9872h) | the glyph ends at BFC7F8DEh, where charset 4 starts: BFC7F8C0h |
| charset 3's first glyph index | Krom2Offset(889Fh) | 0 |
| the code's low 16 bits | Krom2RawAdd(FFFF8260h), 8260h sign-extended as a program passes a `short` | 8260h's address, not -1 |
| a code of no charset | Krom2RawAdd(0041h) | -1 |
| the ideographic space | the glyph of 8140h | no pixel set |
| the full-width Latin A | the glyph of 8260h | a pixel set |
| two letters | the glyphs of 8260h and 8261h | different bytes |

The suite's lines say `spec`: the addresses are psx-spx's, and the glyphs' cases ask only what any font's glyphs
are (a space blank, a letter drawn, two letters apart), so the console's own font and an emulator's stand-in both
pass. That the last glyph of charset 3 ends where charset 4 starts follows from the two addresses psx-spx gives;
charset 3 then holds 2965 glyphs, the JIS X 0208 level 1 kanji. A machine whose BIOS has no font answers -1 for
every code and fails all but the case of no charset; one with a ROM of zeros fails the letters.

## lv2

<!-- counts: suite lv2 -->
**4 cases**: 4 with a judge (exact 4; expected from the console 4), 0 without one.
<!-- /counts -->

The PS3's own ([On the PS3](../PS3.md#its-cores)): lv2's synchronisation objects between the PPU's two hardware
threads, through lv2's calls, each case two threads at once and each wait with a time limit. A mutex keeps both
threads' increments of a counter whole, and a try while the other thread holds it says busy (0x8001000a); a
condition variable hands each of a producer's items to its consumer, in order, through a one-item slot; a semaphore
counts the other thread's posts, a wait takes one, and a try at nought is busy; an event queue brings each of the
other thread's events, its three words whole, in the order they were sent (a send to a full queue is tried again).
Every case is exact; a refused call is named with its code. The word deterministic skips them as asked.

## prx

<!-- counts: suite prx -->
**4 cases**: 4 with a judge (exact 4; expected from the specification 4), 0 without one.
<!-- /counts -->

The PS3's own ([On the PS3](../PS3.md#what-it-runs)): a library of the firmware's, loaded as a game loads it. Its
code is the console's `/dev_flash/sys/external/libresc.sprx`, the resolution converter (cellResc); an emulator that
runs the firmware's libraries answers with that same code, one that has its own library with its own. cellSysmodule
loads it and says it is loaded (`sysModuleIsLoaded` 0); it gives the buffer mode of each output resolution, 8, 4, 1
and 2 for 1080, 720, 480 and 576; it refuses resolutions 0 and 6, which name no output
(`CELL_RESC_ERROR_BAD_ARGUMENT`, 0x80210304); cellSysmodule unloads it and says it is gone
(`CELL_SYSMODULE_ERROR_UNLOADED`, 0x80012003). The answers are the SDK's; no console has run the suite yet, so it
says spec. A case after the first is skipped (depends) when the library did not load. Every case is exact.
