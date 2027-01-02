// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../demo.h"
#include "../music.h"
#include "../ndscaptureref.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Every suite is one function that runs its cases and reports each one. They take no arguments
/// and return nothing: a suite that cannot run says so through a failed case, so a run always
/// produces a line per case whatever happened.
void RunSelfcheck(void);

/// The two things this program does around a verdict rather than to reach one: the picture it
/// leaves beside a failing case, and the screen the detailed mode shows it on. No hardware, so
/// it runs in both builds, and every line is the none tier because nothing here is compared to
/// anything the graphics unit produced.
void RunSupport(void);

/// The detailed mode's screens: the index of the recorded cases, the navigation and the frames.
/// Part of the support suite, which runs it.
void RunSupportScreens(void);

/// The browser's catalogue, picks, walk, HUD and pause menu: part of the support suite.
void RunSupportBrowse(void);

/// The screens' loops (screens.c) on a display and a pad in memory: part of the support suite.
void RunSupportScreenLoops(void);

/// Where the host build writes the screens' frames for a person: AMBERLITH_FRAMES, or the
/// EDENPROBE_FRAMES of builds before 1.0.0, said on stderr with both names; NULL for neither.
const char *SupportFramesDirectory(void);

/// The journal, the crash list and what a launch decides from them: part of the support suite,
/// which hands it a directory of its own to write a file into and take it away again.
void RunSupportJournal(const char *scratch);

/// A baseline's limit, its file and its lines, and the mode words that name one: part of the
/// support suite, which hands it a directory to write a baseline file into and take it away.
void RunSupportBaseline(const char *scratch);

/// The time each drawing case reports and the perf line each drawing suite ends on: the sampling,
/// the arithmetic and the shape of both lines. Support cases, so it runs in both builds.
void RunSupportPerf(void);

/// The wait a device close makes for a copy delivered after the queue went idle: when a slot
/// counts as arrived, and the note a run carries when any close waited. Runs in both builds.
void RunSupportSettle(void);

/// The expected answers, checked without a graphics device: where clip space lands, which
/// pixels a triangle covers, what a blend or a texel address works out to. Runs in both builds,
/// because a reference that answered differently on the two processors would be blamed on the
/// graphics unit.
void RunReference(void);

/// The cpu suite's expected answers, pinned against numbers written by hand: part of the
/// reference suite, so both builds run it.
void RunReferenceCpu(void);

/// The raw method words the index and instance suites send, pinned against words worked out by
/// hand: part of the reference suite.
void RunReferenceRaw(void);

/// The ASTC reference decoder held to ARM's decoder block by block, and its weight table to
/// values worked out by hand: part of the reference suite.
void RunReferenceAstc(void);

/// The EAC reference decoder against values worked out by hand: part of the reference suite.
void RunReferenceEac(void);

/// The ETC2 colour reference decoder and its block builders held to Mesa's decoder block by
/// block, and to values worked out by hand: part of the reference suite.
void RunReferenceEtc2(void);

/// The bcn suite's array layout held to offsets worked out by hand from deko3d's layout rules,
/// and its solid BC4 block: part of the reference suite.
void RunReferenceBcn(void);

/// The C library, the same cases on every frontend (t_libc.c, docs/families/Libc.md): libc needs
/// nothing but the library, system threads and a clock, socket the network stack on loopback
/// (PlatformSocketsOpen). A frontend's steps run those its machine has.
void RunLibc(void);
void RunSystem(void);
void RunSocket(void);

/// The clocks family (t_clocks.c, docs/families/Clocks.md): every time source the frontend lists
/// for its machine (PlatformClocksOf), held to its documented rate and resolution, the display's
/// vertical blank, the first source and each other; nanosleep's sleeps; the dates' seconds.
void RunClocks(void);

/// Whether the cases that need a stream socket skip here: the machine refuses one and says its
/// network is off (netref.h, NetStreamsSkip, which writes the sentence into @p why). The socket
/// suite asks before its stream cases, and the net family's bsd and ssl suites before theirs.
bool SocketStreamsRefused(char *why, size_t why_size);
#ifdef __SWITCH__
/// The processor's own instructions, compared bit for bit with the reference. Console only,
/// because its cases are AArch64 instructions; no device, so it runs in every mode.
void RunCpu(void);

/// Needs a graphics device, so it exists only in the build that runs on the console. The host
/// makefile names its sources one at a time and this suite is not among them, which is the same
/// gate that keeps gpu.c out of that build.
void RunClear(void);

/// Every colour format a target can have, cleared, drawn over and read back. Right after clear,
/// which proves the one format everything else draws into.
void RunFormat(void);

/// Where geometry lands: coverage, the fill rule, the viewport and the scissor. Everything
/// below it in the order draws, so it runs first among the suites that do.
void RunRaster(void);

/// Integer arithmetic in a fragment shader, into an integer target, compared bit for bit. The
/// suite that judges a shader translator.
void RunIntmath(void);

/// The fixed function blend unit: the equations, the factors, and the rounding back to eight
/// bits.
void RunBlend(void);

/// The depth test, the depth write and the depth buffer's own contents.
void RunDepth(void);

/// The fixed function state Vulkan lacks or keeps elsewhere: the point size, the alpha test, the
/// depth bounds, the rasteriser switched off, the viewport's sign and swizzle and the face they
/// leave a triangle, and devices made with the lower left origin and with depth from minus one
/// to one.
void RunFixed(void);

/// The stencil test and its operations on Z24S8 and ZF32_X24S8, both masks and both faces, a
/// depth the fragment shader writes, and how many fragments a shader runs for when the tests
/// come after it and when they come before.
void RunStencil(void);
/// Texture sampling: the texel a coordinate names, the wrap modes, and a filter weight of
/// exactly one half.
void RunTexture(void);
/// The level of detail: explicit gradients and levels, the sampler's minimum, maximum and bias,
/// and offsets counted in the picked level's texels.
void RunLod(void);
/// Multisample coverage through coverage to color: raster samples over a one sample target, the
/// sample positions, the sample mask, alpha to coverage and alpha to one, coverage modulation,
/// and the coverage left after a depth test on a four sample target.
void RunCoverage(void);

/// The caches between draws, submits and copies: a texture rendered, rewritten by the processor
/// or by the copy engine and sampled again, a uniform buffer rewritten, two formats over one
/// memory, and a render target copied and read back. After texture, because it samples.
void RunCoherence(void);

/// Float arithmetic in a shader, judged in units in the last place. Last, because it is the only
/// suite where two correct machines are allowed to disagree.
void RunFmath(void);

/// Compute before a wait for idle, then a reader: vertices, indices, indirect arguments,
/// uniform and storage buffers, another dispatch. Each reader must see the written words.
void RunOrder(void);

/// Indexed draws whose index limit register holds the last byte of the indices, written with raw
/// methods: the last index must still be used.
void RunIndex(void);

/// Quads, quad strips, polygons, line loops, restart indices and the vertex a flat colour comes
/// from: the primitive types and restarts the 3D class draws and Vulkan does not.
void RunTopology(void);

/// Copies between images and buffers through the library's calls, as a game's driver makes them:
/// flipped, padded, between rectangles, formats and layers, and blits that convert, mirror, scale
/// and keep sRGB bytes.
void RunCopy(void);

/// Vertex attributes fetched as the 3D class fetches them: strides that are no multiple of four,
/// poison between vertices, offsets past the stride, missing components, BGRA, scaled and packed
/// formats, and a per instance divisor.
void RunVertex(void);

/// A list that waits on a word in memory until the processor or another queue writes it: held
/// until then, and going on after, with what the other queue wrote.
void RunQueue(void);

/// The 3D class's instanced vertex array draws, sent as raw methods: each draws when it arrives,
/// with the state it arrived under, as the instance it is.
void RunInstance(void);

/// The optional stages: a geometry shader that turns points into squares or into nothing, and a
/// tessellated quad patch whose level reaches the evaluation stage. Every pixel exact.
void RunGeometry(void);

/// Transform feedback through the 3D class's registers: one triangle's positions captured into a
/// buffer, and the primitives written counter.
void RunXfb(void);

/// 256 textures reached through a uniform array of handles at a dynamic index: every index must
/// sample its own texture.
void RunBindless(void);

/// ASTC blocks, one per feature of the format, sampled texel by texel against the reference
/// decoder's answer.
void RunAstc(void);

/// A picture's ASTC blocks at four footprints, linear and sRGB, every texel against the reference
/// decoder's answer, with how far a wrong one is; then two 2048x2048 textures of them, timed as
/// they are uploaded and as one is fetched all over.
void RunAstcImage(void);

/// One- and two-channel EAC blocks sampled texel by texel.
void RunEac(void);

/// ETC2 colour blocks, one per mode and punch-through rule, sampled texel by texel.
void RunEtc2(void);

/// BC4 arrays whose layers and small levels do not end on a block boundary, every texel of
/// every level and layer fetched; one block of every format; and one block of every BC7 and BC6H
/// mode, the BC6H ones signed too.
void RunBcn(void);

/// Whole BCn textures: the astcimage suite's picture in every BCn format, BC7's and BC6H's modes in
/// turn and four in sRGB, sampled texel by texel and judged against source/bcnref.c's decode,
/// the console's interpolants exact and another GPU's bound; then a 2048x2048 BC1 and BC7 upload
/// and the BC7 one sampled 256 times.
void RunBcnImage(void);

/// Depth textures the processor writes, Z16, ZF32 and Z24S8, sampled texel by texel, stencil
/// included; depth targets the graphics unit clears, read by the processor in memory; and a
/// three layer target cleared a layer at a time.
void RunZeta(void);

/// Multisampled targets as memory holds them: four samples a pixel two by two, resolved,
/// cleared, fetched and drawn conservatively.
void RunMsaa(void);

/// Compute stores into images of ten formats and into a level, a layer and a slice, a formatted
/// load, and loads and stores that keep a texel's bits.
void RunStorage(void);

/// What the sampler hands a shader: each format's channels, the min/max reduction and a
/// rectangle texture's texel coordinates.
void RunSampling(void);

/// Block linear textures of every texel size and block height, written by the processor and
/// sampled back texel for texel; and a 4 MiB one for the time an upload takes.
void RunSwizzle(void);

/// Buffer textures a few bytes past an aligned address: each column must fetch its own texel.
void RunTexel(void);

/// 4096 draws in one list, each reading a uniform buffer of its own: 16 MiB, then 256 MiB of
/// uploads; every draw must see its own buffer.
void RunStream(void);

/// Turns on the stream suite's 256 MiB case, which the mode word `stress` asks for.
void StreamSetStress(bool on);

/// Fill rate for time: 128 quads over a 512 by 512 target, with and without a depth buffer
/// tested and written by each, the pixels and the depth judged too.
void RunFill(void);

/// 4096 indexed draws in one list, each with 65 descriptors and a uniform buffer of its own, so
/// an emulator's descriptor ring runs out several times in the list: every draw must land.
void RunRing(void);

/// The samples counter reported after each of 320 quads and each of 320 cleared cells: every
/// count must be the quad's pixels, and every quad and cell must be there.
void RunOcclusion(void);

/// DRAW_TEXTURE, sent as raw words between two draws: the draw after it must use its own
/// pipeline, viewport and scissor.
void RunDrawtex(void);
/// The samples passed counter, exact on quads of whole pixels, and the render enable reading
/// counters back: FALSE, TRUE, IF_EQUAL and IF_NOT_EQUAL over values from the processor and from
/// reports in the same list, over a draw and over a clear.
void RunQuery(void);

/// The copy engine copying a buffer 32 times in one list, from words the processor wrote and
/// then from words a dispatch wrote; every copy judged, the difference in time is the point.
void RunDma(void);

/// The 2D engine copying a block linear source at half and two thirds size into a window of a
/// block linear destination, by raw methods, with each origin; every pixel judged in the raw
/// bytes and in a copy to buffer, against blit2dref.c's images under each answer.
void RunBlit2d(void);

/// 8192x8192 textures in RGBA8, BC1, BC7 and ASTC: the upload, the first draw, 64 frames that each
/// change a region, a copy out, the writes at a partial update's edges, a cold upload, and
/// 8192x4096 and 8192x8192 RGBA16F targets the processor reads, the second through the 2D engine
/// too, each timed once.
void RunTex8k(void);

/// Whether the tex8k cases carry their times: off for a run with the mode word `notime`.
void Tex8kSetTiming(bool on);

/// The machine's graphics memory in MiB as the mode file's `vram=` says it, nought for no word:
/// under TEX8K_VRAM_MIB the suite's textures are not tried, and each device's case is skipped as
/// unavailable with both numbers.
void Tex8kSetVram(uint32_t mib);

/// The nvn family: the program's NVN (nvnlayer/, on deko3d) looked up by name as a game looks up
/// its driver's, a device and a queue brought up through it, a 64x64 target cleared and read back
/// pixel by pixel, and a window that acquires and presents both its textures. Under ScarletNX the
/// same calls reach ScarletNX's NVN instead of the layer.
void RunNvn(void);
/// The nvn family of a program loaded into a game (the layer's build for a game's own driver),
/// in RunNvn's place: the suite's looked up way, on the game's driver.
void RunNvnInGame(void);

/// The native window of the mod's own layer in the game's process, made on the first call through
/// the game's nn::vi and kept to the process's end, for the nvn suite's window cases; NULL with
/// the reason in *@p why (the mode file's nowindow, a name the game's SDK lacks, a call that
/// failed with its result) when there is none. The mod's frontend (mod/frontend.c) has it.
void *NvnGameWindow(const char **why);

/// Whether the mod's screens hold that window: a detailed run's, from before its first step to
/// after its results. The window cases are then skipped, as under the plain program's screen.
bool NvnGameScreenUp(void);

/// The nvn suite's scene (drawpath.h), judged alike down each way (sceneref.h): through deko3d
/// and through the layer's own NVN functions, which RunNvn runs before anything looks the
/// program's NVN up, and through the NVN the program looks up, once the suite's own objects are
/// down.
void NvnSceneFirst(void);
void NvnSceneLast(void);
/// The suite's command buffer cases (t_nvncmd.c), each down the two NVN ways: the layer's own
/// functions before anything looks the program's NVN up, the looked-up ones after.
void NvnCommandFirst(void);
void NvnCommandLast(void);

/// Reads from the memory card through FsFile, in the patterns a game reads its files: sequential
/// in five block sizes, random, backwards, the same place again, many small files, and the edges.
/// Every byte is checked; the times are the point.
void RunFs(void);

/// The kernel family: the scheduler's priority inheritance, preemption and migration, threads of
/// chosen priorities on one core with a watchdog on another, judged by schedref.c.
void RunSched(void);

/// The kernel's answers to waits, events, handles and memory calls, held to the console's
/// kernel's: only when the word kernel names the family.
void RunSvc(void);

/// The pace family (docs/families/Pace.md), a suite a part of the machine: the integer, floating
/// point and vector loops on each core; a walk, a fill, a sum and a copy over memory; a thread
/// woken by an event and a mutex passed, on one core and across two; the system counter read and
/// sleeps held to the time they asked for; a file written and read back and small files made and
/// removed; and quads, an upload and a readback on the graphics unit. Each case times its work
/// several times over and its line carries the middle time and the spread; none judges a speed.
void RunPaceCpu(void);
/// pace-code: sixteen kinds of the processor's code (pacecoderef.h), each timed over runs of a
/// fixed count and held to the C restatement's answer.
void RunPaceCode(void);
void RunPaceMem(void);
void RunPaceThread(void);
void RunPaceTimer(void);
void RunPaceFs(void);
void RunPaceGpu(void);

/// Whether the pace cases run: off for a run with the mode word `notime`, where each is a skip
/// that was asked for, since a time is all one has.
void PaceSetTiming(bool on);

/// The display family: the buffer producer of a layer of its own, asked for its buffer history
/// after a number of frames, the raw reply judged by binderref.c.
void RunBinder(void);

/// The video family: the video image compositor given NV12 input the processor wrote, one job per
/// case, every output byte judged against vicref.c's model under each answer to the open
/// questions.
void RunVic(void);

/// The video family's decoder: VP9 jobs built from libvpx's test vectors, one per frame, every
/// image read back off its surface and hashed against libvpx's list.
void RunNvdec(void);

/// The audio family: the audio renderer's sample rate conversion, circular buffer sink and
/// limiter, judged by recording what it rendered through its own aux effect and sink.
void RunAudio(void);

/// Plays the listening sequence before the audio family's cases (the mode word `listen`).
void AudioSetListen(bool on);

/// The pad family: a person presses each button the screen names, lets go of the sticks, pushes
/// them to their edges and says whether a vibration was felt; every line says what arrived.
void RunPad(void);

/// The line the pad screen carries at its top: the program and its build.
void PadSetHeading(const char *heading);

/// The pad family's touch screen: targets at the corners and the middle, two fingers, a drag and
/// its lift, every line saying what arrived; judged by touchref.c.
void RunTouch(void);

/// The same line on the touch screen.
void TouchSetHeading(const char *heading);

/// The service family: commands a game sends to the system's services, asked the way a game asks
/// them, each answer judged by serviceref.c against the one reden gives.
void RunService(void);

/// The game family: a scene that runs a frame loop as a game does, a main thread, a render thread,
/// an audio thread and a file thread over the three cores the program has, each frame drawn,
/// presented on the default window, its sound kept playing, its data read from the card; every
/// image, the sound and every read judged against what the processor works out, and the frames
/// timed.
void RunGame(void);

/// How many frames the scene runs (the mode file's `frames=`), and whether its lines carry the
/// frames' times (not with `notime`).
void GameSetFrames(uint32_t frames);
void GameSetTiming(bool on);
/// The browser's run of the scene as a demo (demo.h), or NULL for a run from the mode file:
/// B stops its frames, and the time its pause menu is up is left out of the frames' times.
void GameSetDemo(const DemoRun *run);
/// The browser's music for the scene: @p track streamed on its own renderer while @p wanted says
/// so; MUSIC_TRACKS and NULL, none (every run from the mode file).
void GameSetMusic(MusicTrack track, bool (*wanted)(void));
/// The kernel's count of the calling thread's processor time on every core, in system ticks, into
/// @p ticks (svcGetInfo's thread tick count, asked as 13.0.0 numbers it and then as the firmware
/// before it does). Hands back nought when the kernel answered, else the result of the last ask,
/// @p ticks then nought: what the game scene and the levels split a frame's render part by.
uint32_t GameThreadTicks(uint64_t *ticks);

/// The game family's levels: Wimsy, ScarletNX's mascot, drawn as a game draws a character, a
/// level a scene, from sprites to her lit model and on to a game's heaviest frame; each level's
/// frames presented and timed as the game scene's, and five of them held to the ranges the
/// processor works out (wimsyref.h).
void RunWimsy(void);

/// How many frames a level runs (the mode file's `frames=`), whether its lines carry the frames'
/// times (not with `notime`), and which levels run (the mode file's `level=` words, bit n for
/// level n; none without one).
void WimsySetFrames(uint32_t frames);
void WimsySetTiming(bool on);
void WimsySetLevels(uint32_t levels);
/// The browser's run of a level as a demo (demo.h), or NULL for a run from the mode file: the
/// level shows its frames through the program's screen, B stops them, and the pause is left out
/// of their times.
void WimsySetDemo(const DemoRun *run);
/// Whether a heavy level's camera is the person's, moved by the demo's sticks, rather than the
/// level's walk. No frame of such a run is judged: its judged cases are skipped as asked.
void WimsySetFree(bool on);

/// The demo family's fractal zooms (fractalref.h): a Mandelbrot and a Julia zoom, each frame a
/// compute pass that counts every pixel's iterations and a fragment pass that colours them, six
/// frames held to the processor's answer, every frame presented and timed. As a demo, run as
/// @p run says; as a step, as the mode file says (DemoScriptRun).
void RunMandelbrotDemo(const DemoRun *run);
void RunJuliaDemo(const DemoRun *run);
void RunMandelbrot(void);
void RunJulia(void);

/// The fluid demo: a 2D Navier-Stokes fluid, Stam's stable fluids, as a chain of fragment passes
/// in ping-pong between two targets a field, the dye presented every frame; each judged frame's
/// passes worked out again from its own fields, its early frames held to the processor's whole
/// simulation, every judged frame to the invariants (demo_fluidref.h), and the frames timed as the
/// game scene's. As a step, as the mode file says (DemoScriptRun).
void RunFluid(void);

/// The fluid demo as the browser's registry runs it: the frames and timing @p run asks, stopped
/// when it says so, the judged frames it did not reach left out.
void FluidDemo(const DemoRun *run);
/// The music family: the demos' music asked for by name (music.h). Each track rendered whole and
/// held to the host's samples, a switch across its silence barrier held to the tracks alone, then
/// what the audio renderer plays of them, the game family's path, recorded by an aux effect and
/// held to the tracker's samples one for one: a looped excerpt of each track, and the interactive
/// mode's own stream across a switch.
void RunMusic(void);

/// The fluid demo's aliasing level, the suite fluid-alias: the dye's splat target and the
/// divergence drawn over their old selves every so often, and a compute pass's storage image
/// over them every frame, as a game's dynamic resolution and its compute passes leave its pool;
/// judged as the demo is, and each frame's fields handed to the next bit for bit.
void RunFluidAlias(void);
void FluidAliasDemo(const DemoRun *run);

/// The net family: nifm, dns, bsd, ssl, acc and friend, in that order, against whatever
/// sdmc:/amberlith/net says the backend promises. A case that needs a backend the file does not
/// name, or a service this program cannot open, is skipped with the reason and counted apart.
void RunNet(void);
#endif

/// The music family's cases that need no renderer, which the host build runs too: its hashes are
/// the host's.
void RunMusicRender(void);

/// The case a suite that times a demo's frames ends with: between @p before and now the demos'
/// music made nothing, no thread, no voice, no sample, so it took none of the frames' time.
/// @p where says what ran in between, "while the scene ran".
void MusicJudgeOff(const char *suite, const char *where, MusicMade before);

/// The net family's parsers and expectations, with no service: part of the reference suite.
void RunReferenceNet(void);

/// The audio family's measurements and its limiter rule, against answers worked out by hand:
/// part of the reference suite.
void RunReferenceAudio(void);

/// The video family's structure, command words and expected outputs, held to
/// tools/vic-expect.py: part of the reference suite.
void RunReferenceVic(void);

/// The pad family's prompts, presses and verdicts, against answers worked out by hand: part of
/// the reference suite.
void RunReferencePad(void);

/// The touch suite's prompts, watch and verdicts on states made to order: part of the reference
/// suite.
void RunReferenceTouch(void);
/// The vendored MD5 against RFC 1321's test suite: part of the reference suite.
void RunReferenceMd5(void);

/// The nvdec suite's jobs and judge: the tables rebuilt from their patches, the command words,
/// the surface reading against nvtegra's own walk, and the verdicts on reads made to order. Part
/// of the reference suite.
void RunReferenceVp9(void);
/// The kernel family's judge on traces made to order: part of the reference suite.
void RunReferenceSched(void);

/// The display family's judge on replies made to order: part of the reference suite.
void RunReferenceBinder(void);

/// The blit2d suite's model and command words, held to tools/blit2d-expect.py: part of the
/// reference suite.
void RunReferenceBlit2d(void);

/// The nvn suite's scene (sceneref.c): where each part of its picture is, and the name a wrong
/// pixel gets.
void RunReferenceScene(void);

/// The nvn2 suite's Mandelbrot (mandelref.c): its counts and its picture, held to numbers worked
/// out apart.
void RunReferenceMandel(void);

/// The service family's judge on answers made to order: part of the reference suite.
void RunReferenceService(void);

/// The game scene's world, frames, reads and frame times against answers worked out by hand:
/// part of the reference suite.
void RunReferenceGame(void);

/// The Wimsy levels' reference and judge: the model's turn, the judged frames, the sprite and
/// its frames, the model's transform, and the judge on machines made to order, each wrong in one
/// way: part of the reference suite.
void RunReferenceWimsy(void);

/// The times every demo reports and how a step runs one, against answers worked out by hand:
/// part of the reference suite.
void RunReferenceDemo(void);

/// The fractal zooms' frames, iteration and palette, against answers worked out by hand; on a
/// computer also the judged frames whole against their pinned hashes, and how far single
/// precision holds: part of the reference suite.
void RunReferenceFractal(void);
/// The fluid demo's script, passes, invariants and judge, on a small grid against answers worked
/// out by hand and on machines made to order: part of the reference suite.
void RunReferenceFluid(void);
/// The demos' music: its tracker's periods, ticks, mix and filters, and what its composer writes
/// (modes, chords, voicings, the lead on chord tones, A A B A, seeds, colours), against answers
/// worked out by hand: part of the reference suite. No sample is rendered.
void RunReferenceMusic(void);

/// The coverage suite's sample patterns, edges, modulation table entries and modulated bytes,
/// against answers worked out by hand: part of the reference suite.
void RunReferenceCoverage(void);
/// The stencil suite's compares, ops, boundaries and masks: part of the reference suite.
void RunReferenceStencil(void);
/// The lod suite's lambdas, coordinate margins, offsets and blended value: part of the reference
/// suite.
void RunReferenceLod(void);
/// The tex8k suite's judge: its BC7 and BC1 blocks against Pillow's decode, its ASTC texels
/// against the picture's, and where its regions, levels and samples sit.
void RunReferenceTex8k(void);

/// The fixed suite's compares, bounds, window depths, point squares, projected rectangles and
/// faces, against answers worked out by hand: part of the reference suite.
void RunReferenceFixed(void);

/// The topology suite's triangles, segments, provoking vertices, restart runs, coverage and
/// margins, against answers worked out by hand: part of the reference suite.
void RunReferenceTopology(void);

/// The copy suite's pictures, conversions and texel places, against answers worked out by hand:
/// part of the reference suite.
void RunReferenceCopy(void);

/// The vertex suite's layouts and places, against values worked out by hand: part of the
/// reference suite.
void RunReferenceVertex(void);

/// The svc suite's result codes and how its lines name them: part of the reference suite.
void RunReferenceSvc(void);

/// The cpu suite's floating point rules, against values worked out by hand: part of the reference
/// suite.
void RunReferenceCpuFp(void);

/// The libc family's judges: the tied sort case's records and its verdict on a library's order of
/// the ties, against answers worked out by hand: part of the reference suite.
void RunReferenceLibc(void);

/// The memory-ordering litmus judges (source/litmusref.c) against histograms worked out by hand
/// from the memory model's forbidden outcome masks: part of the reference suite.
void RunReferenceLitmus(void);

/// The POSIX system judges (source/posixref.c) against observations worked out by hand from
/// POSIX.1-2008: part of the reference suite.
void RunReferencePosix(void);

/// The clocks family's judges (source/clocksref.c) against reads, stretches, sleeps and dates
/// worked out by hand, a machine's right answers and the timer defects the family is there for:
/// part of the reference suite.
void RunReferenceClocks(void);

/// The judge of the consoles' own suites ported into this program (source/autotestsref.c): what it
/// takes as the console's output and what it names when it is not, against answers worked out by
/// hand: part of the reference suite.
void RunReferenceAutotests(void);

/// The GBA video suite's judges (source/gbavideoref.c) against a frame, interrupts and stores worked
/// out by hand from GBATEK, and against what a machine that breaks one of its rules would show.
void RunReferenceGbaVideo(void);

/// The DS capture suite's judges (source/ndscaptureref.c) against captures, blends and an enable bit
/// worked out by hand from GBATEK, and against what a machine that breaks one of its rules would
/// leave in the bank.
void RunReferenceNdsCapture(void);

/// The DS geometry suite's model (source/ndsgeomref.c) against registers worked out by hand from
/// GBATEK, and against what a machine that breaks one of its rules would leave in them.
void RunReferenceNdsGeom(void);
/// The DS 3D rendering suite's model (source/nds3dref.c) against dots worked out by hand from GBATEK,
/// and against what a machine that breaks one of its rules would show.
void RunReferenceNds3d(void);

/// The DS sprite suite's model (source/ndsspritesref.c) against dots worked out by hand from GBATEK,
/// and against what a machine that breaks one of its rules would show.
void RunReferenceNdsSprites(void);

/// The DS background suite's model (source/ndsbgref.c) against dots worked out by hand from GBATEK,
/// and against what a machine that breaks one of its rules would show.
void RunReferenceNdsBg(void);

/// The DS blending and windows suite's model (source/ndsblendref.c) against dots worked out by hand
/// from GBATEK, and against what a machine that breaks one of its rules would show.
void RunReferenceNdsBlend(void);

/// A VRAM bank for the DS suites' checks (t_ndscaptureref.c), one for them all: the DS has 4 MiB.
extern uint16_t g_nds_bank[NDSCAPTURE_BANK_DOTS];

/// The PS3's spu suite's reference and judges (source/spuref.c): every instruction row against
/// tools/spu-expect.py and against answers worked out by hand from the SPU's instruction set, and
/// the judges on what an SPU hands back and on what a machine with one rule wrong would: part of
/// the reference suite.
void RunReferenceSpu(void);

/// Wave-2 CPU and GPU shader ISA reference judges (source/isawave2ref.c): RISC-V RV64,
/// PowerPC AltiVec/VMX, SPU ALU, x86-64 AVX/FMA, ARMv7/Thumb-2, Z80, 6502/65C02/65C816,
/// MC6809, and SM53/SM86, GCN, RDNA, R700, PICA200, RSX, and GX shader/FIFO rules.
void RunReferenceIsaWave2(void);
/// The PS3 LV2 kernel specification reference and judges (source/lv2ref.c): error codes, syscall
/// ABI, synchronization primitives, the 96-row mmapper page-fault notification table, SPU group
/// lifecycle and chain/ring exit statuses, and PPU thread/TLS/timebase rules.
void RunReferenceLv2(void);

/// The pace family's arithmetic: its samples' summary, its line's number and sentence, and what
/// its loops and its memory walk leave, held to tools/pace-expect.py: part of the reference suite.
void RunReferencePace(void);

/// The PS1 DMA channel 6 (OTC) burst completion judge (source/ps1dmaref.c): part of the reference suite.
void RunReferencePs1Dma(void);

/// The PS2 EE DMAC CPCOND0 and D_ENABLEW.CPND judge (source/ps2dmacref.c): part of the reference suite.
void RunReferencePs2Dmac(void);

/// The PS3 LV2 user memory budget, error codes and timebase judge (source/ps3lv2ref.c): part of the reference suite.
void RunReferencePs3Lv2(void);

/// The 3DS Y2R BT.601 fixed-point conversion and 8x8 Morton layout judge (source/ctry2rref.c): part of the reference suite.
void RunReferenceCtrY2r(void);

/// The DS GXSTAT FIFO status/IRQ mode and POWCNT1 display-swap judge (source/ndsgxfiforef.c): part of the reference suite.
void RunReferenceNdsGxFifo(void);
/// The shading rate image (VRS) palette encoding, resampling and judge rules (source/vrsref.c):
/// part of the reference suite.
void RunReferenceVrs(void);

/// The Vita GPU (SGX543 / sceGxm) YUV420, Morton swizzle, 32x32 tile, 24-bit RGB and picture
/// layout rules (source/vitagxmref.c): part of the reference suite.
void RunReferenceVitaGxm(void);
/// Portable cryptographic and checksum reference checks (source/cryptoref.c): SHA-256, AES-128-CTR,
/// AES-128-XTS, AES-128/256-GCM, parametric CRC-8/16/32 and XXH64: part of the reference suite.
void RunReferenceCrypto(void);

/// Portable compression reference checks (source/compref.c): Adler-32, zlib DEFLATE/inflate, LZ4,
/// Yaz0, Zstandard and LZMA1: part of the reference suite.
void RunReferenceComp(void);

/// Portable audio and still-image codec reference checks (source/codecref.c): Opus packet framing,
/// Vorbis IMDCT, Ogg page CRC/lacing, FLAC frame decode and BMP/PNM decoding: part of the reference
/// suite.
void RunReferenceCodec(void);

/// Portable binary and text patcher reference checks (source/patchref.c): IPS, IPS32 and PCHTXT:
/// part of the reference suite.
void RunReferencePatch(void);

/// Portable disc and archive reference checks (source/archiveref.c): XDVDFS, ISO 9660, ECMA-130
/// Mode 1 P/Q ECC and CHD v3/v4/v5 headers: part of the reference suite.
void RunReferenceArchive(void);
/// Non-Horizon OS/HLE kernel judges (Cafe OS, Orbis, Vita SceKernel, Xbox/X360/XOne, and
/// Win32/Android): part of the reference suite.
void RunReferenceCafeOs(void);
void RunReferenceOrbis(void);
void RunReferenceVitaKern(void);
void RunReferenceXboxKern(void);
void RunReferenceOsHost(void);
/// The Wii U Espresso tri-core, memory mirror and Latte HW_VERSION judge (source/wiiuref.c).
void RunReferenceWiiU(void);

/// The GameCube Flipper GX CP FIFO register and PI INT_CP judge (source/gccpfiforef.c).
void RunReferenceGcCpFifo(void);

/// The Wii Hollywood HW_RESETS and Starlet/Broadway IPC doorbell judge (source/wiiipcref.c).
void RunReferenceWiiIpc(void);

/// The PSP sceGe_user eDRAM, alignment, sync and error judge (source/pspgehleref.c).
void RunReferencePspGeHle(void);

/// The PS4 Orbis libkernel POSIX/cpuset/time-counter judge (source/ps4kernelref.c).
void RunReferencePs4Kernel(void);

/// The PS5 Prospero raw SYSCALL carry-flag ABI judge (source/ps5mleref.c).
void RunReferencePs5Mle(void);

/// The original Xbox XBEH, TLS, LockCount and NV2A DMA judge (source/xboxkrnlref.c).
void RunReferenceXboxKrnl(void);

/// The Xbox 360 Xenon KPCR, 512 MiB translate and XEX2 policy judge (source/x360krnlref.c).
void RunReferenceX360Krnl(void);

/// The N64 RDRAM lane, SP DMEM latch, MI_MASK and DP IRQ judge (source/n64busref.c).
void RunReferenceN64Bus(void);

/// The Saturn SCU DSP port, Q16.16 MAC and ENDI IRQ judge (source/saturnscudspref.c).
void RunReferenceSaturnScuDsp(void);

/// The GBA HLE BIOS immediate SWI judge (source/gbabiosref.c).
void RunReferenceGbaBios(void);

/// The Mega Drive bus mirror, Z80 BUSREQ, SRAM WP, 6-button pad and YM2612 judge (source/mdbusref.c).
void RunReferenceMdBus(void);

/// The Switch 2 (ounce) 31.25 MHz counter and Horizon GetInfo layout judge (source/ounceinforef.c).
void RunReferenceOunceInfo(void);
/// Portable CPU ISA, SIMD, floating-point, atomic, and edge-case reference models and judges
/// across AArch64, x86-64, ARM32, PowerPC, MIPS/R5900, SH-4, and Motorola 68000 (source/isaref.c):
/// part of the reference suite.
void RunReferenceIsa(void);
/// The SDHCI / SDIO card init, CMD52 and CMD53 transfer judge (source/sdhciref.c): part of the
/// reference suite.
void RunReferenceSdhci(void);

/// The USB core, xHCI 1.2 reset/TRB, HID boot keyboard and serial rail CRC-8 judge
/// (source/usbhidref.c): part of the reference suite.
void RunReferenceUsbHid(void);

/// The APBDMA wrap/swap, 8237 ISA DMA, HPET and 8254 PIT judge (source/dmatimerref.c): part of
/// the reference suite.
void RunReferenceDmaTimer(void);

/// The GICv2 routing/preemption/EOImodeS and 8259A PIC judge (source/irqref.c): part of the
/// reference suite.
void RunReferenceIrq(void);

/// The NVMe 1.4, E1000 EEPROM/TSO and ICH AC97 judge (source/storagenetref.c): part of the
/// reference suite.
void RunReferenceStorageNet(void);

/// The Host1x/NVDEC/VIC command framing and display controller blend/hash judge
/// (source/nvdecvicref.c): part of the reference suite.
void RunReferenceNvdecVic(void);
/// Portable spec judges for texfmt (BC7 Mode 6), present (fit/unorm/viewport/clearmask/depth/blend),
/// emummc (GPT/CRC-16/FAT12/FAT32/alignment), dos (VBE/MZ/PSP/FAT8.3/freestanding), and input
/// (gameport/deadzone/set-1 HID/buttons): part of the reference suite.
void RunReferencePresentMisc(void);
/// Wave-3 console hardware and HLE reference judges (source/wave3consoleref.c): Dreamcast, NES,
/// GB/GBC, SMS/SG-1000, 3DO, CD-i, PC-FX, Virtual Boy, Neo Geo, PC Engine, Lynx, WonderSwan,
/// and Pippin: part of the reference suite.
void RunReferenceWave3Consoles(void);

/// Wave-3 retro computer, Atari family, PC/Q35 and arcade board reference judges
/// (source/wave3retroref.c): Atari 2600/800/5200/7800/Jaguar, C64, Amiga, PC/Q35 and arcade
/// boards: part of the reference suite.
void RunReferenceWave3Retro(void);
/// Portable video codec bitstream, header, scaling-list, DPB/POC/RPS, and packet-packing
/// reference judges (H.264, HEVC, AV1, VP8, VP9): part of the reference suite.
void RunReferenceMedia(void);

/// Portable audio DSP, resampling, lag/SNR comparator, WSOLA time-stretcher, wire formats,
/// IMA ADPCM, and playback-ring stall/latency accounting judges: part of the reference suite.
void RunReferenceAudDsp(void);

#ifdef __cplusplus
}
#endif
