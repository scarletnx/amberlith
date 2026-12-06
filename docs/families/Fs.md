# The fs family

The fs family reads the memory card through FsFile, as a game reads its files: one IFile::Read
with an offset each time, which is the command an emulator serves and where it does its seek.

<!-- counts: family fs -->
| Suite | Cases | With a judge | Console | Driver | Reference | Emulator | Spec | Without one | Not yet known |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| fs | 15 | 13 | 0 | 0 | 0 | 0 | 13 | 2 | 0 |
| **All** | **15** | **13** | **0** | **0** | **0** | **0** | **13** | **2** | **0** |
<!-- /counts -->

- **fs**: a 64 MiB file and 256 small ones are written on the first pass; then
  sequential reads of 512 bytes, 4 KiB, 64 KiB, 1 MiB and 16 MiB, 4096 random 4 KiB reads at
  aligned and at odd offsets, 64 KiB reads backwards, 4096 reads of the same 4 KiB, and the small
  files opened, read and closed. Every byte is checked against the pattern, so a fast wrong read
  fails; the times are the point. Seek costs show as the difference between the patterns. Three
  cases pin the edges: a read past the end returns only what is there, one at the end returns no
  bytes, one of no bytes returns none. The host's page cache stays warm after the first pass:
  nothing here empties it, since that takes root. On the fork on RADV (25 September) a read costs
  about 8.5 us whatever its place, so the service path, not the host's seek, is where time goes.

In [hooks mode](../Hooks.md) the same cases read through nn::fs::ReadFile, the card mounted through
nn::fs::MountSdCard.

## ps1cd

The PS1's CD-ROM controller, driven through its four registers at 1F801800h as a program without the BIOS's or an
SDK's CD functions drives it (`ps1/ps1cd/`, the PS1's EXE only): each command waits for BUSYSTS to clear, the
program reads HINTSTS for the interrupt that answers it and acknowledges it through HCLRCTL, with the CD-ROM's line
masked in I_MASK so no handler of the BIOS takes it first; I_MASK, HINTMSK and root counter 2's mode, which times the
waits at an eighth of the CPU clock, are put back after. The answers are psx-spx's "CDROM Drive": its command summary,
"Init" ("abort all commands"), the "BUSYSTS flag" (a Pause and a Setmode after its first response both execute; a
Setmode after Stop's first response drops Stop's second), and its measured response timings. A game read its TOC one
entry off, then a file's size from the wrong sector, when a machine delivered these interrupts out of turn
(xspe#324).

| case | does | passes when |
|---|---|---|
| GetStat | GetStat | INT3, one byte |
| Init's order | Init | INT3, then INT2 |
| GetTN | GetTN on Amberlith's disc | INT3: tracks 01h to 01h |
| GetTD | GetTD of track 1 | INT3: 00:02 |
| single-speed rate | ReadN at 00:02:16 at single speed, 30 sectors after the first | 75 a second, within 1% |
| double-speed rate | the same at double speed | 150 a second, within 1% |
| Pause's time | Pause during a double-speed read | INT3, then INT2 865823 to 1160962 cycles after it |
| Init after Pause | Pause during a read, then Init | Pause's INT3, Init's INT3 and INT2, then no interrupt past Pause's slowest INT2 |
| Pause, then Setmode | Pause during a read, then Setmode | one INT3 and one INT2, in either order, then none |
| Stop, then Setmode | Stop during a single-speed read, then Setmode | Stop's INT3, Setmode's INT3, then no interrupt past Stop's slowest INT2 |

Sectors' INT1s that come on the way are acknowledged and passed over; a case that needs a read fails when the read
never delivers its first sector. Pause's measured second response, 010477Ah to 011B302h cycles at double speed, does
not say whether it counts from the command or from its first response, which comes up to 0003115Bh after it, so the
case takes the range both readings allow, 865823 to 1160962 cycles from the INT3. The suite's lines say `spec`; no
console has run it yet. GetTN probes the disc first: a drive that answers INT5, as with no disc, has every case but
GetStat skipped as `unavailable`, with the error it gave.

