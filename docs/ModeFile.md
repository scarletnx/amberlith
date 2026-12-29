# The mode file

`sdmc:/amberlith/mode`: words in any order and any case, anything that is not a letter between them.

| word | what it does |
|---|---|
| no file, or no `quick` in it | detailed |
| `quick` | the automatic run: every suite, the report, exit |
| `detailed` | detailed even beside `quick`, the same as holding X |
| `images` | a picture for every drawing case, passing ones too, on either mode |
| `notime` | no timing passes: each drawing suite runs once, and no line carries a time; see [Time per case](TimePerCase.md) |
| `stress` | the heavy variants too: the stream suite's 256 MiB list. An emulator that runs out of memory on one loses the rest of the run |
| `fatal` | nothing: every case runs, and one that ends the program is skipped on the next launch ([When the program ends in the middle](Crashes.md)). Still read, so a file that has it keeps working, and the mode line says, once a run, `the mode word fatal changes nothing now: every case runs, and one that ends the program is skipped on the next launch` |
| `hang` | the cases the hang table names, which never return on a machine that gets them wrong: the bsd receive-timeout case. `retry` does not run them, and the start screen has no row for it |
| `unban` | the cases the ban list bans on this run's machine run anyway, to see whether they still end it; the start screen has no row for it ([The ban list](Crashes.md#the-ban-list)) |
| `retry` | the cases on the crash list run again; one that runs to its end leaves the list (see [When the program ends in the middle](Crashes.md)). A case the hang table names stays skipped until `hang` asks too |
| `nojournal` | no journal between cases, so a crash costs the rest of the run; for measuring what the journal costs |
| `deterministic` | one thread of one core, for a run that must repeat exactly: the work a case spreads over its machine's cores is done on the run's own thread, part after part, and a case whose question is a second thread or another processor is skipped as `asked`. Never the default: without it every case runs on every core its frontend names, held to the answer one thread gives ([The cores](Frontends.md#the-cores)). The mode line says `deterministic: every case on one thread of one core, and a case that asks a second thread or another processor skipped as asked`; on a build that names no cores a note adds `deterministic: this build spreads no case's work over its machine's cores yet, so the word changes nothing a case does here`. The start screen has no row for it |
| `noprogress` | no running screen while the suites run; for a machine whose window misbehaves while the suites draw |
| `nowindow` | the mod opens no window of its own in the game's process: no screens, and the nvn suite's window cases are skipped as unavailable; the game keeps its screen. Every other build has its window whatever it says ([The probe as a mod of a game](Mod.md#the-start)) |
| `browse` | the browser instead of the start screen, on its suites tab: a person runs a family, a suite, a case or a demo at a time, each in a report of its own ([The browser](UI.md)). Only in a detailed run: beside `quick` the mode line says `browse refused: the run is quick, a script's, and the browser opens only in a detailed one`. Nothing pressed on its first screen for a minute, counted down on its foot, the program leaves and says so |
| `hooks` | the console's services a machine may answer in a game's own code, nn::fs, nn::time, nn::pl, nn::ngc, nn::nsd, nn::pctl, nn::audio and nn::codec, asked through the SDK's functions the program exports, and not by IPC: the program opens neither fsp-srv nor time:u, its card is nn::fs's, and the audio, service and game families open no audio service but through those functions. For a recompiler that runs a game's SDK functions itself and serves none of those services; read at the program's start, with no row on the start screen; see [The hooks mode](Hooks.md) |
| `all` | every family the build has but pad, which waits for a person, nvn, demo, music and pace: one word for a run that needs nobody. `pad`, `nvn`, `demo`, `music` or `pace` beside it adds that family; the mode line lists the families that run |
| `costonly` | the cost probes alone: no selfcheck, support or reference, and nothing else of a family. A family's name beside it leaves that family's probes: on the PS3 `quick costonly graphics` is [rsxfifo](families/Graphics.md#rsxfifo) alone |
| `costboth` | the cost probes first, then the rest of the run |
| `cpu` | the processor family. It runs in every mode, so naming it alone leaves the graphics, fs and net families out: a few seconds, nothing drawn |
| `graphics` | the graphics family: the drawing suites, clear to copy, and tex8k; selfcheck, support, reference and cpu always run, whatever family is named |
| `nvn` | the nvn family: the clear suite's question asked through the program's NVN, a layer on deko3d that a runtime running a game's NVN itself (ScarletNX) takes as a game's driver; only when named, with no row on the start screen; its window case runs only in a quick run from the mode file, since a run begun on the start screen keeps the program's screen up to its end, `noprogress` or not, and the start screen says so; see [nvn](families/Nvn.md) |
| `fs` | the fs family: reads from the memory card, timed and checked; it writes a 64 MiB file and 256 small ones under `sdmc:/amberlith/fs` the first time |
| `audio` | the audio family: the renderer's resampler, circular buffer sink and limiter, recorded through its own effect and sink; only when named, since it makes sound (most at a gain of nought) |
| `listen` | the listening sequence before the audio family's cases, and the audio family with it: about 40 seconds of sound meant to be heard; see [The audio family](families/Audio.md) |
| `pad` | the pad family: a person presses each button the screen names, the sticks and a vibration, then taps targets on the touch screen; only when named; see [pad](families/Pad.md) and [touch](families/Touch.md) |
| `kernel` | the kernel family: the scheduler's priority inheritance, preemption and migration, and the kernel's answers to waits, events, handles and memory calls; only when named, with no row on the start screen; see [kernel](families/Kernel.md) |
| `pace` | the pace family: how fast the machine goes, the processor's loops on each core, sixteen kinds of its code, memory, a thread woken and a mutex passed, the counter and sleeps, the card and the graphics unit, each timed several times over and none judged yet; only when named, and `all` leaves it out, since its numbers want a machine doing nothing else and it takes about two minutes; with `notime` every case of it is a skip that was asked for; no row on the start screen; see [pace](families/Pace.md) |
| `display` | the display family: the buffer history of a layer of its own (transaction 17); only when named, with no row on the start screen; see [display](families/Display.md) |
| `video` | the video family: the video image compositor, a job per case, and the decoder on VP9 jobs from libvpx's test vectors, a job per frame; only when named, with no row on the start screen; see [video](families/Video.md) and [nvdec](families/Nvdec.md) |
| `service` | the service family: commands a game sends to the system's services, each answer held to reden's; only when named, with no row on the start screen; see [service](families/Service.md) |
| `net` | the net family: nifm, dns, bsd, ssl, acc and friend, against what `sdmc:/amberlith/net` names |
| `libc` | the libc family: the C library and what it asks of the system, the same cases on every frontend; on the console only when named, on Android in every run that names no family; see [libc](families/Libc.md) |
| `clocks` | the clocks family: every time source the frontend lists for its machine against its documented rate, the display's vertical blank and the machine's first counter, its resolution, nanosleep's sleeps and the date's seconds; on the console only when named, with no row on the start screen; see [clocks](families/Clocks.md) |
| `jni` | Android's jni family: native code and the Java runtime calling each other; see [On Android](Android.md) |
| `framework` | Android's framework family: the framework's Java API and its resources; see [On Android](Android.md) |
| `music` | the music family: the demos' tracks rendered and held to the host's samples, then played through the audio renderer, silent, and held to them again; only when named, and `all` leaves it out, since outside it and the interactive mode the music makes nothing; no row on the start screen; see [music](families/Music.md) |
| `game` | the game family: one scene that draws, plays a silent tone, reads the card, calls services and computes on four threads over three cores, as a game does, and presents and times every frame; only when named, with no row on the start screen; it writes the fs family's files the first time; see [game](families/Game.md) |
| `demo` | the demo family: graphics workloads a game runs, drawn frame after frame for a person to watch, chosen frames judged against the processor's answer and every frame presented and timed; the Mandelbrot and Julia zooms, `frames=<n>` frames each; only when named, and `all` leaves it out; with no row on the start screen; a run that does not name it makes nothing of it; see [demo](families/Demo.md) |
| `frames=<n>` | the frames the game scene, its levels and each demo run, a whole number from 1 to 36000; 600 without it. Anything else is refused in the mode line with the number in effect: `frames=abc is not a whole number from 1 to 36000: it keeps 600`; without `game` or `demo` the mode line says those families are left out |
| `level=<n>` | a level of the game family's [levels](families/Game.md#the-levels), 0 to 5, one word a level: `level=0 level=2` runs those two, lowest first, and none runs without one. Anything else is refused in the mode line with the levels in effect: `level=7 is not a level from 0 to 5: the run has no level`; without `game` the mode line says the family is left out |
| `crowd=<n>` | the [game level](families/Game.md#the-levels)'s crowd, rows of eight from the near end: 0 to 384, 384 without it (391 models, 3,525 draws a frame). The image follows, and the judge with it. Anything else is refused in the mode line with the crowd in effect: `crowd=500 is not a crowd from 0 to 384: the game level has 384` |
| `parts=<n>` | the draws a model of the game level takes, its nine parts in that many runs of whole parts: 1 to 9, 9 without it. Refused: `parts=12 is not a count of draws from 1 to 9: a model is drawn in 9` |
| `submits=<n>` | the lists the game level's frame hands to the queue with no wait between them, its model draws split evenly among them, the last the frame's own: 1 to 64, 1 without it (level 3 takes 41). Refused: `submits=65 is not a count of lists from 1 to 64: the frame goes in 1` |
| `ring=<n>` | in how many frames a model's uniform buffer, and the view, come back to the same address: 1 to 4, 1 without it, one address for the run, rewritten once the graphics unit is done with the frame before; more is a ring of that many places, each frame at the next, and the main thread no longer waits. Refused: `ring=5 is not a count of places from 1 to 4: the uniform buffers keep 1 address` |
| `binds=every` or `binds=changed` | every (without it): each of the game level's draws binds its vertices, its uniform buffer and its drawing's texture again; changed: only what differs from the draw before. Refused: `binds=some is not every or changed: the run has every` |
| `materials=<n>` | the fragment programs the game level's draws take turns with, each giving the same light: 1 to 4, 4 without it. Refused: `materials=5 is not a count of programs from 1 to 4: the parts take turns with 4` |
| `order=material` or `order=model` | material (without it): the game level's draws material by material, each program bound once; model: model by model, a program change at almost every draw, as level 3 orders them. Refused: `order=random is not material or model: the run has material` |
| `textures=on` or `textures=off` | on (without it): each draw of a model binds its drawing's texture and its program reads a texel of it; off: no texture, the same image. Refused: `textures=x is not on or off: the run has on` |
| `machine=<name>[@<version>]` | the machine the run is on, one of `console`, `eden`, `ryujinx`, `scarletnx`, `scarletnx-android` and `android`, and its version when the runner knows it (1 to 32 letters, digits, dots, dashes and underscores): the ban list's lines for it hold. The runners write it ([The ban list](Crashes.md#the-ban-list)); without it no line holds. A name the list does not know, or a version that cannot be one, is refused in the mode line with the machine in effect: `machine=yuzu names no machine the ban list knows (console eden ryujinx scarletnx scarletnx-android android): the run has no machine, and no ban holds` |
| `vram=<MiB>` | the graphics memory the machine's card has of its own, in MiB, a whole number from 1 to 1048576: with less than 4096 the tex8k suite's textures are not tried, each device's case a `skip` with the reason `unavailable` and both numbers ([tex8k](families/Graphics.md#tex8k)). `make run` writes it from the host ([Under an emulator](Emulator.md)); without it, as on the console, they are tried. Anything else is refused in the mode line with the number in effect: `vram=8G is not a whole number of MiB from 1 to 1048576: the run has no vram, and tex8k's textures are tried` |
| `label=<name>` | the run's folder gets `_<name>` after the build's hash, to keep apart runs of one build under two emulators; see [the report](Report.md#where-a-run-leaves-its-report) |
| `baseline=<name>` | once the suites end, this run's times go into `sdmc:/amberlith/baseline/<name>.jsonl` as a new sample; the name takes the label's rules; see [Baselines](Baseline.md) |
| `skip=<suite>` | the suite's cases are skipped as `asked`, whatever `hang`, `unban` or `retry` ask: a suite that harms this machine left out of every run ([Leaving a suite out](Crashes.md#leaving-a-suite-out)). The name its lines carry, 1 to 16 letters, digits and dashes, in any case; up to four, one word each. Anything else, a fifth, or a suite of the judge's (selfcheck, support, reference), which every run runs, is refused in the mode line with the suites in effect: `skip=te_x is not a suite name, 1 to 16 letters, digits and dashes, the first a letter: the run leaves out tex8k`, `skip=reference is the judge's, which every run runs: the run leaves out none` |
| `compare=<name>` | once the suites end, this run's times are held to that file's samples: a line for each case held to them, `same`, `slower` or `faster`, and one that sums them up, no verdict changed; see [Baselines](Baseline.md) |

The judge and the cpu suite always run. With no family named, every family runs but audio, pad, kernel, pace, display,
service, video, game, demo, nvn, libc, clocks and music; on Android every family it has ([Frontends](Frontends.md)). Naming a
family runs that family alone, so `quick audio kernel` runs no graphics; `all` is every family but pad, nvn, demo,
music and pace. A family this
build lacks is listed in the mode line and skipped. Any other word is quoted and counted in the mode line and has no
effect: a typo costs a line, never the run.

The start screen chooses the same words for a person, and its L and R open the browser ([The browser](UI.md)); the file is for a script or a choice that should stay. Under
`make run` it is the `MODE` variable; in Eden's Android build, `files/sdmc/amberlith/mode` in the app's data folder;
for Amberlith's own APK, `files/amberlith/mode` in its external files ([Android](Android.md)). For example:

| the file holds | what runs |
|---|---|
| `quick net` | the judge, cpu and the six net suites, then exit: `make run MODE="quick net"` |
| `quick audio` | the judge, cpu and the audio suite, nearly silent, then exit |
| `listen` | every family but video, the listening sequence just before the audio suite, then the result screens |
| `quick listen audio` | the judge, cpu, the listening sequence and the audio suite, then exit |
| `quick fs` | the judge, cpu and the fs suite, then exit |
| `quick video` | the judge, cpu, the vic suite and the nvdec suite, then exit: what a console run of the video family wants |
| `quick pad` | the judge, cpu and the pad suite with a person in front of it, then exit |
| `quick all` | the judge, cpu and every family that needs nobody: all but pad, nvn, demo, music and pace, then exit |
| `quick all skip=tex8k` | the same, the tex8k suite's cases each a skip asked for: a handheld's run |
| `quick nvn` | the judge, cpu and the nvn suite, its window case too, then exit |
| `quick kernel display` | the judge, cpu, the sched and svc suites and the binder suite, then exit |
| `quick pace` | the judge, cpu and the pace family's seven suites, about two minutes, then exit |
| `quick pace baseline=console` | the same, the run's times added as a sample to the console's baseline: on a console, three times or more |
| `quick service` | the judge, cpu and the service family's suites, then exit |
| `quick hooks fs service` | the judge, cpu, the fs suite and the service family, the card, the clocks, the fonts, ngc, nsd, pctl, the audio services and the Opus decoder asked through the SDK's functions, then exit: a recompiler that answers them in a game's code |
| `quick baseline=console` | the judge, cpu and the families a file naming none runs, then the run's times added as a sample to the console's baseline: on a console, a few times |
| `quick compare=console` | the same run, held to the console's baseline: on an emulator, with the console's file copied to its card |
| `quick game` | the judge, cpu and the game scene's 600 frames, then exit |
| `quick game frames=120` | the same scene for 120 frames, two seconds at 60 a second |
| `quick game level=1` | the scene, then the lit model's level for 600 frames |
| `quick game level=0 level=2 skip=game images` | those two levels alone, each judged frame leaving its pictures |
| `quick demo` | the judge, cpu and the demo family's two zooms, 600 frames each, presented and timed, then exit |
| `quick music` | the judge, cpu and the music family's twelve cases, then exit: about eighteen seconds, five of them silent sound through the renderer |
| `quick skip=tex8k` | the families a file naming none runs, the tex8k suite's cases each a skip asked for |
| `browse` | the browser, on its suites tab, and nothing until a person picks; a minute of nothing leaves |

The first 4096 bytes are read, and a longer file says so in the mode line; a word, or a `label=`, `baseline=`,
`compare=` or `skip=` value, the limit cuts in two is dropped. A folder named `mode` reads as no file, and the mode line says so.
The mode line is a note of at most 767 bytes; a longer one ends `...; the mode line is cut here, its whole is N
bytes`.

```json
{"type":"note","text":"mode: quick, from the mode file; pictures of failures only; families graphics; 2 unknown words ignored: grpahics fast"}
```
