# Credits

- **switch-examples**, https://github.com/switchbrew/switch-examples: `source/viewer.c` reads the
  pad the way `hid/read-controls` does (`padConfigureInput`, `padInitializeDefault`, `padUpdate`,
  `padGetButtonsDown`, `padGetButtons`) and drives a linear, double buffered framebuffer the way
  `graphics/simplegfx` does. Its README marks the examples with the Creative Commons Public Domain
  Mark 1.0; the repository has no licence file of its own.
- **VitaSDK**, https://github.com/vitasdk: the toolchain and the system's stubs the Vita frontend builds with
  (`vita.mk`), its build of 2026-10-15. Each part keeps its own licence.
- **vita2d**, https://github.com/xerpi/libvita2d: the gxm suite draws with its clear and texture programs as its
  author compiled them (`libvita2d/shader/compiled/`, commit a8f15ab), which `vita.mk` fetches and holds to
  `vita/shaders.sha256`. MIT licence, in its `LICENSE` (copyright 2015 Sergi Granell, xerpi).
- **libctru**, https://github.com/devkitPro/libctru: the library every call to the 3DS's services goes through
  (`3ds.mk`), as devkitPro's devkitARM container holds it. zlib licence, in its `README.md`.
- **libnds** and **calico**, https://github.com/devkitPro/libnds and https://github.com/devkitPro/calico: the DS's
  library and the system under it, with calico's ARM7 program the NDS carries (`nds.mk`), as devkitPro's devkitARM
  container holds them. libnds under the zlib licence, in its `libnds_license.txt`; calico under the Zope Public
  License 2.1, in its `COPYING`.
- **libgba**, https://github.com/devkitPro/libgba: the GBA's library (`gba.mk`), as devkitPro's devkitARM container
  holds it. LGPL, with its exception that static linking makes no derivative work, in its `libgba_license.txt`.
- **libogc**, https://github.com/devkitPro/libogc: the GameCube's library (`gc.mk`), as devkitPro's devkitPPC
  container holds it. zlib licence, in its `LICENSE`. Its sources are what the GameCube's gchw suite reads the
  hardware's registers from.
- **OpenOrbis PS4 Toolchain**, https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain: the headers, the libraries'
  stubs, the link script, `crt1.o` and `create-fself` the PS4 frontend builds with (`ps4.mk`), its release v0.5.4.
  GPL-3.0, in its `LICENSE`. The C library it links in is its fork of musl, https://github.com/OpenOrbis/musl, under
  musl's MIT licence.
- **PSL1GHT**, https://github.com/ps3dev/PSL1GHT, and **ps3toolchain**, https://github.com/ps3dev/ps3toolchain:
  the PS3's library and the PPU's toolchain the PS3 frontend builds with (`ps3.mk`), as ps3dev's release of
  2026-11-16 (https://github.com/ps3dev/ps3dev) holds them. PSL1GHT under the MIT licence, in its `LICENSE`
  (copyright 2011 PSL1GHT Development Team); ps3toolchain's scripts under BSD-2-Clause; GCC, binutils and newlib
  under their own.
- **mkpsxiso**, https://github.com/Lameguy64/mkpsxiso, and **xorriso**, https://www.gnu.org/software/xorriso/: the
  tools the PS1's disc and the PS2's and PS3's disc images are written with (`ps1.mk`, `ps2.mk`, `ps3.mk`), mkpsxiso at
  its release v2.30 as `tools/mkpsxiso.sh` builds it, xorriso as the CI's runner carries it. mkpsxiso under GPL-2.0,
  in its `LICENSE.md`; xorriso under GPL-3.0-or-later. They run where the discs are made; nothing of them is on a disc.
- **ps1-tests**, https://github.com/JaCzekanski/ps1-tests: the programs the PS1's build carries as the suite
  `ps1tests`, in this program's C, each with what a console printed for it, its `psx.log` (`ps1/ps1tests/`, commit
  f727802; [The port](Autotests.md#the-port)). MIT licence, in `ps1/ps1tests/LICENSE.md` (copyright 2020 Jakub
  Czekański). Nothing of PSn00bSDK (MPL-2.0), which the suite builds on, came with them: what
  the programs took from it is written here over the registers (`ps1/ps1tests/hw.c`, `bios.S`).
- **libnx**, https://github.com/switchbrew/libnx: the library every call to the console's services
  goes through. ISC licence, in its `LICENSE.md` (copyright 2017-2018 libnx Authors).
- **deko3d**, https://github.com/devkitPro/deko3d: the graphics library the drawing suites use, which
  `tools/deko3d.sh` builds from scarletnx/deko3d (https://github.com/scarletnx/deko3d, its commit
  d0e3243: devkitPro's master with fixes and calls from its forks and ours). zlib licence, in its
  `LICENSE` (copyright 2018-2020 fincs). Its build runs **dekotools**
  (https://github.com/fincs/dekotools, commit c15523c, GPL-3.0), `dekodef` and `dekomme`, on the
  machine that builds; nothing of them is in the NRO.
- **uam**, https://github.com/devkitPro/uam: the shader compiler, the toolchain's for every shader
  but the few `tools/uam.sh` builds from scarletnx/uam (https://github.com/scarletnx/uam: uam 1.1.0
  with two fixes of uniform block reads, Mesa's f9d385d77716
  (https://gitlab.freedesktop.org/mesa/mesa/-/commit/f9d385d77716, MIT, part of Mesa's merge request
  24327) on uam's copy of nouveau's codegen, a build without distutils and `--nvn`). zlib
  licence for uam's own files (copyright 2018-2020 fincs), Mesa's MIT for `mesa-imported/`, both in
  its `LICENSE`.

- **deko3d's internals and its compute example**: `source/rawref.c` encodes method headers the way its
  `source/maxwell/command.h` does, with the method numbers of `source/maxwell/engine_3d.def`
  (deko3d 350f2b0, zlib licence). The order suite's pattern, a dispatch, a primitives barrier and
  a draw of what it wrote, is switch-examples' `deko_examples/source/Example09_SimpleCompute.cpp`
  and `sinewave.glsl`, which `order_copy.comp.glsl` follows in shape. `source/blit2dref.c` writes
  the 2D class's methods with the numbers of `source/maxwell/engine_2d.def`, on the subchannel
  `source/maxwell/helpers.h` names for it, in the order `source/maxwell/gpu_transfer.cpp`
  (`Blit2DEngine`) writes the library's own blits.
- **h1k421's NVN types**, as ScarletNX (https://github.com/scarletnx/ScarletNX, GPL-3.0-or-later)
  carries them in `src/nx/gpu/nvn/nvn.h` from nxnative's `dm/gfx/nvn/include/nvn.h`: MIT licence,
  copyright 2020 h1k421, the notice in `nvnlayer/include/nvn/nvn.h` itself. The format numbers are
  written out from ScarletNX's `src/nx/gpu/nvn/nvn_tic_format.inc` and the prototypes of
  `nvnlayer/include/nvnlayer_procs.h` follow its `gpu/nvn/nvn.hook`; `nvnDeviceGetInteger`'s switch
  takes the shape its `nvn_driver.c` reads, and a program's control section holds the fields its
  `nvn_object.c` reads, at their offsets ([The NVN layer](NvnLayer.md)).
- **NVIDIA's open-gpu-doc**, https://github.com/NVIDIA/open-gpu-doc (MIT, copyright 2003-2004
  NVIDIA Corporation, in the header itself): `tools/blit2d-expect.py` takes the 2D class's method
  offsets from `classes/twod/cl902d.h` (9fdf5c4), to check the C's words against a second source.
  None of its text is copied.

- **astcenc**, https://github.com/ARM-software/astc-encoder (Apache 2.0): ARM's reference ASTC
  codec. None of its code is in this repository; `source/astcblocks.c` carries hashes of what its
  decoder (commit 9fbec680) makes of each block the astc suite samples, `source/astcimages.c` the
  blocks its encoder made of `tools/astc-images.py`'s picture and hashes of its decodes of them,
  and `source/astcref.c`
  follows its reading of three points the specification leaves to the decoder: bits past the end of
  an integer sequence read as nought, an HDR endpoint mode in the LDR profile is the error colour
  on its own partition only, and in the sRGB mode every channel's endpoint, alpha's too, is
  widened with 0x80 below it (`astcenc_color_unquantize.cpp`; its comment says alpha is
  replicated, its code does not, and its decodes of the picture agree with the code).

- **ScarletNX's BCn decoder test**, https://github.com/scarletnx/ScarletNX (GPL-3.0-or-later):
  `source/bcnref.c`'s decoder is its `tests/support/bcn.c` written again in this program's C, the
  BPTC tables and BC6H's mode fields as it has them, and NVIDIA's interpolants for BC1 to BC5 as it
  measured them on an NVIDIA card.
- **etcpak**, https://github.com/wolfpld/etcpak (BSD-3-Clause), through K0lb3's Python binding,
  https://github.com/K0lb3/etcpak (MIT), 0.9.15, with Rich Geldreich's bc7enc inside it (MIT or
  public domain): `source/bcnimages.c` carries the BC1, BC3, BC4, BC5 and BC7 blocks it made of the
  astcimage suite's picture. None of its code is here.
- **Pillow**, https://python-pillow.org (MIT-CMU), 12.3.0: `source/bcnimages.c` carries the BC2
  blocks its DDS writer made of the picture and hashes of what its BCn decoder makes of every BC1
  to BC5 and BC7 block there; `source/tex8kref.c`'s BC1 and BC7 blocks are held to its decode too.
- **bcdec**, https://github.com/iOrange/bcdec (MIT or public domain, Sergii Kudlai), 0.985 through
  imagecodecs 2026.11.11 (BSD-3-Clause): `source/bcnimages.c` carries hashes of the halves it
  decodes every BC6H block there to, unsigned and signed.

- **libvpx's test vectors**, https://storage.googleapis.com/downloads.webmproject.org/test_data/libvpx/
  (BSD-3-Clause, copyright 2010 The WebM Project authors): `source/vp9jobs.c` carries the frames of
  six of them (`vp90-2-03-deltaq`, `vp90-2-02-size-66x66`, `vp90-2-07-frame_parallel`,
  `vp90-2-09-lf_deltas`, `vp90-2-20-big_superframe-01`, `vp90-2-10-show-existing-frame`) and the MD5
  list libvpx publishes beside each; `tools/vp9-jobs.py` names each vector's SHA-256.
- **FFmpeg**, https://ffmpeg.org (LGPL-2.1-or-later), release 9.0.2: `tools/vp9-ref.c` links its VP9
  decoder, built from source by `tools/vp9-jobs.py build-ref`, and reads its state after each
  frame; the tables in `source/vp9jobs.c` and the defaults in `tools/vp9defaults.py` are what it
  printed. `tools/vp9-jobs.py` parses the uncompressed header the way `libavcodec/vp9.c`
  `decode_frame_header` does, keeping the same fields stale, so its setup matches the one built
  from that state. The compressed header is read after the VP9 specification (v0.6, 6.3 and 9.2).
- **nvtegra**, the homebrew FFmpeg backend for the console (averne, ffmpeg-devel, May 2024,
  GPL-2.0-or-later, with NVIDIA's `nvdec_drv.h` and `clc5b0.h` under MIT). Read: the patches for
  the ioctls, the hardware definitions, the common code, the hwcontext and its clock scaling, the
  common decode code and the VP9 hwaccel. Followed: `tools/vp9-jobs.py` fills the VP9 picture setup
  and probability table field by field the way `nvtegra_vp9.c` does (`prepare_frame_setup`,
  `update_probs`, `init_probs`, `set_tile_sizes`, the prediction mode order), but for the two
  chroma quantizer bytes, which follow NVIDIA's names (see [The nvdec suite](families/Nvdec.md),
  Q4); `source/vp9ref.c` lays out the buffers with the sizes of its `decode_init` and orders the
  command words as its `prepare_cmdbuf` does, and surfaces are sized and read block linear as its
  `hwcontext_nvtegra.c` allocates and copies them; `source/nvdec.c` opens the channel as its
  device init does on the console (the submit timeout, the clock asked of the multimedia service
  at module 5 and at the official driver's highest value). The structures' offsets come from
  `nvdec_drv.h` and the methods' from `clc5b0.h`, both checked against reden's `codec_types.h`
  and `nvdec_common.h`.
- **The VP9 bitstream specification**, v0.6 (the WebM Project): the compressed header (6.3), the
  boolean decoder (9.2) and the update rules `tools/vp9-jobs.py` reads it with, and the superframe
  index (Annex B).
- **MD5**, Alexander Peslyak (Solar Designer), 2001, public domain,
  https://openwall.info/wiki/people/solar/software/public-domain-source-code/md5: `source/md5.c`
  and `source/md5.h`, vendored unchanged under a header that says where they came from. The
  devkitPro portlibs have no MD5 to link instead. The reference suite holds it to RFC 1321's test
  suite, whole and in pieces, and to a million a's.
- **libnx's display and kernel sources**, https://github.com/switchbrew/libnx (ISC): read for how
  `viCreateLayer` makes a managed layer, how a window and its framebuffer are made and torn down,
  and how `Mutex` blocks in `svcArbitrateLock` with its owner marked. `source/tests/t_binder.c`
  serialises transaction 17 as `parcelTransact` (`display/parcel.c`) serialises a parcel, so it can
  keep the whole reply.

- **ScarletNX**, https://github.com/scarletnx/ScarletNX (GPL-3.0-or-later), at commit
  8efbf9c44dd8f1b4368ced2b87179bb09a124795: the screens wear its launcher's look. `source/ui.c`
  takes the colours of its YoRHa theme (`src/gui/themes/yorha/theme.ini`: the menus' `[colors]`
  and the run screen's `[run]`), the grid its backdrop draws and the texture of its run screen,
  and draws rows, keys and the foot's band the way its `src/gui/main.c` does (`ui_draw_row`,
  `hints`, `foot`); none of that code is copied. Two files are its data, unchanged:
  - `source/fontvga.h` is its `src/common/utilities/font.c`, the 8 by 16 VGA BIOS font of SeaBIOS
    (`vgasrc/vgafonts.c`, `vgafont16`, commit 81ec9ec0bcf45df11fb7f98339ec9036b546fca0), from
    Joseph Gil's `fntcol16.zip`, whose individual fonts are public domain.
  - `source/icons.h` holds ten of its menu icons from `src/gui/icons.hex` (play, image, folder,
    activity, wifi, gamepad, log-out, gauge, rotate-ccw, save): ScarletNX's drawings in the VGA
    font's stroke, each after the Lucide 1.61.0 icon of its name, https://lucide.dev. The
    eleventh, headphones, is Amberlith's, drawn the same way after Lucide's. Lucide's licence, which
    covers what they take from its icons:

    ```
    ISC License

    Copyright (c) 2026 Lucide Icons and Contributors

    Permission to use, copy, modify, and/or distribute this software for any
    purpose with or without fee is hereby granted, provided that the above
    copyright notice and this permission notice appear in all copies.

    THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
    WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
    MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
    ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
    WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
    ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
    OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
    ```

    Of these, Lucide's log-out and headphones are derived from the Feather project, under its own
    licence:

    ```
    The MIT License (MIT)

    Copyright (c) 2013-present Cole Bemis

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.
    ```

- **Wimsy**, ScarletNX's mascot, drawn by Liz (ScarletNX's `dist/wimsy.svg`, GPL-3.0-or-later):
  `static/wimsy-amberlith.svg` draws her as Amberlith, in amber with a test probe, as wimsy-dist's
  `tools/make_amberlith.py` makes it (https://github.com/scarletnx/wimsy-dist, commit
  bf602a69a28c6e723f973dc3ae59ffe68aa9091a, `dist/wimsy-amberlith.svg`, unchanged); `tools/cover.py` sets her on the
  cover, `static/icon.svg`, and `tools/wimsy-picture.py` makes the picture of her the start screen draws.
  `static/wimsy.svg` is that drawing, unchanged, as ScarletNX has it at commit
  27a379c8a08a371e000350284aa72f61dd309ea8; `tools/wimsy-mesh.py` makes `source/wimsymesh.c`
  from it, the model and the sprite the game family's [levels](families/Game.md#the-levels) draw.
  Four more of her drawings, unchanged, from wimsy-dist (https://github.com/scarletnx/wimsy-dist,
  commit ce8c740c1a7d05fbc19e41a5efd3310ffa1de806), each GPL-3.0-or-later there, give the heavy
  levels' crowd its other colours: `static/wimsy-fuddles.svg`, Fuddles' own Wimsy
  (fuddlesworth); `static/wimsy-sunset.svg`, edenprobe's, in Eden's sunset colours (Eden's
  `dist/dev.eden_emu.eden.svg`) with a test probe, its `dist/wimsy-edenprobe.svg` at bf602a6, made by
  `tools/make_edenprobe.py`;
  `static/wimsy-accord.svg`, Accord's, DraVee's forge, and the Sepia theme's Wimsy there, the
  same file; and `static/wimsy-default.svg`, Wimsy in the Default theme's colours. The fan drawings
  there, under a non-commercial licence, are not used.
