# The clocks family

## Index

* [What it asks](#what-it-asks)
* [How a machine lists its sources](#how-a-machine-lists-its-sources)
* [The cases](#the-cases)
* [The bounds and the waits](#the-bounds-and-the-waits)
* [Unreferenced](#unreferenced)
* [The machines' sources](#the-machines-sources)
* [What the machines answered](#what-the-machines-answered)

Every time source of a machine, measured on the machine instead of checked by hand in each emulator: each counter
against the rate its documentation gives, against the display's vertical blank and against the machine's first
counter; its resolution; a sleep; the date. Timer defects turn up late, once a game misbehaves: a rate set in the
wrong place, the wrong frequency reported, two clocks that disagree, a clock that moves a frame at a time. The same
cases run on every frontend, over the list of sources that frontend gives for its machine (`source/tests/t_clocks.c`,
the judge `source/clocksref.c`). The word `clocks` runs it ([The mode file](../ModeFile.md)); `all` includes it; on
the console only when named; the host build runs it every time.

<!-- counts: family clocks -->
| Suite | Cases | With a judge | Console | Driver | Reference | Emulator | Spec | Without one | Not yet known |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| clocks | 58 | 48 | 0 | 0 | 0 | 0 | 48 | 1 | 9 |
| **All** | **58** | **48** | **0** | **0** | **0** | **0** | **48** | **1** | **9** |
<!-- /counts -->

## What it asks

One suite, **clocks**. Its case names carry each source's name, so a machine's cases are its own: the catalogue has
the host's from the host build's run and each machine's from that machine's report.

## How a machine lists its sources

`PlatformClocksOf` (`source/platform.h`) hands the family the machine's sources and its display's vertical blank. A
source is a counter, read in counts that come at a rate, or a date, in whole seconds. Each has:

- its name, the register or the call (`CNTPCT_EL0`, `clock_gettime(CLOCK_MONOTONIC)`), which the case names say;
- its width: 64 bits, or fewer for a counter that wraps, which the family reads often enough to see every wrap;
- its documented rate in counts a second, as a fraction, and where that is documented;
- its documented step, the counts it moves by, and where that is documented;
- how to read it, which says when the machine has no such clock (its cases skip as `unavailable`) or refuses the read
  (they fail, with what the machine answered);
- the call that reports its rate, where the machine has one (`CNTFRQ_EL0`).

Where a value is documented means a manual, an SDK's header or source, or a public hardware reference, never an
emulator's code. The first source is the one every other, the sleeps, the date and the vertical blank are timed
with: a counter whose rate is documented. The C library's clocks are listed like any other, with what that library
documents of them: `source/clocks.c` reads `clock_gettime(CLOCK_MONOTONIC)`, `clock_gettime(CLOCK_REALTIME)` and
`time()` for a frontend's list.

The vertical blank has its name, its documented rate and where that is documented, a call that brings it up and
takes it down, and one that says how many have come since. The family asks the count in a loop that reads the sources
in between, so a machine that can only look whether one came (an event, a status bit) looks each time.

## The cases

In the order they run, for a machine with counters A (the first) and B, and a date D:

| case | for | passes when | tier |
|---|---|---|---|
| A never goes back over 20000 reads | each counter | no read is lower than the one before, or, for a counter narrower than 64 bits, more than half its range ahead | exact |
| A moves 1 at a time | each counter | its resolution is its documented step: where two reads came within one count, the smallest step past nought; where every read took longer than a count, the greatest common divisor of the steps | exact |
| every time source is read together over a stretch of two seconds | once | every counter was read side by side from one vertical blank's edge to the 120th after it (two seconds of A without a display); the line carries what each counted | none |
| the vertical blank comes N times a second, timed by A | the display | the blank's length, fitted by least squares over every edge of the stretch in A's counts, is the documented rate's within 500 parts in a million | level |
| A counts N a second against the vertical blank | each counter | its counts over the stretch, over the stretch's length in blanks (A's counts over the fitted length), at the blanks' documented rate, is its documented rate within 500 parts in a million and a step's share of its count | level |
| CNTFRQ_EL0 reports A's rate | each counter with such a call | the reported rate is the documented one exactly; the line also gives the counted one | exact |
| B agrees with A over the stretch | each counter after the first | B's seconds over the stretch, at its documented rate, are A's within 500 parts in a million and both steps' shares | level |
| nanosleep of 1, 5 and 20 ms never ends early and ends within 2 ms of it, timed by A | once each | of five tries timed by A, none ended early by more than one step of A, and the middle one ended at most 2 ms late | level |
| D moves one second at a time, as A's seconds go | each date | watched from one change of the date to two more, each change was one second forward, and the two seconds took two of A's within 1% | level |

Every line carries its values, a pass too: what was counted, over what, and where the documented value comes from,
so two runs of one machine compare line by line, and a deterministic machine's two runs give the same lines.

The cases judged over the stretch depend on it: a stretch that did not run skips them as `depends`, with why. A
machine that lists a vertical blank and whose blank does not open or does not come fails the blank's case, with
why; the stretch then runs over two seconds of A (four, when the blanks stopped after the first), the counters'
rates against the blank skip as `depends` and the rest are judged over it.

## The bounds and the waits

- **500 parts in a million** for a rate and for two sources, and for a source that moves in coarse steps the share
  one step is of its count as well, since a read can fall anywhere within a step: a clock in milliseconds over two
  seconds is held to 1000. A console's crystals are each within about a hundred of their rates, and the blank's length
  is fitted over every edge, so a late edge moves it by a fraction of what it moves the stretch end to end. A source at
  the wrong rate is off by far more: a time base at 80 MHz for 79.8 is 2506 parts fast, a blank at 60 a second for
  59.94 is 1000. The step is the larger of the documented one and the one its reads showed.
- **1%** for the date against the first source: the date is read in whole seconds, through a call that may take a
  millisecond.
- **2 ms** for how late the middle of five sleeps may end: a kernel wakes a sleeping thread on its timer's interrupt;
  this is the case's own bound, which a machine that sleeps a frame too long fails. Early by more than one step of
  the first source is early by any measure.
- **Every wait has a limit**, counted in the first source's time, and a first source that has not moved in 1000000
  reads ends any wait: the first vertical blank, 1 s; the 120 blanks, 4 s, after which the stretch is judged over the
  blanks that came; a change of the date, 1.5 s each. The stretch's line says how many blanks it waited for its first
  and how many it counted.

## Unreferenced

A source whose rate or step no document gives yet, and a vertical blank whose rate none gives, are still measured:
their cases are skipped as `unreferenced` ([The report](../Report.md)), with every value in the detail, and never
pass. A console's run of the case gives the reference.

## The machines' sources

| machine | source | kind | rate | step | from |
|---|---|---|---|---|---|
| host | `clock_gettime(CLOCK_MONOTONIC)` | counter | 1000000000 | 1 | POSIX's nanoseconds; Linux's `clock_getres`, 1 ns with high-resolution timers (time(7)) |
| host | `clock_gettime(CLOCK_REALTIME)` | counter | 1000000000 | 1 | the same |
| host | `time()` | date | 1 | 1 | POSIX |
| console | `CNTPCT_EL0`, first | counter | 19200000 | 1 | libnx's `armTicksToNs`, 625/12 ns a tick (`switch/arm/counter.h`); `CNTFRQ_EL0` reports it |
| console | `svcGetSystemTick` | counter | 19200000 | 1 | the same tick (`switch/kernel/svc.h`) |
| console | `clock_gettime(CLOCK_MONOTONIC)` | counter | 1000000000 | 52 | libnx's clock_gettime, the tick since the start cut to 52 ns, its `nsec_clockres` (`nx/source/runtime/newlib.c`) |
| console | `clock_gettime(CLOCK_REALTIME)` | counter | 1000000000 | 52 | the same, from the date at the start |
| console | `nn::time::StandardUserSystemClock::GetCurrentTime` | date | 1 | 1 | nn::time's PosixTime; through the SDK's function, which a machine that answers nn::time in a game's code answers, and the IPC mode's own code asks of time:u |
| console | `nn::time::StandardSteadyClock::GetCurrentTimePoint` | date | 1 | 1 | the steady clock's time point, in seconds (`switch/services/time.h`) |
| console | `time()` | date | 1 | 1 | POSIX |
| console | vi's vsync event, the beat | | no reference | | no public document read gives the panel's or the dock's refresh to its digits: its blanks' rate and the counters' rates against them are unreferenced until a console's run |

| DS | calico's `tickGetCount`, first | counter | 33513982 / 64 | 1 | calico's `TICK_FREQ`, a 64th of `SYSTEM_CLOCK` (`calico/system/tick.h`); started by the family with `tickInit` |
| DS | timers 0 and 1 chained at the bus clock | counter, 32 bits | 33513982 | 1 | calico's `SYSTEM_CLOCK`, GBATEK's DS timers; timers 2 and 3 are calico's tick's |
| DS | `clock_gettime(CLOCK_MONOTONIC)` | | | | devkitARM's newlib answers ENOSYS: unavailable |
| DS | `time()` | date | 1 | 1 | POSIX, over the ARM7's clock |
| DS | DISPSTAT's V-Blank flag, the beat | | 33513982 / (6 x 355 x 263), 59.8261 | | GBATEK: 263 lines of 355 dots, a dot 6 cycles |
| 3DS | `svcGetSystemTick`, first | counter | 268111856 | no reference | the ARM11's clock, which libctru's `CPU_TICKS_PER_MSEC` divides the tick by (`SYSCLOCK_ARM11`, `3ds/os.h`) |
| 3DS | `osGetTime` | counter | 1000 | 1 | milliseconds since 1900 (`3ds/os.h`) |
| 3DS | `clock_gettime`, `time()` | | 1000000000; 1 | no reference; 1 | POSIX |
| 3DS | GSP's VBlank0 event, the beat | | no reference | | counted by `gspSetEventCallback`; no document read here gives the top screen's refresh |
| PS4 | `clock_gettime(CLOCK_MONOTONIC)`, first | counter | 1000000000 | no reference | POSIX's nanoseconds, over libkernel's (OpenOrbis's musl) |
| PS4 | `clock_gettime(CLOCK_REALTIME)`, `time()` | | 1000000000; 1 | no reference; 1 | POSIX |
| PS4 | `sceKernelReadTsc` | counter | no reference | no reference | the Jaguar's time-stamp counter; `sceKernelGetTscFrequency` reports its rate |
| PS4 | `sceKernelGetProcessTimeCounter` | counter | no reference | no reference | `sceKernelGetProcessTimeCounterFrequency` reports its rate |
| PS4 | `sceKernelGetProcessTime` | counter | no reference | no reference | no public document read here gives its unit |
| PS3 | `mftb`, first | counter | 79800000 | 1 | `sys_time_get_timebase_frequency` on a console, 0x4c1a6c0 (ps3autotests, `tests/lv2/sys_time/sys_time.expected`); the Power ISA's time base, incremented periodically; `sys_time_get_timebase_frequency` reports it |
| PS3 | `sys_time_get_system_time` | counter | no reference | no reference | no public document read here gives its unit |
| PS3 | `sys_time_get_current_time` | counter | 1000000000 | no reference | its seconds and nanoseconds (PSL1GHT's `sysGetCurrentTime`) |
| PS3 | `clock_gettime(CLOCK_MONOTONIC)` | counter | 1000000000 | 1000 | `ps3/libc.c`, over `sys_time_get_system_time` taken as microseconds |
| PS3 | `clock_gettime(CLOCK_REALTIME)`, `time()` | | 1000000000; 1 | no reference; 1 | `ps3/libc.c`, over `sys_time_get_current_time`; POSIX |
| PS3 | `gcmGetVBlankCount`, the beat | | the video mode's: 60000 / 1001, 50, 60 or 30 | | `videoGetState`'s refresh (`sysutil/video.h`) |
| PS2 | timer 1 at a 256th of the bus clock, first | counter, kept to 64 bits | 576000 | 1 | ps2sdk's `kBUSCLKBY256`, `Tn_MODE`'s CLKS 2 (`timer.h`) |
| PS2 | timer 0 at the bus clock | counter, 16 bits | 147456000 | 1 | ps2sdk's `kBUSCLK`, CLKS 0 |
| PS2 | `GetTimerSystemTime` | counter | 147456000 | no reference | ps2sdk's `ps2_clock` is it over 256 at `kBUSCLKBY256` (`ps2sdkapi.h`) |
| PS2 | the EE core's Count | counter, 32 bits | no reference | no reference | no document read here gives the core's clock |
| PS2 | `clock_gettime`, `time()` | | 1000000000; 1 | no reference; 1 | POSIX |
| PS2 | the GS's VSINT, the beat | | 60000 / 1001 | | NTSC's fields: `init_scr` calls `SetGsCrt(1, 2, 0)`, NTSC interlaced (ps2sdk's libdebug) |
| PS1 | root counter 2 at an 8th of the CPU clock, first | counter, kept to 64 bits | 33868800 / 8 | 1 | psx-spx: the CPU clock, 33.8688 MHz, 44100 x 300h; counter 2's prescaler of 8 |
| PS1 | root counter 0 at the CPU clock | counter, 16 bits | 33868800 | 1 | the same |
| PS1 | `clock_gettime(CLOCK_MONOTONIC)`, `time()` | | | | `ps1/posix.c` answers ENOSYS: unavailable |
| PS1 | root counter 1's reset at each blank, the beat | | no reference | | psx-spx gives the frame rate as "ca." two ways (59.29 and 59.826 Hz for NTSC), and the GPU's mode is the BIOS's |
| GBA | timers 0 and 1 chained at the system clock, first | counter, 32 bits | 16777216 | 1 | GBATEK: the system clock, 2^24 Hz; a timer counts up by one a tick of its prescaler |
| GBA | timer 2 at a 64th of the system clock | counter, 16 bits | 262144 | 1 | the same |
| GBA | timer 3 at a 1024th of the system clock | counter, 16 bits | 16384 | 1 | the same |
| GBA | `clock_gettime(CLOCK_MONOTONIC)`, `time()` | | | | devkitARM's newlib answers ENOSYS: unavailable |
| GBA | DISPSTAT's V-Blank flag, the beat | | 2^24 / 280896, 59.7275 | | GBATEK: a frame is 280896 cycles |
| GameCube | the time base (`mftbu`, `mftb`), first | counter | 40500000 | 1 | libogc's `PPC_TIMER_CLOCK`, a quarter of the 162 MHz bus clock (`tuxedo/ppc/clock.h`); the Programming Environments manual's time base counts by one |
| GameCube | `clock_gettime(CLOCK_MONOTONIC)` | counter | 1000000000 | no reference | POSIX's nanoseconds, over libogc's time base |
| GameCube | `time()` | date | 1 | 1 | POSIX, over the RTC on the expansion interface's IPL device |
| GameCube | the video interface's retrace interrupt, the beat | | 60000 / 1001, or 50 on PAL | | libogc's post-retrace callback, one a field; ITU-R BT.601's NTSC and PAL field rates |

The host has no display: its counters are judged against each other and the date, not against a vertical blank. The
PS4 lists no vertical blank yet, so its counters are judged the same way until its video out's is listed. The
Vita lists none yet: VitaSDK's headers give no unit for `sceKernelGetProcessTimeWide` or `sceRtcGetCurrentTick` (the
second's rate only reported, by `sceRtcGetTickResolution`), so it has no first source with a documented rate.
Android, the Switch 2 build and the mod list none either.

On the console, the hooks mode starts without libnx's time: its `clock_gettime(CLOCK_REALTIME)` and `time()` then
count from the start, not from 1970 ([The hooks mode](../Hooks.md)). The family judges how a clock moves, not where
it stands, so they pass either way; their lines show the value.

## What the machines answered

- **ScarletNX** (main 705f4ace1f, the CI's NRO recompiled at -O0, headless, hooks mode): every case passes or is
  unreferenced. With no FPS limit (`--fps-limit=0`, which every run for a time or a verdict passes) vi's vsync event
  comes 999.99 times a second, a blank 19200.2 ticks of `CNTPCT_EL0`: ScarletNX paces its vsync at 1000 a second
  then (`VI_NO_LIMIT_VSYNC_HZ`), so a run that reads the blanks' rate gives `--fps-limit=game`, where they come
  60.0000 times a second. The counters agree within a part in a million, `CNTFRQ_EL0` reports 19200000,
  `CNTPCT_EL0` and libnx's clocks move by their steps, nanosleep ends 13 to 18 us late, and nn::time's user and
  steady clocks move a second a second.
- **xspe** (main 8aa7b1d with #35, the PS3's kit, `--no-gpu`; a build whose steps leave the judge out, for time): in
  its deterministic mode the time base counts 0.551 s while lv2's clocks, the date and the blanks count 2.000, so
  every case that sets the time base beside another fails, nanosleep ends after about a microsecond of it, and two
  runs give other values in every line the time base enters: the time base reads the host's clock there. Without the
  mode: the blanks come 60.000 times a second of lv2's time where the video mode says 59.94, lv2's clocks and the time
  base differ by 642 parts in a million, and `sys_timer_usleep` of 1 ms ends at once and of 5 and 20 ms early by
  the time base. `sys_time_get_timebase_frequency` reports 79800000 in both.
- **xspe's PS2 kit** (main 2bc781f4, the CI's ELF, `--headless --no-gpu`): two runs in its deterministic mode give
  the same lines. The GS's VSINT comes 59.9404 times a second (+6.4 parts in a million) and timers 1 and 0 count their
  rates. Three defects show: timer 0 moves 274 counts at a time or more where it counts one a cycle of the bus clock;
  the EE core's Count never moves; and ps2sdk's `GetTimerSystemTime`, the C library's clocks over it and `time()` run
  2.5% slow against the timers and the blanks.
- **xspe's PS1 kit** (main 2bc781f4, the CI's EXE, side-loaded): two deterministic runs give the same lines; root
  counters 2 and 0 agree within a part in a million. Root counter 0 moves in steps whose greatest common divisor is 2,
  the kit's two cycles an instruction, where it counts every cycle; and counter 1 is set to nought 119.63 times a
  second, twice a frame, which the family does not judge (its rate is unreferenced) and the kit or a console would
  settle.
- **Azahar 2127.0.1** (a 3DSX whose steps leave the judge out, for time): every case it judges passes; GSP's VBlank0
  comes 59.8312 times a second (unreferenced), and `osGetTime` and `CLOCK_REALTIME`, in milliseconds, agree with the
  system tick at +173.7 parts in a million, inside their step's share, which this run showed the bound needs.
- **melonDS 1.1** (the NDS, no card): every case it can ask passes: the blanks come 59.8261 times a second (+0.1 parts
  in a million), the tick and the timers count their rates within a part, nanosleep ends about 20 us late, `time()`
  moves with the tick. A first run without `tickInit` found calico's tick standing still until the first sleep.
- **mGBA 0.10.5** (the GBA ROM): every case it can ask passes: the blanks come 59.7274 times a second (-1.5 parts in a
  million), and the three timers count their rates within 10 parts; the C library's clock, nanosleep and `time()`
  answer ENOSYS, so their cases skip as `unavailable`.
- **The host** (glibc 2.43, Linux 6.18): every case passes. The two clocks move by 20 to 110 ns a read, one apart in
  their greatest common divisor; they agree to the nanosecond over two seconds; nanosleep ends about 60 us late.
