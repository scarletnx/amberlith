#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs a console's own test suite under an emulator and judges each program by what the console printed for it
(docs/Autotests.md): ps2autotests, ps3autotests and pspautotests, each at the commit this tool pins, and the Game
Boy's mooneye-test-suite, blargg, dmg-acid2 and cgb-acid2, as c-sp's game-boy-test-roms release this tool pins by its SHA-256
builds them, and the NES's AccuracyCoin and christopherpow's nes-test-roms, at the commits it pins. Nothing of a suite is copied into Amberlith: the
suite is cloned at its pin or the release fetched and checked (or read from --suite-dir, which must be at the pin,
or be the release's zip), and only its results are written.

    tools/autotests.py SUITE --emulator TEMPLATE [--suite-dir DIR] [--programs DIR] [--only PREFIX ...]
                       [--output-prefix TEXT] [--model MODEL] [--screen-file NAME] [--memory-prefix TEXT]
                       [--seconds SECONDS] [--timeout SECONDS] [--work DIR] [--report FILE]
                       [--recomp FILE --build-commit SHA ...]

SUITE is ps2autotests, ps3autotests, pspautotests, mooneye-test-suite, blargg, dmg-acid2, cgb-acid2, accuracycoin
or nes-test-roms. TEMPLATE
is the emulator's command line, run with no shell, its words formatted with {program} (the program's absolute path),
{tty} (a file the emulator writes the guest's console output to), {root} (an empty folder for the guest's files),
{work} (the program's own folder under --work), {serial} (a file the emulator writes the bytes the Game Boy's link
port sends to), {screen} (the file it writes its last picture to, --screen-file in {work}), {seconds} and {frames}
(how long the Game Boy or NES program runs, in seconds and in frames of 59.73 a second, the NES's 60.10) and {pad}
(AccuracyCoin's: a pad script in xspe's form that presses Start). Each program's output is taken where its suite's
own runner takes it: the emulator's standard output, the {tty} file, or the file the program writes (ps3autotests'
output.txt, in its /app_home: a ps3autotests program runs from a copy of its folder at {root}/app_home, the files it
reads beside it, as the PS3's /app_home is the program's own folder); with --output-prefix, an emulator that prints
the guest's console among its own lines (xspe's "tty: ") gives the lines that start with it, without it. Everything
the emulator printed is kept in the program's folder under --work, as emulator.log. The output is compared with the
program's .expected as that runner does: text, with CRLF read as LF; ps2autotests' output runs from its "-- TEST
BEGIN" line to its "-- TEST END" line, as gentest.py cuts what the loader printed around it; pspautotests' blank
lines at the end are not counted, as PPSSPP's headless compares it (headless/Compare.cpp), so a last line is the
same with or without its newline (31 of its .expected files end without one). A program's line is a
pass when the two are the same, a fail with the first line that differs when they are not, and a crash with the
reason when the emulator did not start, ended with an error or a signal before the program finished, or was stopped
at --timeout (default 60): never a skip.

A few programs print what no machine is asked to give: bytes the console's stack or firmware held, a race the
console's timing decided. Those differences are listed (KNOWN, from KNOWN_FROM) by line and by the part of the line
they are in; a program whose every difference is one of them is a fail that says so ("known", with the reason and
where it is documented), and one with any other difference is a plain fail naming the first of those.

--report writes Amberlith's report lines (docs/Report.md), one case a program, its suite the SUITE, its name the
program's path in the suite, judged exactly against the console's own output ("expected_from":"console"), then the
summary, whose "known" counts the known failures among the failed. --recomp writes the run as recomp-run/1 for
RecompReady, with --project (default xspe), --build-kind (main, pr, nightly or release; default main),
--build-commit, --pr, --tag, --machine-key, --machine-kind (default pc) and --machine-cpu describing the emulator's
build and the machine.

Each suite holds its programs beside their .expected (ps2autotests' an .elf for the EE or an .irx for the IOP);
--programs takes them from another folder laid out as the suite's tests/, as one built from its sources would be.

The Game Boy's suites are judged by what their authors checked on the consoles, for the --model the emulator is
(default dmg: a DMG of SoC revision A, B or C). A mooneye-test-suite program (acceptance/, emulator-only/, misc/)
whose name gives other models (mooneye's naming: boot_regs-sgb, di_timing-GS) is left out, as is a blargg program with
no screen for the model; the line on stderr counts them. A mooneye program passes when the link port sends
03 05 08 0D 15 22 (B, C, D, E, H, L at its end), fails on 42 42 42 42 42 42; the run is stopped as soon as either
came, and one with neither in mooneye's 120 seconds is a crash. A blargg, dmg-acid2 or cgb-acid2 (the Color's, --model
cgb only) program runs for the seconds
c-sp gives it, and its last picture ({screen}: a PPM or a PNG) passes when it is the console's, the release's PNG of
the model, pixel for pixel, in the release's shades (#000000, #555555, #AAAAAA, #FFFFFF for a DMG): a fail names how
many pixels differ and the first.

AccuracyCoin runs once, with Start pressed on its menu (every test), for --seconds (default 90) emulated seconds; each
of its 147 tests (its table in AccuracyCoin.asm, the DRAW screens left out) is a case judged by its result byte in
$400-$4FF, read from the emulator's lines --memory-prefix ADDRESS WORD (default "peek ", xspe's --peek): 1 passed (a
code above 0 another accepted behaviour), 2 failed with the code its README explains, 0 or 3 a crash (did not run, did
not finish). nes-test-roms runs each program that reports at $6000 (blargg's "Output at $6000"; NES_ROMS_FOLDERS)
for --seconds (default 40) and reads $6000-$60FF the same way: DE B0 61 at $6001 or it is a crash; $6000 0 a pass,
$80 (running) or $81 (asking for the reset button) a crash, anything else a fail with its text from $6004.
Exits 0 when every program passed, 1 when any did not, 2 when the suite or an option is refused."""

import argparse
import datetime
import hashlib
import json
import math
import os
import platform
import re
import shutil
import signal
import struct
import subprocess
import sys
import time
import urllib.request
import zipfile
import zlib

# Each suite: where it comes from, the commit its console results were checked at, how a program's output is taken
# and which programs its own runner runs
SUITES = {
    "ps2autotests": {
        "repo": "https://github.com/unknownbrackets/ps2autotests.git",
        "commit": "97469ffbed8631277b94e28d01dabd702aa97ef3",
        "license": "ISC",
    },
    "ps3autotests": {
        "repo": "https://github.com/RPCS3/ps3autotests.git",
        "commit": "b5cff063354cbfaa8027621f39561e4a2a1543dc",
        "license": "GPL-2.0 (only the runner here)",
    },
    "pspautotests": {
        "repo": "https://github.com/hrydgard/pspautotests.git",
        "commit": "e614d1e058b931a2a728923e71456ddf37449516",
        "license": "none (only the runner here)",
    },
    # the Game Boy's, built: the folders of one release of c-sp's collection
    "mooneye-test-suite": {"release": "gb", "folder": "mooneye-test-suite", "license": "MIT", "judge": "serial"},
    "blargg": {"release": "gb", "folder": "blargg", "license": "none (only the runner here)", "judge": "screen"},
    "dmg-acid2": {"release": "gb", "folder": "dmg-acid2", "license": "MIT", "judge": "screen"},
    "cgb-acid2": {"release": "gb", "folder": "cgb-acid2", "license": "MIT", "judge": "screen"},
    # the NES's: one program whose tests write their verdicts to its RAM
    "accuracycoin": {
        "repo": "https://github.com/100thCoin/AccuracyCoin.git",
        "commit": "a4807f1cd4d0ef47e86a599b9acc04e5d09ab1b7",
        "license": "MIT",
    },
    # the NES's blargg programs and others in christopherpow's collection, each writing its verdict at $6000
    "nes-test-roms": {
        "repo": "https://github.com/christopherpow/nes-test-roms.git",
        "commit": "95d8f621ae55cee0d09b91519a8989ae0e64753b",
        "license": "none (only the runner here)",
    },
}

# The releases the Game Boy's suites come from, pinned by the zip's SHA-256
RELEASES = {
    "gb": {
        "url": "https://github.com/c-sp/game-boy-test-roms/releases/download/v7.0/game-boy-test-roms-v7.0.zip",
        "sha256": "b9a9d7a1075aa35a3d07c07c34974048672d8520dca9e07a50178f5860c3832c",
        "version": "v7.0",
    },
}

# The models a Game Boy suite judges for (mooneye's names): what --model takes
GB_MODELS = ("dmg0", "dmg", "mgb", "sgb", "sgb2", "cgb", "agb", "ags")

# A model suffix of a mooneye program's name, its tokens one after another, and the models each names (mooneye's
# "Test naming": G dmg+mgb, S sgb+sgb2, C cgb+agb+ags, A agb+ags; dmg with its SoC revisions, 0 the first)
GB_TOKEN = re.compile(r"dmg[0ABC]*|mgb|sgb2|sgb|cgb[0ABCDE]*|agb[0ABE]*|ags|G|S|C|A")

# mooneye's own runner stops a program after 120 emulated seconds (c-sp's notes)
MOONEYE_SECONDS = 120
MOONEYE_PASS, MOONEYE_FAIL = bytes((3, 5, 8, 13, 21, 34)), bytes((0x42,) * 6)

# blargg's programs: their path in the folder, and per model the emulated seconds each needs and the console's screen
# (c-sp's game-boy-test-roms-howto.md, the DMG-C and CGB-E columns)
BLARGG = (
    ("cpu_instrs/cpu_instrs", {"dmg": (55, "cpu_instrs/cpu_instrs-dmg-cgb.png"),
                                "cgb": (31, "cpu_instrs/cpu_instrs-dmg-cgb.png")}),
    ("dmg_sound/dmg_sound", {"dmg": (36, "dmg_sound/dmg_sound-dmg.png")}),
    ("cgb_sound/cgb_sound", {"cgb": (37, "cgb_sound/cgb_sound-cgb.png")}),
    ("halt_bug", {"dmg": (2, "halt_bug-dmg-cgb.png"), "cgb": (2, "halt_bug-dmg-cgb.png")}),
    ("instr_timing/instr_timing", {"dmg": (1, "instr_timing/instr_timing-dmg-cgb.png"),
                                    "cgb": (1, "instr_timing/instr_timing-dmg-cgb.png")}),
    ("interrupt_time/interrupt_time", {"dmg": (2, "interrupt_time/interrupt_time-dmg.png"),
                                        "cgb": (2, "interrupt_time/interrupt_time-cgb.png")}),
    ("mem_timing/mem_timing", {"dmg": (3, "mem_timing/mem_timing-dmg-cgb.png"),
                                "cgb": (3, "mem_timing/mem_timing-dmg-cgb.png")}),
    ("mem_timing-2/mem_timing", {"dmg": (4, "mem_timing-2/mem_timing-dmg-cgb.png"),
                                  "cgb": (4, "mem_timing-2/mem_timing-dmg-cgb.png")}),
    ("oam_bug/oam_bug", {"dmg": (21, "oam_bug/oam_bug-dmg.png")}),
)

# dmg-acid2 ends on LD B,B within a second; its screen per model
ACID2 = ("dmg-acid2", {"dmg": (2, "dmg-acid2-dmg.png"), "cgb": (2, "dmg-acid2-cgb.png")})
# cgb-acid2 is the Color's, a .gbc; its screen is the CGB's, each 5-bit component as (c << 3) | (c >> 2) (its README)
CGB_ACID2 = ("cgb-acid2", {"cgb": (2, "cgb-acid2.png")})

GB_FPS = 59.7275

# AccuracyCoin (its README, "Navigating the menus"): Start on the first page's index runs every test; each writes one
# byte at its result address in $400-$4FF, bits 0-1 the verdict (1 passed, 2 failed, 3 still running) and bits 2-7
# the code (a failure's error, a pass's other accepted behaviour); the five DRAW screens keep theirs at $3FF
NES_FPS = 60.0988
# on an emulator that runs all 147 tests to a verdict (xspe's NES), the last ones give theirs about 70 emulated
# seconds in; 90 leaves room
ACCURACYCOIN_SECONDS = 90
ACCURACYCOIN_PAD = "60 press start\n70 release start\n"
# blargg's NES programs (their readme.txt, "Output at $6000"): $6001-$6003 hold DE B0 61 once the program writes
# there; $6000 is $80 while it runs, $81 when it asks for the reset button, else its result, 0 passed; its text,
# zero-terminated, from $6004. The folders whose programs report so, each program a case; the MMC3's 6-MMC3_alt
# tests the MMC3A, which no iNES mapper 4 image names, and is left out, as are mmc3_test (mmc3_test_2 is its later
# form) and the folders that only draw
NES_ROMS_FOLDERS = ("instr_test-v5", "instr_misc", "instr_timing", "cpu_dummy_writes", "cpu_exec_space",
                    "cpu_interrupts_v2", "apu_test", "ppu_vbl_nmi", "mmc3_test_2", "oam_read", "oam_stress",
                    "ppu_open_bus", "ppu_read_buffer", "sprdma_and_dmc_dma")
NES_ROMS_LEFT_OUT = ("mmc3_test_2/rom_singles/6-MMC3_alt",)
NES_ROMS_SECONDS = 40
BLARGG_NES_MAGIC = b"\xde\xb0\x61"
# the words its table's tblf1 and tblf2 entries print for these strings
ACCURACYCOIN_WORDS = {"str_Indirect": "indirect", "str_ZeroPage": "zero page", "str_Absolute": "absolute",
                      "str_Immediate": "immediate"}

# ps3autotests' run-tests.py: the programs it runs, each with where its output goes (the ones it leaves out, it says
# why: too long, or a wrong .expected); and two RSX programs it does not list, whose console output the suite holds,
# as xspe's own run of the suite takes them (KNOWN_FROM)
PS3_PROGRAMS = (
    ("tests/cpu/basic", "tty"),
    ("tests/cpu/ppu_branch", "file"),
    ("tests/cpu/ppu_float_arithmetic", "file"),
    ("tests/cpu/ppu_float_compare", "file"),
    ("tests/cpu/ppu_float_conversion", "file"),
    ("tests/cpu/ppu_float_load", "file"),
    ("tests/cpu/ppu_float_store", "file"),
    ("tests/cpu/ppu_integer_arithmetic", "file"),
    ("tests/cpu/ppu_integer_compare", "file"),
    ("tests/cpu/ppu_integer_logical", "file"),
    ("tests/cpu/ppu_integer_rotate", "file"),
    ("tests/cpu/ppu_integer_shift", "file"),
    ("tests/cpu/ppu_vector_integer_arithmetic", "file"),
    ("tests/lv2/sys_event_flag", "tty"),
    ("tests/lv2/sys_process", "tty"),
    ("tests/lv2/sys_semaphore", "tty"),
    ("tests/rsx/methods_pfifo_puller", "file"),
    ("tests/rsx/methods_sce_driver", "file"),
)

PS2_BEGIN, PS2_END = "-- TEST BEGIN", "-- TEST END"

# Where the known differences below are documented: xspe registers these programs as failures it expects, each with
# its reason, at this commit of its main
KNOWN_FROM = "scarletnx/xspe tests/sys/ps3/auto/tests.cmake at 7250ce7b"

# A float result printed as %016llX over a 4-byte float: its high word is the float, its low word whatever the stack
# held past it
FLOAT_LOW_WORD = r"-> [0-9A-F]{8}([0-9A-F]{8}) \["

# Per suite and program: where a known difference may be, each a line range (from 1, both ends in) and a pattern
# whose first group is the part of such a line that may differ (None: the whole line), and why
KNOWN = {
    "ps3autotests": {
        # The lines its ITERATE1F, 2F and 3F blocks print, 20 or 400 a block, counted from its source
        "cpu/ppu_float_arithmetic": {
            "where": tuple((lo, hi, FLOAT_LOW_WORD) for lo, hi in (
                (801, 1600), (2401, 3200), (4001, 4800), (5601, 6400), (6441, 6520), (8161, 8960), (9761, 10560),
                (11361, 12160), (12961, 13760))),
            "why": "a single-precision result is printed as a u64 read over the 4-byte float, whose low word is what "
                   "the console's stack held there (words its firmware left)",
        },
        "cpu/ppu_float_conversion": {
            "where": tuple((lo, hi, FLOAT_LOW_WORD) for lo, hi in (
                (41, 80), (121, 160), (201, 240), (281, 320), (361, 400), (441, 480))),
            "why": "a single-precision result is printed as a u64 read over the 4-byte float, whose low word is what "
                   "the console's stack held there (words its firmware left)",
        },
        # 17> and 18>: the count of SYS_FS_FD_OBJECT, the 16th; line 27: the PARAM.SFO bytes
        "lv2/sys_process": {
            "where": ((20, 21, r"^1[78]>(?: \d+){15} (\d+)"), (27, 27, None)),
            "why": "the console still counts a file descriptor object after fclose, and gives 64 undocumented bytes "
                   "for _sys_process_get_paramsfo",
        },
        # The four reads of the flip status at 0x1100: its top hex digit, which holds the queued bit
        "rsx/methods_sce_driver": {
            "where": tuple((n, n, r"^Flip Status \[DRIVER_INFO @ 0x1100\]: 0x([0-9A-F])") for n in (78, 94, 111, 127)),
            "why": "the console's vblank on head 1 raced the test and cleared the queued bit before the read (timing)",
        },
    },
}


class Refused(Exception):
    pass


def git(args, cwd=None):
    return subprocess.run(["git", *args], cwd=cwd, check=True, capture_output=True, text=True).stdout.strip()


def release_dir(name, given, cache):
    """the suite's folder in its release, unpacked under CACHE from GIVEN (the release's zip) or from a download, the
    zip's SHA-256 the pin's"""
    release = RELEASES[SUITES[name]["release"]]
    zname = os.path.basename(release["url"])
    zpath = given or os.path.join(cache, zname)
    if given and not os.path.isfile(given):
        raise Refused(f"--suite-dir {given} is no file: {name} takes the release's zip, {zname}")
    if not given and not os.path.isfile(zpath):
        os.makedirs(cache, exist_ok=True)
        with urllib.request.urlopen(release["url"], timeout=120) as r, open(zpath + ".part", "wb") as f:
            shutil.copyfileobj(r, f)
        os.replace(zpath + ".part", zpath)
    with open(zpath, "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    if digest != release["sha256"]:
        raise Refused(f"{zpath} has SHA-256 {digest[:16]}..., not the pinned release's {release['sha256'][:16]}...")
    where = os.path.join(cache, zname[: -len(".zip")])
    if not os.path.isdir(os.path.join(where, SUITES[name]["folder"])):
        with zipfile.ZipFile(zpath) as z:
            z.extractall(where)
    folder = os.path.join(where, SUITES[name]["folder"])
    if not os.path.isdir(folder):
        raise Refused(f"the release {zname} holds no {SUITES[name]['folder']}/ folder")
    return folder


def plain(words):
    """a title as plain words, to match the README's headings with the table's names: lower case, without the words
    the two spell differently ("addressing", "wraparound", "apu"), "registers" as "regs", no space before a comma"""
    w = re.sub(r"\b(addressing|wraparound|apu)\b", "", words.lower()).replace("registers", "regs")
    return re.sub(r"\s+,", ",", re.sub(r"\s+", " ", w)).strip()


def accuracycoin_tests(root):
    """-> (the case's name, its result address, {error code: the README's sentence}) for each of AccuracyCoin's tests,
    from its table in AccuracyCoin.asm (TestPages:) and the error codes in its README; the DRAW screens left out"""
    with open(os.path.join(root, "AccuracyCoin.asm"), encoding="latin-1") as f:
        asm = f.read()
    with open(os.path.join(root, "README.md"), encoding="utf-8") as f:
        readme = f.read()
    where = {m.group(1): int(m.group(2), 16) for m in re.finditer(r"^(result_\w+)\s*=\s*\$([0-9A-Fa-f]+)", asm, re.M)}
    # the README's error codes, by its page and its test's heading, both as plain words
    sections, page_of, codes = [], "", None
    for line in readme.split("\n"):
        m = re.match(r"^## Pages? [^:]*:\s*(.*?)\s*$", line)
        if m:
            page_of = plain(m.group(1))
            continue
        m = re.match(r"^### (.*?)\s*$", line)
        if m:
            codes = {}
            sections.append((page_of, plain(m.group(1)), codes))
            continue
        m = re.match(r"^\s+([0-9A-F]):\s*(.*?)\s*$", line)
        if m and codes is not None:
            codes[int(m.group(1), 16)] = m.group(2)

    def sentences(page, name):
        page, name = plain(page), plain(name)
        if page.startswith("unofficial"):
            return next((c for p, h, c in sections if p.startswith("unofficial") and h.startswith("unofficial")), {})
        return next((c for p, h, c in sections if (p, h) == (page, name)),
                    next((c for p, h, c in sections if h == name), {}))
    start = re.search(r"^TestPages:", asm, re.M)
    if not start:
        raise Refused(f"{root}/AccuracyCoin.asm has no TestPages: label, where its table of tests is")
    out, page, prefix = [], None, ""
    for line in asm[start.end() :].split("\n"):
        s = line.strip()
        if re.match(r"^Suite_\w+:", s):
            page, prefix = None, ""
        elif re.match(r"^\.byte\s+str_UnofficialInstructions\b", s):
            prefix = "Unofficial Instructions: "
        elif page is None and re.match(r'^\.byte\s+"([^"]*)",\s*\$FF', s):
            page = prefix + re.match(r'^\.byte\s+"([^"]*)"', s).group(1)
        elif page and re.match(r"^(table|tblf1|tblf2)\s", s):
            args = re.findall(r'\s*("[^"]*"|[^,"]+?)\s*(?:,|$)', s.split(None, 1)[1].split(";")[0])
            words = [a.strip('"') if a.startswith('"') else ACCURACYCOIN_WORDS.get(a, a) for a in args[:-3]]
            name = " ".join(words[0].split())
            if len(words) > 1:
                name += " " + words[1] + "".join(words[2:])
            address = where.get(args[-2])
            if address is None:
                raise Refused(f"AccuracyCoin.asm's test {name!r} keeps its result at {args[-2]}, which it never sets")
            if address >> 8 == 4:
                out.append((f"{page}/{name}", address, sentences(page, name)))
        elif re.match(r"^[A-Za-z_]\w*:", s) and out:
            break
    return out


def memory_bytes(data, prefix):
    """{address: byte} from the emulator's lines PREFIX ADDRESS WORD (hex), each word four bytes from ADDRESS, the
    lowest first"""
    got = {}
    for line in text(data).split("\n"):
        if line.startswith(prefix):
            parts = line[len(prefix) :].split()
            if len(parts) >= 2 and all(re.fullmatch(r"[0-9A-Fa-f]+", p) for p in parts[:2]):
                address, word = int(parts[0], 16), int(parts[1], 16)
                for i in range(4):
                    got[address + i] = (word >> (8 * i)) & 0xFF
    return got


def run_nes_6000(program, seconds, template, work, limit, prefix):
    """-> (result, detail, None) for one blargg NES program: its run, then its verdict at $6000 from the memory the
    emulator printed (lines PREFIX ADDRESS WORD)"""
    os.makedirs(work, exist_ok=True)
    fill = dict(program=program, work=work, tty=os.path.join(work, "tty.log"), root=os.path.join(work, "root"),
                seconds=seconds, frames=math.ceil(seconds * NES_FPS), pad="")
    os.makedirs(fill["root"], exist_ok=True)
    words = [w.format(**fill) for w in template]
    try:
        proc = subprocess.Popen(words, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=work,
                                start_new_session=True)
        try:
            stdout, _ = proc.communicate(timeout=limit)
        except subprocess.TimeoutExpired:
            os.killpg(proc.pid, signal.SIGKILL)
            proc.communicate()
            return "crash", f"stopped at the time limit of {limit} s", None
    except OSError as error:
        return "crash", f"the emulator did not start: {error}", None
    with open(os.path.join(work, "emulator.log"), "wb") as f:
        f.write(stdout)
    if proc.returncode < 0:
        return "crash", f"the emulator ended on signal {-proc.returncode}", None
    if proc.returncode != 0:
        return "crash", f"the emulator exited {proc.returncode}", None
    memory = memory_bytes(stdout, prefix)
    sign = bytes(memory.get(0x6001 + i, 0) for i in range(3))
    if sign != BLARGG_NES_MAGIC:
        return "crash", (f"no verdict: $6001-$6003 hold {sign.hex(' ').upper()}, not DE B0 61"
                         if all(0x6001 + i in memory for i in range(3)) else
                         f"the emulator printed no bytes at $6001-$6003 (lines {prefix!r}ADDRESS WORD)"), None
    words_at = bytearray()
    for a in range(0x6004, 0x6100):
        if memory.get(a, 0) == 0:
            break
        words_at.append(memory[a])
    said = " / ".join(line.strip() for line in words_at.decode("ascii", "replace").split("\n") if line.strip())
    status = memory.get(0x6000, 0)
    if status == 0x80:
        return "crash", f"it did not finish in {seconds:g} s (status $80): {said}", None
    if status == 0x81:
        return "crash", f"it asks for the reset button (status $81), which this runner does not press: {said}", None
    if status == 0:
        return "pass", "", None
    return "fail", f"status ${status:02X}: {said}", None


def run_accuracycoin(root, template, work, limit, prefix, seconds):
    """-> (case, result, detail, None) for each AccuracyCoin test: one run of the program with Start pressed, then
    each test's result byte from the memory the emulator printed"""
    tests = accuracycoin_tests(root)
    os.makedirs(work, exist_ok=True)
    pad = os.path.join(work, "start.pad")
    with open(pad, "w") as f:
        f.write(ACCURACYCOIN_PAD)
    fill = dict(program=os.path.join(root, "AccuracyCoin.nes"), pad=pad, work=work, tty=os.path.join(work, "tty.log"),
                root=os.path.join(work, "root"), seconds=seconds, frames=math.ceil(seconds * NES_FPS))
    os.makedirs(fill["root"], exist_ok=True)
    words = [w.format(**fill) for w in template]
    reason = None
    try:
        proc = subprocess.Popen(words, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=work,
                                start_new_session=True)
        try:
            stdout, _ = proc.communicate(timeout=limit)
        except subprocess.TimeoutExpired:
            os.killpg(proc.pid, signal.SIGKILL)
            stdout, _ = proc.communicate()
            reason = f"stopped at the time limit of {limit} s"
        with open(os.path.join(work, "emulator.log"), "wb") as f:
            f.write(stdout)
        if reason is None and proc.returncode < 0:
            reason = f"the emulator ended on signal {-proc.returncode}"
        elif reason is None and proc.returncode != 0:
            reason = f"the emulator exited {proc.returncode}"
    except OSError as error:
        stdout, reason = b"", f"the emulator did not start: {error}"
    if reason:
        return [(name, "crash", reason, None) for name, _, _ in tests]
    memory = memory_bytes(stdout, prefix)
    out = []
    for name, address, sentences in tests:
        v = memory.get(address)
        if v is None:
            out.append((name, "crash", f"the emulator printed no byte at ${address:04X} (lines {prefix!r}ADDRESS WORD)",
                        None))
        elif v == 0:
            out.append((name, "crash", f"it did not run: its result at ${address:04X} is 00", None))
        elif v == 0xFF or v & 3 == 3:
            out.append((name, "crash", f"it did not finish: its result at ${address:04X} is {v:02X}", None))
        elif v & 1:
            out.append((name, "pass", f"by its accepted behaviour {v >> 2:X}" if v >> 2 else "", None))
        else:
            code = v >> 2
            words = sentences.get(code)
            out.append((name, "fail", f"error {code:X}: {words}" if words else
                        f"error {code:X} (its README gives no sentence for it)", None))
    return out


def suite_version(name):
    """the suite's pin as a report names it: the commit's first 12 digits, or the release's tag"""
    if "release" in SUITES[name]:
        return RELEASES[SUITES[name]["release"]]["version"]
    return SUITES[name]["commit"][:12]


def gb_models(stem):
    """the models a mooneye program's name says it passes on (its last "-" part, mooneye's naming), or None for all"""
    if "-" not in stem:
        return None
    suffix = stem.rsplit("-", 1)[1]
    tokens = GB_TOKEN.findall(suffix)
    if "".join(tokens) != suffix:
        return None
    models = set()
    for t in tokens:
        if t == "G":
            models |= {"dmg0", "dmg", "mgb"}
        elif t == "S":
            models |= {"sgb", "sgb2"}
        elif t == "C":
            models |= {"cgb", "agb", "ags"}
        elif t == "A":
            models |= {"agb", "ags"}
        elif t.startswith("dmg"):
            revs = t[3:]
            if not revs or "0" in revs:
                models.add("dmg0")
            if not revs or set(revs) & set("ABC"):
                models.add("dmg")
        elif t.startswith("cgb"):
            models.add("cgb")
        elif t.startswith("agb"):
            models.add("agb")
        else:
            models.add(t)
    return models


def suite_dir(name, given, cache):
    """the suite's checkout at its pin: GIVEN, which must be at it, or a clone of it under CACHE"""
    if "release" in SUITES[name]:
        return release_dir(name, given, cache)
    pin = SUITES[name]["commit"]
    where = given or os.path.join(cache, name)
    if not given and not os.path.isdir(os.path.join(where, ".git")):
        os.makedirs(cache, exist_ok=True)
        subprocess.run(["git", "clone", "-q", SUITES[name]["repo"], where], check=True,
                       env={**os.environ, "GIT_TERMINAL_PROMPT": "0"})
    if not given:
        git(["checkout", "-q", pin], cwd=where)
    head = git(["rev-parse", "HEAD"], cwd=where)
    if not head.startswith(pin) and not pin.startswith(head):
        raise Refused(f"{where} is at {head[:12]}, not {name}'s pin {pin[:12]}")
    return where


def programs(name, root, built, model="dmg"):
    """-> ((the program's name in the suite, its file, its .expected or the console's screen, where its output goes,
    the emulated seconds it runs or None) for each program its runner runs, how many were left out for another model)"""
    out, other = [], 0
    if name == "mooneye-test-suite":
        for top in ("acceptance", "emulator-only", "misc"):
            for dirpath, dirs, files in sorted(os.walk(os.path.join(root, top))):
                dirs.sort()
                for f in sorted(files):
                    if f.endswith(".gb"):
                        rel = os.path.relpath(os.path.join(dirpath, f[: -len(".gb")]), root)
                        models = gb_models(f[: -len(".gb")])
                        if models is not None and model not in models:
                            other += 1
                            continue
                        out.append((rel, os.path.join(root, rel + ".gb"), None, "serial", MOONEYE_SECONDS))
        return out, other
    if name == "accuracycoin":
        return [("AccuracyCoin", os.path.join(root, "AccuracyCoin.nes"), None, "memory", ACCURACYCOIN_SECONDS)], 0
    if name == "nes-test-roms":
        for folder in NES_ROMS_FOLDERS:
            for dirpath, dirs, files in sorted(os.walk(os.path.join(root, folder))):
                dirs.sort()
                for f in sorted(files):
                    rel = os.path.relpath(os.path.join(dirpath, f[: -len(".nes")]), root)
                    if f.endswith(".nes") and rel not in NES_ROMS_LEFT_OUT:
                        out.append((rel, os.path.join(root, rel + ".nes"), None, "nes-6000", NES_ROMS_SECONDS))
        return out, 0
    if name == "cgb-acid2":
        rel, per = CGB_ACID2
        if model not in per:
            return [], 1
        seconds, screen = per[model]
        return [(rel, os.path.join(root, rel + ".gbc"), os.path.join(root, screen), "screen", seconds)], 0
    if name in ("blargg", "dmg-acid2"):
        for rel, per in (BLARGG if name == "blargg" else (ACID2,)):
            if model not in per:
                other += 1
                continue
            seconds, screen = per[model]
            out.append((rel, os.path.join(root, rel + ".gb"), os.path.join(root, screen), "screen", seconds))
        return out, other
    if name == "ps3autotests":
        for folder, where in PS3_PROGRAMS:
            base = os.path.join(root, folder, os.path.basename(folder))
            exe = base + ".ppu.self" if os.path.isfile(base + ".ppu.self") else base + ".ppu.elf"
            out.append((folder[len("tests/"):], exe, base + ".expected", where, None))
    elif name == "pspautotests":
        tests = os.path.join(root, "tests")
        for dirpath, _, files in sorted(os.walk(tests)):
            for f in sorted(files):
                if f.endswith(".expected"):
                    stem = os.path.join(dirpath, f[: -len(".expected")])
                    rel = os.path.relpath(stem, tests)
                    out.append((rel, stem + ".prx", stem + ".expected", "stdout", None))
    else:
        tests = os.path.join(root, "tests")
        for dirpath, _, files in sorted(os.walk(tests)):
            for f in sorted(files):
                if f.endswith(".expected"):
                    stem = os.path.join(dirpath, f[: -len(".expected")])
                    rel = os.path.relpath(stem, tests)
                    base = os.path.join(built, rel) if built else stem
                    exe = base + ".irx" if os.path.isfile(base + ".irx") else base + ".elf"
                    out.append((rel, exe, stem + ".expected", "stdout", None))
    return out, other


def text(data):
    """output as its suite's runner reads it: text, CRLF as LF"""
    return data.replace(b"\r\n", b"\n").decode("utf-8", "replace")


def first_difference(got, want):
    """the first line where GOT and WANT part, as one sentence"""
    a, b = got.split("\n"), want.split("\n")
    for i in range(max(len(a), len(b))):
        x = a[i] if i < len(a) else None
        y = b[i] if i < len(b) else None
        if x != y:
            if x is None:
                return f"the output ends at line {i + 1}, where the console printed {y[:120]!r}"
            if y is None:
                return f"line {i + 1} is {x[:120]!r}, past the end of what the console printed"
            return f"line {i + 1} is {x[:120]!r}, the console printed {y[:120]!r}"
    return "the outputs are the same"


def known_differences(got, want, known):
    """-> (how many lines differ, the first difference KNOWN does not explain, or None)"""
    a, b = got.split("\n"), want.split("\n")
    if len(a) != len(b):
        return 0, first_difference(got, want)

    def masked(part, line):
        m = re.search(part, line)
        return line[: m.start(1)] + line[m.end(1) :] if m else None

    count = 0
    for i, (x, y) in enumerate(zip(a, b)):
        if x == y:
            continue
        count += 1
        parts = [part for lo, hi, part in known["where"] if lo <= i + 1 <= hi]
        if not parts or (parts[0] and (masked(parts[0], x) is None or masked(parts[0], x) != masked(parts[0], y))):
            return count, f"line {i + 1} is {x[:120]!r}, the console printed {y[:120]!r}"
    return count, None


def guest_lines(data, prefix):
    """the lines of DATA that start with PREFIX, without it: the guest's console among an emulator's own lines"""
    keep = [line[len(prefix) :] for line in text(data).split("\n") if line.startswith(prefix)]
    return ("\n".join(keep) + "\n").encode() if keep else b""


def read_png(data):
    """-> (width, height, pixels) of a PNG with no interlace, 1 to 8 bits a sample"""
    pos, idat, plte, head = 8, b"", b"", None
    while pos + 8 <= len(data):
        n, kind = struct.unpack(">I4s", data[pos : pos + 8])
        body = data[pos + 8 : pos + 8 + n]
        pos += 12 + n
        if kind == b"IHDR":
            head = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            plte = body
        elif kind == b"IDAT":
            idat += body
        elif kind == b"IEND":
            break
    if head is None:
        raise ValueError("a PNG with no IHDR")
    w, h, depth, ctype, _, _, interlace = head
    if interlace or depth > 8 or ctype not in (0, 2, 3, 4, 6):
        raise ValueError(f"a PNG of colour type {ctype}, {depth} bits, interlace {interlace}: not read here")
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    step = max(1, channels * depth // 8)
    stride = (w * channels * depth + 7) // 8
    raw, prev, at, pixels = zlib.decompress(idat), bytearray(stride), 0, []
    for _ in range(h):
        kind, line = raw[at], bytearray(raw[at + 1 : at + 1 + stride])
        at += 1 + stride
        for x in range(stride):
            a, b = line[x - step] if x >= step else 0, prev[x]
            c = prev[x - step] if x >= step else 0
            if kind == 1:
                line[x] = (line[x] + a) & 255
            elif kind == 2:
                line[x] = (line[x] + b) & 255
            elif kind == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif kind == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        prev = line
        for x in range(w):
            if depth == 8:
                px = line[x * channels : (x + 1) * channels]
                v = px[0]
            else:
                per, mask = 8 // depth, (1 << depth) - 1
                v = (line[x // per] >> (8 - depth * (x % per + 1))) & mask
                px = None
            if ctype == 3:
                pixels.append(tuple(plte[3 * v : 3 * v + 3]))
            elif ctype in (0, 4):
                g = v if depth == 8 else v * 255 // ((1 << depth) - 1)
                pixels.append((g, g, g))
            else:
                pixels.append(tuple(px[:3]))
    return w, h, pixels


def read_image(path):
    """-> (width, height, the (r, g, b) pixels row by row) of a PPM (P6, 255 a channel) or a PNG"""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] == b"\x89PNG\r\n\x1a\n":
        return read_png(data)
    if data[:2] != b"P6":
        raise ValueError("neither a PPM (P6) nor a PNG")
    fields, pos = [], 2
    while len(fields) < 3:
        while data[pos : pos + 1].isspace():
            pos += 1
        if data[pos : pos + 1] == b"#":
            pos = data.index(b"\n", pos) + 1
            continue
        start = pos
        while pos < len(data) and not data[pos : pos + 1].isspace():
            pos += 1
        fields.append(int(data[start:pos]))
    w, h, top = fields
    if top != 255:
        raise ValueError(f"a PPM of {top} a channel, not 255")
    px = data[pos + 1 : pos + 1 + 3 * w * h]
    if len(px) < 3 * w * h:
        raise ValueError(f"a {w}x{h} PPM of {len(px)} bytes of pixels, not {3 * w * h}")
    return w, h, [tuple(px[i : i + 3]) for i in range(0, 3 * w * h, 3)]


def screen_difference(got, want):
    """None when the picture at GOT is the console's at WANT pixel for pixel, else what differs"""
    gw, gh, gp = read_image(got)
    ww, wh, wp = read_image(want)
    if (gw, gh) != (ww, wh):
        return f"the screen is {gw}x{gh}, the console's {ww}x{wh}"
    differ = [i for i, (a, b) in enumerate(zip(gp, wp)) if a != b]
    if not differ:
        return None
    i = differ[0]
    return (f"{len(differ)} of {ww * wh} pixels differ from the console's screen, the first at ({i % ww}, {i // ww}):"
            f" #{gp[i][0]:02X}{gp[i][1]:02X}{gp[i][2]:02X}, the console's #{wp[i][0]:02X}{wp[i][1]:02X}{wp[i][2]:02X}")


def run_gb(program, screen_want, where, seconds, template, work, limit, screen_name):
    """-> (result, detail, None) for one Game Boy program: by the bytes its link port sent (stopped once its verdict
    came) or by its last picture against the console's"""
    if not os.path.isfile(program):
        return "crash", f"no program at {program}", None
    os.makedirs(work, exist_ok=True)
    root = os.path.join(work, "root")
    os.makedirs(root, exist_ok=True)
    serial, screen = os.path.join(work, "serial.bin"), os.path.join(work, screen_name)
    fill = dict(program=os.path.abspath(program), tty=os.path.join(work, "tty.log"), root=root, work=work,
                serial=serial, screen=screen, seconds=seconds, frames=math.ceil(seconds * GB_FPS))
    words = [w.format(**fill) for w in template]
    log = open(os.path.join(work, "emulator.log"), "wb")
    try:
        proc = subprocess.Popen(words, stdout=log, stderr=subprocess.STDOUT, cwd=work, start_new_session=True)
    except OSError as error:
        log.close()
        return "crash", f"the emulator did not start: {error}", None
    deadline, verdict = time.monotonic() + limit, None
    while True:
        try:
            proc.wait(timeout=0.1)
            break
        except subprocess.TimeoutExpired:
            pass
        if where == "serial" and os.path.isfile(serial):
            with open(serial, "rb") as f:
                sent = f.read()
            if MOONEYE_PASS in sent or MOONEYE_FAIL in sent:
                verdict = sent
                os.killpg(proc.pid, signal.SIGKILL)
                proc.wait()
                break
        if time.monotonic() > deadline:
            os.killpg(proc.pid, signal.SIGKILL)
            proc.wait()
            log.close()
            return "crash", f"stopped at the time limit of {limit} s", None
    log.close()
    if verdict is None and proc.returncode < 0:
        return "crash", f"the emulator ended on signal {-proc.returncode}", None
    if where == "serial":
        sent = verdict
        if sent is None:
            sent = b""
            if os.path.isfile(serial):
                with open(serial, "rb") as f:
                    sent = f.read()
        good, bad = sent.find(MOONEYE_PASS), sent.find(MOONEYE_FAIL)
        if good >= 0 and (bad < 0 or good < bad):
            return "pass", "", None
        if bad >= 0:
            return ("fail", "the link port sent 42 42 42 42 42 42: an assertion failed (the program's screen says "
                    "which)", None)
        return "crash", (f"the link port sent {len(sent)} bytes ({sent[:12].hex(' ') or 'none'}) and no verdict in"
                         f" {seconds} s (exit {proc.returncode})"), None
    if proc.returncode != 0:
        return "crash", f"the emulator exited {proc.returncode}", None
    if not os.path.isfile(screen):
        return "crash", f"the emulator left no screen at {screen} (exit 0)", None
    try:
        differ = screen_difference(screen, screen_want)
    except (ValueError, OSError, zlib.error, struct.error, IndexError) as error:
        return "crash", f"the screen {screen} cannot be read: {error}", None
    return ("pass", "", None) if differ is None else ("fail", differ, None)


def run_one(name, rel, program, expected, where, template, work, seconds, prefix=None):
    """-> (result, detail, known) for one program, KNOWN the documented reason for a known failure, else None"""
    if not os.path.isfile(program):
        return "crash", f"no program at {program}", None
    os.makedirs(work, exist_ok=True)
    tty, root = os.path.join(work, "tty.log"), os.path.join(work, "root")
    os.makedirs(root, exist_ok=True)
    if name == "ps3autotests":
        home = os.path.join(root, "app_home")
        shutil.copytree(os.path.dirname(program), home)
        program = os.path.join(home, os.path.basename(program))
    words = [w.format(program=os.path.abspath(program), tty=tty, root=root, work=work) for w in template]
    try:
        proc = subprocess.Popen(words, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=work,
                                start_new_session=True)
    except OSError as error:
        return "crash", f"the emulator did not start: {error}", None
    log = os.path.join(work, "emulator.log")
    try:
        stdout, _ = proc.communicate(timeout=seconds)
    except subprocess.TimeoutExpired:
        os.killpg(proc.pid, signal.SIGKILL)
        stdout, _ = proc.communicate()
        with open(log, "wb") as f:
            f.write(stdout)
        return "crash", f"stopped at the time limit of {seconds} s", None
    with open(log, "wb") as f:
        f.write(stdout)
    if proc.returncode < 0:
        return "crash", f"the emulator ended on signal {-proc.returncode}", None
    if where == "tty":
        if not os.path.isfile(tty):
            return "crash", f"the emulator wrote no console output to {tty} (exit {proc.returncode})", None
        with open(tty, "rb") as f:
            got = f.read()
    elif where == "file":
        output = os.path.join(root, "app_home", "output.txt")
        if not os.path.isfile(output):
            return "crash", f"the program wrote no {output} (exit {proc.returncode})", None
        with open(output, "rb") as f:
            got = f.read()
    else:
        got = stdout
    if prefix:
        got = guest_lines(got, prefix)
    with open(expected, "rb") as f:
        want = text(f.read())
    got_text = text(got)
    if name == "ps2autotests":
        if PS2_END not in got_text:
            return "crash", f"the program's output has no {PS2_END!r} line (exit {proc.returncode})", None
        # from the begin line to the end line, as gentest.py cuts the loader's lines around them
        end = got_text.find("\n", got_text.index(PS2_END))
        got_text = got_text[: end + 1] if end >= 0 else got_text + "\n"
        begin = got_text.find(PS2_BEGIN)
        got_text = got_text[begin:] if begin >= 0 else got_text
        want = want if want.endswith("\n") else want + "\n"
    if name == "pspautotests":
        # the blank lines at the end not counted, as PPSSPP's headless compares this suite
        got_text, want = got_text.rstrip("\n") + "\n", want.rstrip("\n") + "\n"
    if got_text == want:
        return "pass", "", None
    if proc.returncode != 0:
        return "crash", f"the emulator exited {proc.returncode}; {first_difference(got_text, want)}", None
    known = KNOWN.get(name, {}).get(rel)
    if known:
        count, other = known_differences(got_text, want, known)
        if other is None:
            return "fail", f"{count} lines differ, each only as documented: {first_difference(got_text, want)}", \
                known["why"]
        return "fail", f"{other} (a difference the documented ones do not explain)", None
    return "fail", first_difference(got_text, want), None


def report_lines(name, results):
    lines = []
    for rel, result, detail, known in results:
        case = {"type": "case", "suite": name, "name": rel, "tier": "exact", "expected_from": "console",
                "result": result, "detail": detail}
        if known:
            case.update(known=known, known_from=KNOWN_FROM)
        lines.append(json.dumps(case, separators=(",", ":")))
    count = {r: sum(1 for _, x, _, _ in results if x == r) for r in ("pass", "fail", "crash")}
    lines.append(json.dumps({"type": "summary", "passed": count["pass"], "failed": count["fail"], "skipped": 0,
                             "crashed": count["crash"], "known": sum(1 for *_, k in results if k)},
                            separators=(",", ":")))
    return lines


def recomp_run(name, results, args, started, seconds):
    build = {"kind": args.build_kind, "commit": args.build_commit}
    if args.build_kind == "pr":
        build["pr"] = args.pr
    if args.build_kind in ("nightly", "release"):
        build["tag"] = args.tag
    machine = {"kind": args.machine_kind, "os": {"Linux": "linux", "FreeBSD": "freebsd", "Darwin": "macos",
                                                  "Windows": "windows"}.get(platform.system(), "other"),
               "cpu": args.machine_cpu or platform.processor() or platform.machine()}
    if args.machine_key:
        machine["key"] = args.machine_key
    return {
        "format": "recomp-run/1",
        "id": f"{name}-{args.build_commit[:12]}-{started.strftime('%Y%m%d%H%M%S')}",
        "project": args.project,
        "kind": "suite",
        "build": build,
        "machine": machine,
        "ran_at": started.strftime("%Y-%m-%dT%H:%M:%SZ"),
        "seconds": round(seconds, 1),
        "outcome": "finished",
        "suite": {"name": name, "version": suite_version(name),
                  "cases": [{"suite": name, "name": rel, "result": result} for rel, result, _, _ in results]},
    }


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("suite", choices=sorted(SUITES))
    parser.add_argument("--emulator", required=True, help="the emulator's command line, one string, split on spaces")
    parser.add_argument("--suite-dir", help="the suite's checkout, at its pin (default: a clone under --work)")
    parser.add_argument("--programs", help="the programs from this folder, laid out as the suite's tests/")
    parser.add_argument("--only", nargs="*", default=[], help="only the programs whose name starts so")
    parser.add_argument("--output-prefix", help="the guest's lines are the emulator's that start with this")
    parser.add_argument("--model", choices=GB_MODELS,
                        help="the Game Boy the emulator is, for the Game Boy's suites (default dmg: SoC A, B or C)")
    parser.add_argument("--memory-prefix", default="peek ",
                        help="AccuracyCoin and nes-test-roms: the emulator's memory lines, PREFIX ADDRESS WORD "
                             "(default 'peek ')")
    parser.add_argument("--seconds", type=float,
                        help="the emulated seconds each Game Boy or NES program runs, in place of the suite's own")
    parser.add_argument("--screen-file", default="screen.ppm",
                        help="the file in the program's folder the emulator leaves its last picture in ({screen})")
    parser.add_argument("--timeout", type=float, default=60.0)
    parser.add_argument("--work", default="autotests-work", help="each program's folder, and the clones")
    parser.add_argument("--report", help="where the report lines go (standard output without it)")
    parser.add_argument("--recomp", help="where the recomp-run/1 file goes")
    parser.add_argument("--project", default="xspe")
    parser.add_argument("--build-kind", default="main", choices=("main", "pr", "nightly", "release"))
    parser.add_argument("--build-commit")
    parser.add_argument("--pr", type=int)
    parser.add_argument("--tag")
    parser.add_argument("--machine-key")
    parser.add_argument("--machine-kind", default="pc", choices=("pc", "handheld", "console"))
    parser.add_argument("--machine-cpu")
    args = parser.parse_args(argv)
    # the emulator runs in each program's folder: the paths it is given must not hang on this one
    args.work = os.path.abspath(args.work)
    try:
        if args.timeout <= 0:
            raise Refused(f"--timeout {args.timeout} is no time: it takes seconds above 0")
        if args.seconds is not None and args.seconds <= 0:
            raise Refused(f"--seconds {args.seconds} is no time: it takes seconds above 0")
        if args.seconds is not None and "release" not in SUITES[args.suite] and args.suite not in ("accuracycoin",
                                                                                                   "nes-test-roms"):
            raise Refused(f"--seconds is for the Game Boy's suites, accuracycoin and nes-test-roms, not {args.suite}")
        if args.recomp and not args.build_commit:
            raise Refused("--recomp needs --build-commit, the emulator's commit the run judges")
        if args.build_kind == "pr" and args.pr is None:
            raise Refused("--build-kind pr needs --pr, the pull request's number")
        if args.build_kind in ("nightly", "release") and not args.tag:
            raise Refused(f"--build-kind {args.build_kind} needs --tag")
        gb = "release" in SUITES[args.suite]
        if args.model and not gb:
            raise Refused(f"--model {args.model} is a Game Boy's, and {args.suite} is not a Game Boy suite")
        if os.path.basename(args.screen_file) != args.screen_file:
            raise Refused(f"--screen-file {args.screen_file} is not a file name in the program's folder")
        model = args.model or "dmg"
        root = suite_dir(args.suite, args.suite_dir, os.path.join(args.work, "suites"))
        progs, other = programs(args.suite, root, args.programs, model)
    except (Refused, subprocess.CalledProcessError, OSError) as error:
        print(f"autotests: {error}", file=sys.stderr)
        return 2
    # --only picks programs, or AccuracyCoin's tests within its one program
    progs = [p for p in progs if p[3] == "memory" or not args.only or any(p[0].startswith(o) for o in args.only)]
    if not progs:
        print(f"autotests: no program of {args.suite} at {root} starts with {' or '.join(args.only)}"
              if args.only else
              f"autotests: the {other} programs of {args.suite} are for other models than {model}: none runs"
              if other else f"autotests: {root} holds no program of {args.suite}", file=sys.stderr)
        return 2
    if other:
        print(f"autotests: {other} programs of {args.suite} are for other models than {model}: left out",
              file=sys.stderr)
    template = args.emulator.split()
    started, t0 = datetime.datetime.now(datetime.timezone.utc), time.monotonic()
    results = []
    for rel, exe, expected, where, seconds in progs:
        seconds = args.seconds or seconds
        work = os.path.join(args.work, "runs", args.suite, rel)
        if os.path.isdir(work):
            shutil.rmtree(work)
        if where == "memory":
            try:
                cases = run_accuracycoin(root, template, work, args.timeout, args.memory_prefix, seconds)
            except (Refused, OSError) as error:
                print(f"autotests: {error}", file=sys.stderr)
                return 2
            for case, result, detail, known in cases:
                if not args.only or any(case.startswith(o) for o in args.only):
                    results.append((case, result, detail, known))
                    print(f"autotests: {case}: {result}{': ' + detail if detail else ''}", file=sys.stderr)
            continue
        if where == "nes-6000":
            result, detail, known = run_nes_6000(exe, seconds, template, work, args.timeout, args.memory_prefix)
        elif gb:
            result, detail, known = run_gb(exe, expected, where, seconds, template, work, args.timeout,
                                           args.screen_file)
        else:
            result, detail, known = run_one(args.suite, rel, exe, expected, where, template, work, args.timeout,
                                            args.output_prefix)
        results.append((rel, result, detail, known))
        print(f"autotests: {rel}: {result}{' (known)' if known else ''}{': ' + detail if detail else ''}",
              file=sys.stderr)
    lines = report_lines(args.suite, results)
    if args.report:
        with open(args.report, "w") as f:
            f.write("".join(line + "\n" for line in lines))
    else:
        sys.stdout.write("".join(line + "\n" for line in lines))
    if args.recomp:
        with open(args.recomp, "w") as f:
            json.dump(recomp_run(args.suite, results, args, started, time.monotonic() - t0), f, indent=1)
    return 0 if all(r == "pass" for _, r, _, _ in results) else 1


if __name__ == "__main__":
    sys.exit(main())
