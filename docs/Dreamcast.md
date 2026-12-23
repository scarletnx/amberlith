# On the Dreamcast

## Index

* [The binary](#the-binary)
  * [Build it](#build-it)
  * [Run it](#run-it)
  * [What it runs](#what-it-runs)
  * [Memory layout](#memory-layout)
* [Where it leaves its report](#where-it-leaves-its-report)

## The binary

`dc/` is Amberlith's Dreamcast frontend ([Frontends](Frontends.md)): a freestanding SH-4 little-endian ELF
(`build-dc/amberlith.elf`) and raw binary (`build-dc/amberlith.bin`) linked at `0x8C010000`, the standard Dreamcast
executable load address, with no external SDK. It runs seven hardware test suites against the console's SH-4 CPU, FPU,
MMU, PowerVR2 CLX2, AICA, Maple Bus and GD-ROM controller, and writes Amberlith JSONL verdicts to both the SH-4 SCIF
serial port and an uncached RAM ring buffer.

### Build it

```sh
tools/dc-toolchain.sh /opt/dc-toolchain                # once: binutils, GCC and newlib for sh4-elf
make -f dc.mk DC_TOOLCHAIN=/opt/dc-toolchain           # build-dc/amberlith.elf and build-dc/amberlith.bin
```

Any freestanding SH-4 GCC in `PATH` works without `DC_TOOLCHAIN`:

```sh
make -f dc.mk                                          # uses sh4-elf-gcc
make -f dc.mk SH4_PREFIX=sh-elf-                       # uses sh-elf-gcc (e.g. a KOS toolchain)
```

`tools/dc-toolchain.sh` builds binutils 2.45, GCC 15.2.0 for C and newlib 4.6.0 for `sh4-elf`, little-endian SH-4 with
the single-precision FPU ABI (`-ml -m4-single-only`). GNU's two tarballs are held to their signatures and GNU's keyring,
newlib's to the sha512 sourceware publishes, before anything is unpacked. It needs a host C and C++ compiler, GMP, MPFR
and MPC's headers, `curl` and `gpgv`.

The frontend is written in freestanding C23 with GNU inline assembly (`-std=gnu23 -Wall -Wextra -Werror`) following
[Code style](CodeStyle.md):

- `dc/crt0.S` sets supervisor mode with the FPU enabled (`SR.FD=0`), initializes `FPSCR` to `0x00040000` (single
  precision, round to nearest, denormal flush), clears `.bss`, sets `r15` to `__stack_top`, installs a 4 KiB aligned
  `VBR` table (`VBR+0x100` for `TRAPA` and general exceptions, `VBR+0x400` for TLB misses, `VBR+0x600` for interrupts,
  all using SH-4 Bank 1 scratch registers), unblocks synchronous exceptions and calls `main`.
- `dc/dc.ld` links the program at `0x8C010000` in P1 cached main RAM, reserves a 64 KiB stack (`0x8CFE0000..0x8CFF0000`)
  and reserves the top 64 KiB (`0x8CFF0000..0x8CFFFFFF`, accessed via P2 uncached `0xACFF0000..0xACFFFFFF`) for the
  `AMBRLOG1` RAM ring buffer.
- `dc/platform_dc.c` drives the SH-4 SCIF serial port (57600 8N1) and the `AMBRLOG1` RAM ring buffer, formatting
  canonical Amberlith JSONL note, case, skip and summary lines plus `AMBERLITH DONE`.

The build names itself from `VERSION` and git as the other frontends do ([Versions](Versions.md)), with
`AMBERLITH_VERSION`, `AMBERLITH_BUILD` and `AMBERLITH_HASH`.

### Run it

- On a console: sent over a coders' cable or broadband adapter with `dc-tool` (`dc-tool -x build-dc/amberlith.elf`), or
  loaded as `1ST_READ.BIN` at `0x8C010000` from a bootable image.
- In an emulator: load `build-dc/amberlith.elf` or `build-dc/amberlith.bin` at `0x8C010000` and capture either the SCIF
  serial output or the 64 KiB `AMBRLOG1` RAM ring at physical `0x0CFF0000` (`0xACFF0000`).

No interactive screens: the run starts automatically, sets the PowerVR2 border colour (`PVR_VO_BORDER_COL`) to green
(`0x0000C800`) on zero failures or red (`0x00C80000`) on any failure, and halts in `sleep`.

### What it runs

Seven standalone hardware suites (54 cases total), each checked against the SH7750/SH7091 and Dreamcast hardware
specifications:

| Suite | File | Cases | What it checks |
|---|---|--:|---|
| `dc_cpu` | `dc/dc_cpu.c` | 14 | `MUL.L`, `DMULU.L`, `DMULS.L`, `MAC.L` post-increment accumulate, `DIV0U`/`DIV1`, `SHAD`/`SHLD`, `SWAP.B`/`SWAP.W`, `XTRCT`, `TAS.B` on P2 RAM, P1/P2 RAM aliasing with `OCBI`, 32-byte Store Queue burst (`QACR0`/`QACR1` + `PREF`), `TRAPA #0x2A` exception delivery (`EXPEVT=0x160`, `TRA`), and TMU0 countdown and underflow flag |
| `dc_fpu` | `dc/dc_fpu.c` | 10 | Single-precision arithmetic, `FMAC`, `FSQRT`, double-precision mode (`FPSCR.PR=1`) `FADD`/`FMUL`, `FRCHG` dual-bank isolation, `FIPR` 4D dot product, `FTRV` 4x4 matrix-vector transform, `FSRRA` reciprocal square root (bound), `FSCA` sine/cosine at 90 degrees (bound), and `FPSCR.DN=1` denormal flush |
| `dc_mmu` | `dc/dc_mmu.c` | 6 | `TTB`/`PTEH`/`PTEL` register R/W, `LDTLB` and `MMUCR.TI` UTLB invalidation, 4 KiB P0 virtual translation R/W, ASID isolation on a shared VPN, shared page (`SH=1`) access across ASIDs, and unmapped read TLB miss delivery to `VBR+0x400` (`EXPEVT=0x040`, `TEA`) |
| `dc_pvr` | `dc/dc_pvr.c` | 8 | PowerVR2 CLX2 hardware ID (`0x17FD11DB`), 64-bit VRAM R/W, 32-bit vs 64-bit VRAM bank interleave, Palette RAM, Fog table, border colour register, NTSC SPG scanline progression, and Tile Accelerator (TA) opaque list submission via Store Queues (`SB_ISTNRM` bit 7) |
| `dc_aica` | `dc/dc_aica.c` | 6 | 2 MiB AICA Sound RAM R/W, channel 0 `SA`/`LSA`/`LEA` registers, Timer A and Timer B overflow and IRQ-clear flags, RTC consistent read, and ARM7DI sound coprocessor boot and shared-RAM write from `0x00000000` |
| `dc_maple` | `dc/dc_maple.c` | 5 | Holly Maple Bus register setup, software-triggered DMA completion and `SB_ISTNRM` bit 12, Port A `DEVINFO` response, Port D multi-port query, and Port A `GETCOND` controller query (skipped when no controller is attached) |
| `dc_gdrom` | `dc/dc_gdrom.c` | 5 | G1 bus unlock and GD-ROM DMA register R/W, ATA status readiness (`BSY=0`), ATA PIO byte-count register R/W, and GD-ROM SPI packet commands `REQ_STAT` (`0x10`) and `REQ_MODE` (`0x11`) over PIO |

### Memory layout

| P1 Address | P2 Uncached | Size | Purpose |
|---|---|--:|---|
| `0x8C000000` | `0xAC000000` | 64 KiB | BIOS syscall table and IP.BIN work area |
| `0x8C010000` | `0xAC010000` | ~15.8 MiB | Program `.text`, 4 KiB aligned `.vbr`, `.rodata`, `.data`, `.bss` |
| `0x8CFE0000` | `0xACFE0000` | 64 KiB | Main stack (`r15` starts at `0x8CFF0000`) |
| `0x8CFF0000` | `0xACFF0000` | 64 KiB | `AMBRLOG1` JSONL RAM ring buffer |

## Where it leaves its report

Every JSONL line and the trailing `AMBERLITH DONE` line go to two places at once:

1. **SH-4 SCIF serial port** (`0xFFE80000`, 57600 bps, 8N1, LF line endings): readable over a Dreamcast coders' cable or
   any emulator's SCIF UART log. TX waits on `SCFSR2.TDFE` with a bounded spin limit so minimal emulators that do not
   model FIFO status never hang.
2. **Uncached P2 RAM ring buffer** (`0xACFF0000`, physical `0x0CFF0000`, 64 KiB): uses Amberlith's `AMBRLOG1` 16-byte
   header (`"AMBRLOG1"`, little-endian `uint32_t` write offset, `uint8_t` wrapped flag, three zero bytes) followed by
   65,520 bytes of ring data, matching the GBA and Mega Drive frontends.
