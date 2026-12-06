# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""tools/autotests.py on suites of its own making, in git repositories pinned as the real ones are, under a fake
emulator that prints what each program file asks: a program whose output is the console's passes, CRLF read as LF;
one that differs fails with its first different line; one past its time, one whose emulator does not start, one with
no output file and a PS2 program with no end line are crashes, never skips; ps2autotests' output is read up to its
"-- TEST END" line; a ps3autotests program runs from a copy of its folder as /app_home and reads the files beside
it; a known difference makes a fail that says so, and any other difference beside it a plain fail; the report lines,
the summary and the recomp-run/1 file say the same; a checkout at another commit and --recomp without a commit are
refused. The Game Boy's suites, from a release zip of the test's making pinned by its hash: a model's name in a mooneye
program's name picks the programs a model runs; the link port's Fibonacci bytes pass, its six 42s fail, neither is a
crash, and a run is stopped as soon as its verdict came; a blargg or dmg-acid2 program's last picture passes only
when it is the console's, a PPM against PNGs of 2-bit grey and of RGB with their rows filtered, and fails naming how
many pixels differ and the first; a zip of another hash, --model on another suite and a folder for the zip are
refused. AccuracyCoin, in a repository of the test's making: its table read from the .asm (its DRAW screens left out,
its unofficial instructions named with their addressing), one run with Start pressed, each test judged by its result
byte in the memory the emulator printed: a pass, a pass by another accepted behaviour, a fail with the README's
sentence for its error, a test that did not run or did not finish, or had no byte printed, a crash; an emulator that
failed makes every test a crash."""

import hashlib
import importlib.util
import io
import json
import os
import struct
import subprocess
import sys
import tempfile
import time
import unittest
import zipfile
import zlib
from contextlib import redirect_stderr, redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
SPEC = importlib.util.spec_from_file_location("autotests", os.path.join(HERE, "autotests.py"))
tool = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(tool)

# The fake emulator: its program is JSON saying what to print to standard output, the tty file and output.txt (in
# the program's own folder, as a PS3 program writes /app_home/output.txt), which file beside it to print to the tty,
# how long to sleep and what to exit with
EMULATOR = r'''
import json, os, sys, time
program, tty, root = sys.argv[1:4]
p = json.load(open(program))
time.sleep(p.get("sleep", 0))
if "tty" in p:
    open(tty, "w", newline="").write(p["tty"])
if "read" in p:
    open(tty, "w", newline="").write(open(os.path.join(os.path.dirname(program), p["read"])).read())
if "file" in p:
    open(os.path.join(os.path.dirname(program), "output.txt"), "w", newline="").write(p["file"])
sys.stdout.write(p.get("stdout", ""))
sys.exit(p.get("exit", 0))
'''


# The fake Game Boy emulator: its program is JSON saying what the link port sends (hex), the last picture (width,
# height, RGB in hex) to leave at {screen}, how long to sleep after them and what to exit with; it writes the {frames}
# it was given beside the picture
GB_EMULATOR = r'''
import json, os, sys, time
program, serial, screen, frames = sys.argv[1:5]
p = json.load(open(program))
open(os.path.join(os.path.dirname(screen), "frames.txt"), "w").write(frames)
if "serial" in p:
    with open(serial, "wb") as f:
        f.write(bytes.fromhex(p["serial"]))
if "screen" in p:
    w, h, rgb = p["screen"]
    with open(screen, "wb") as f:
        f.write(b"P6\n# a comment\n%d %d\n255\n" % (w, h) + bytes.fromhex(rgb))
time.sleep(p.get("sleep", 0))
sys.exit(p.get("exit", 0))
'''

PASS, FAIL = "030508" "0d1522", "42" * 6


def png(w, h, rows, ctype, depth, filters):
    """a PNG of ROWS (each a row's bytes before its filter), each row filtered as FILTERS says (0 none, 1 Sub, 2 Up)"""
    step = max(1, {0: 1, 2: 3}[ctype] * depth // 8)
    raw, prev = b"", bytes(len(rows[0]))
    for row, kind in zip(rows, filters):
        if kind == 1:
            out = bytes((row[x] - (row[x - step] if x >= step else 0)) & 255 for x in range(len(row)))
        elif kind == 2:
            out = bytes((row[x] - prev[x]) & 255 for x in range(len(row)))
        else:
            out = row
        raw += bytes((kind,)) + out
        prev = row

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, depth, ctype, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def read_lines(path):
    with open(path) as f:
        return [json.loads(x) for x in f]


def git(cwd, *args):
    subprocess.run(["git", *args], cwd=cwd, check=True, capture_output=True,
                   env={**os.environ, "GIT_AUTHOR_NAME": "t", "GIT_AUTHOR_EMAIL": "t@t", "GIT_COMMITTER_NAME": "t",
                        "GIT_COMMITTER_EMAIL": "t@t"})


class Autotests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = self.tmp.name
        self.emulator = os.path.join(self.root, "emu.py")
        with open(self.emulator, "w") as f:
            f.write(EMULATOR)
        self.saved = {name: dict(s) for name, s in tool.SUITES.items()}
        self.saved_known = tool.KNOWN
        tool.KNOWN = {}

    def tearDown(self):
        for name, s in self.saved.items():
            tool.SUITES[name].update(s)
        tool.KNOWN = self.saved_known
        self.tmp.cleanup()

    def suite(self, name, files):
        """a git repository holding FILES ({path: text}), pinned as SUITE NAME's commit"""
        where = os.path.join(self.root, name)
        for path, text in files.items():
            full = os.path.join(where, path)
            os.makedirs(os.path.dirname(full), exist_ok=True)
            with open(full, "w", newline="") as f:
                f.write(text)
        git(where, "init", "-q")
        git(where, "add", "-A")
        git(where, "commit", "-q", "-m", "suite")
        tool.SUITES[name]["commit"] = subprocess.run(["git", "rev-parse", "HEAD"], cwd=where, check=True,
                                                     capture_output=True, text=True).stdout.strip()
        return where

    def run_tool(self, *args):
        out, err = io.StringIO(), io.StringIO()
        report = os.path.join(self.root, "report.jsonl")
        with redirect_stdout(out), redirect_stderr(err):
            code = tool.main([*args, "--work", os.path.join(self.root, "work"), "--report", report,
                              "--emulator", f"{sys.executable} {self.emulator} {{program}} {{tty}} {{root}}"])
        lines = read_lines(report) if os.path.isfile(report) else []
        return code, lines, err.getvalue()

    def ps3(self, programs, beside=None):
        files = {}
        for folder, (program, expected) in programs.items():
            base = f"tests/{folder}/{os.path.basename(folder)}"
            files[base + ".ppu.elf"] = json.dumps(program)
            files[base + ".expected"] = expected
        for path, text in (beside or {}).items():
            files[f"tests/{path}"] = text
        return self.suite("ps3autotests", files)

    def test_ps3_programs_judged_by_the_consoles_output(self):
        where = self.ps3({
            "cpu/basic": ({"tty": "hello\r\nworld\r\n"}, "hello\nworld\n"),
            "cpu/ppu_branch": ({"file": "b 1\nb 2\n"}, "b 1\nb 2\n"),
            "cpu/ppu_float_load": ({"file": "f 1\nf 3\n"}, "f 1\nf 2\n"),
        })
        code, lines, err = self.run_tool("ps3autotests", "--suite-dir", where, "--only", "cpu/basic",
                                         "cpu/ppu_branch", "cpu/ppu_float_load")
        self.assertEqual(code, 1, err)
        cases = {c["name"]: c for c in lines if c["type"] == "case"}
        self.assertEqual(cases["cpu/basic"]["result"], "pass")
        self.assertEqual(cases["cpu/ppu_branch"]["result"], "pass")
        self.assertEqual(cases["cpu/ppu_float_load"]["result"], "fail")
        self.assertEqual(cases["cpu/ppu_float_load"]["detail"], "line 2 is 'f 3', the console printed 'f 2'")
        self.assertTrue(all(c["expected_from"] == "console" and c["tier"] == "exact" for c in cases.values()))
        self.assertEqual(lines[-1], {"type": "summary", "passed": 2, "failed": 1, "skipped": 0, "crashed": 0,
                                     "known": 0})

    def test_crashes_are_never_skips(self):
        where = self.ps3({
            "cpu/basic": ({"tty": "late\n", "sleep": 5}, "late\n"),
            "cpu/ppu_branch": ({"stdout": "no file\n"}, "b\n"),
            "lv2/sys_process": ({"tty": "ok\n", "exit": 3}, "other\n"),
        })
        code, lines, err = self.run_tool("ps3autotests", "--suite-dir", where, "--timeout", "1",
                                         "--only", "cpu/basic", "cpu/ppu_branch", "lv2/sys_process")
        self.assertEqual(code, 1)
        cases = {c["name"]: c for c in lines if c["type"] == "case"}
        self.assertEqual((cases["cpu/basic"]["result"], cases["cpu/basic"]["detail"]),
                         ("crash", "stopped at the time limit of 1.0 s"))
        self.assertEqual(cases["cpu/ppu_branch"]["result"], "crash")
        self.assertRegex(cases["cpu/ppu_branch"]["detail"], r"^the program wrote no .*/app_home/output.txt \(exit 0\)$")
        with open(os.path.join(self.root, "work", "runs", "ps3autotests", "cpu", "ppu_branch", "emulator.log")) as f:
            self.assertEqual(f.read(), "no file\n")
        self.assertEqual(cases["lv2/sys_process"]["result"], "crash")
        self.assertIn("the emulator exited 3; line 1 is 'ok', the console printed 'other'",
                      cases["lv2/sys_process"]["detail"])
        self.assertEqual(lines[-1]["skipped"], 0)

    def test_the_programs_folder_is_its_app_home(self):
        where = self.ps3({"lv2/sys_process": ({"read": "PARAM.SFO"}, "the program's own file\n")},
                         beside={"lv2/sys_process/PARAM.SFO": "the program's own file\n"})
        code, lines, err = self.run_tool("ps3autotests", "--suite-dir", where, "--only", "lv2/sys_process")
        self.assertEqual((code, lines[0]["result"]), (0, "pass"), err)
        self.assertFalse(os.path.exists(os.path.join(where, "tests", "lv2", "sys_process", "output.txt")))

    def test_known_differences(self):
        want = "".join(f"fadds ([{i:02d}]) -> 3F80000070727800 [00004000 : 00000000]\n" for i in range(4))
        # lines 2 to 4 are the known ones: their low words differ, line 1's is the console's
        only_known = "".join(line if i == 0 else line.replace("70727800", "00000000")
                             for i, line in enumerate(want.splitlines(keepends=True)))
        another = only_known.replace("([03]) -> 3F800000", "([03]) -> 3F800001")
        outside = want.replace("([00]) -> 3F80000070727800", "([00]) -> 3F80000000000000")
        where = self.ps3({
            "cpu/ppu_float_arithmetic": ({"file": only_known}, want),
            "cpu/ppu_float_conversion": ({"file": another}, want),
            "cpu/ppu_float_compare": ({"file": outside}, want),
            "lv2/sys_process": ({"tty": "same\nwhatever bytes\n"}, "same\n01 00 04\n"),
        })
        reason = "the low word is the stack's"
        tool.KNOWN = {"ps3autotests": {name: {"where": ((2, 4, tool.FLOAT_LOW_WORD),), "why": reason}
                                       for name in ("cpu/ppu_float_arithmetic", "cpu/ppu_float_conversion",
                                                    "cpu/ppu_float_compare")}}
        tool.KNOWN["ps3autotests"]["lv2/sys_process"] = {"where": ((2, 2, None),), "why": "a whole line"}
        code, lines, err = self.run_tool("ps3autotests", "--suite-dir", where, "--only", "cpu/ppu_float_arithmetic",
                                         "cpu/ppu_float_conversion", "cpu/ppu_float_compare", "lv2/sys_process")
        cases = {c["name"]: c for c in lines if c["type"] == "case"}
        known = cases["cpu/ppu_float_arithmetic"]
        self.assertEqual((known["result"], known["known"], known["known_from"]), ("fail", reason, tool.KNOWN_FROM))
        self.assertEqual(known["detail"], "3 lines differ, each only as documented: line 2 is "
                                          "'fadds ([01]) -> 3F80000000000000 [00004000 : 00000000]', the console "
                                          "printed 'fadds ([01]) -> 3F80000070727800 [00004000 : 00000000]'")
        other = cases["cpu/ppu_float_conversion"]
        self.assertEqual(other["result"], "fail")
        self.assertNotIn("known", other)
        self.assertTrue(other["detail"].startswith("line 4 is 'fadds ([03]) -> 3F80000100000000"), other["detail"])
        self.assertTrue(other["detail"].endswith("(a difference the documented ones do not explain)"))
        self.assertNotIn("known", cases["cpu/ppu_float_compare"])
        self.assertTrue(cases["cpu/ppu_float_compare"]["detail"].startswith("line 1 is"))
        self.assertEqual((cases["lv2/sys_process"]["result"], cases["lv2/sys_process"]["known"]),
                         ("fail", "a whole line"))
        self.assertEqual(lines[-1], {"type": "summary", "passed": 0, "failed": 4, "skipped": 0, "crashed": 0,
                                     "known": 2})

    def test_an_emulator_that_does_not_start(self):
        where = self.ps3({"cpu/basic": ({"tty": "x\n"}, "x\n")})
        out, err = io.StringIO(), io.StringIO()
        report = os.path.join(self.root, "r.jsonl")
        with redirect_stdout(out), redirect_stderr(err):
            code = tool.main(["ps3autotests", "--suite-dir", where, "--only", "cpu/basic", "--report", report,
                              "--work", os.path.join(self.root, "w"), "--emulator", "/nonexistent/kit {program}"])
        case = read_lines(report)[0]
        self.assertEqual((code, case["result"]), (1, "crash"))
        self.assertIn("the emulator did not start", case["detail"])

    def test_ps2_output_up_to_its_end_line(self):
        where = self.suite("ps2autotests", {
            "tests/cpu/ee/alu.expected": "-- TEST BEGIN\nadd 1\n-- TEST END\n",
            "tests/cpu/ee/alu.elf": json.dumps(
                {"stdout": "loading host:alu.elf\n-- TEST BEGIN\r\nadd 1\r\n-- TEST END\r\nthe loader's own line\n"}),
            "tests/cpu/ee/branch.expected": "-- TEST BEGIN\n-- TEST END\n",
            "tests/cpu/ee/branch.elf": json.dumps({"stdout": "-- TEST BEGIN\n"}),
        })
        code, lines, err = self.run_tool("ps2autotests", "--suite-dir", where)
        cases = {c["name"]: c for c in lines if c["type"] == "case"}
        self.assertEqual(cases["cpu/ee/alu"]["result"], "pass", cases["cpu/ee/alu"]["detail"])

    def test_the_guests_lines_among_the_emulators(self):
        where = self.suite("ps2autotests", {
            "tests/cpu/ee/alu.expected": "-- TEST BEGIN\nadd 1\n-- TEST END\n",
            "tests/cpu/ee/alu.elf": json.dumps(
                {"stdout": "elf: entry 001006C8\ntty: -- TEST BEGIN\ntty: add 1\nrun: a line of its own\n"
                           "tty: -- TEST END\nrun: the program ended\n"}),
            "tests/cpu/ee/branch.expected": "-- TEST BEGIN\n-- TEST END\n",
            "tests/cpu/ee/branch.elf": json.dumps({"stdout": "-- TEST BEGIN\n-- TEST END\n"}),
        })
        code, lines, err = self.run_tool("ps2autotests", "--suite-dir", where, "--output-prefix", "tty: ")
        cases = {c["name"]: c for c in lines if c["type"] == "case"}
        self.assertEqual(cases["cpu/ee/alu"]["result"], "pass", cases["cpu/ee/alu"]["detail"])
        self.assertEqual((cases["cpu/ee/branch"]["result"], cases["cpu/ee/branch"]["detail"]),
                         ("crash", "the program's output has no '-- TEST END' line (exit 0)"))

    def test_psp_blank_lines_at_the_end_not_counted(self):
        # pspautotests as PPSSPP's headless compares it: an .expected without its last newline, and output with a
        # blank line more at its end, pass; a blank line inside still counts, and the other suites stay exact
        where = self.suite("pspautotests", {
            "tests/cpu/icache/icache.expected": "1\n2",
            "tests/cpu/icache/icache.prx": json.dumps({"stdout": "tty: 1\ntty: 2\n"}),
            "tests/cpu/lsu/lsu.expected": "a\n",
            "tests/cpu/lsu/lsu.prx": json.dumps({"stdout": "tty: a\ntty: \n"}),
            "tests/cpu/fpu/fpu.expected": "a\nb\n",
            "tests/cpu/fpu/fpu.prx": json.dumps({"stdout": "tty: a\ntty: \ntty: b\n"}),
        })
        code, lines, err = self.run_tool("pspautotests", "--suite-dir", where, "--output-prefix", "tty: ")
        cases = {c["name"]: c for c in lines if c["type"] == "case"}
        self.assertEqual(cases["cpu/icache/icache"]["result"], "pass", cases["cpu/icache/icache"]["detail"])
        self.assertEqual(cases["cpu/lsu/lsu"]["result"], "pass", cases["cpu/lsu/lsu"]["detail"])
        self.assertEqual((cases["cpu/fpu/fpu"]["result"], cases["cpu/fpu/fpu"]["detail"]),
                         ("fail", "line 2 is '', the console printed 'b'"))
        where = self.ps3({"cpu/basic": ({"tty": "x\n\n"}, "x\n")})
        code, lines, err = self.run_tool("ps3autotests", "--suite-dir", where, "--only", "cpu/basic")
        self.assertEqual([c["result"] for c in lines if c["type"] == "case"], ["fail"])

    def test_the_recomp_run(self):
        where = self.ps3({"cpu/basic": ({"tty": "x\n"}, "x\n")})
        recomp = os.path.join(self.root, "run.json")
        code, lines, err = self.run_tool("ps3autotests", "--suite-dir", where, "--only", "cpu/basic",
                                         "--recomp", recomp, "--build-commit", "0123456789abcdef",
                                         "--machine-key", "lane")
        with open(recomp) as f:
            run = json.load(f)
        self.assertEqual(code, 0, err)
        self.assertEqual((run["format"], run["kind"], run["project"], run["outcome"]),
                         ("recomp-run/1", "suite", "xspe", "finished"))
        self.assertEqual(run["build"], {"kind": "main", "commit": "0123456789abcdef"})
        self.assertEqual(run["machine"]["key"], "lane")
        self.assertEqual(run["suite"]["name"], "ps3autotests")
        self.assertEqual(run["suite"]["cases"], [{"suite": "ps3autotests", "name": "cpu/basic", "result": "pass"}])

    def test_refusals(self):
        where = self.ps3({"cpu/basic": ({"tty": "x\n"}, "x\n")})
        tool.SUITES["ps3autotests"]["commit"] = "f" * 40
        code, lines, err = self.run_tool("ps3autotests", "--suite-dir", where)
        self.assertEqual(code, 2)
        self.assertIn(f"not ps3autotests's pin {'f' * 12}", err)
        code, lines, err = self.run_tool("ps2autotests", "--suite-dir", where, "--recomp", "x.json")
        self.assertEqual(code, 2)
        self.assertIn("--recomp needs --build-commit", err)


class GameBoy(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = self.tmp.name
        self.emulator = os.path.join(self.root, "gbemu.py")
        with open(self.emulator, "w") as f:
            f.write(GB_EMULATOR)
        self.saved = (dict(tool.RELEASES["gb"]), tool.BLARGG, tool.ACID2)

    def tearDown(self):
        tool.RELEASES["gb"] = self.saved[0]
        tool.BLARGG, tool.ACID2 = self.saved[1], self.saved[2]
        self.tmp.cleanup()

    def release(self, files):
        """a release zip holding FILES ({path: bytes or JSON}), pinned as the Game Boy suites' release"""
        path = os.path.join(self.root, "gb-test-roms.zip")
        with zipfile.ZipFile(path, "w") as z:
            for name, body in files.items():
                z.writestr(name, body if isinstance(body, bytes) else json.dumps(body))
        with open(path, "rb") as f:
            digest = hashlib.sha256(f.read()).hexdigest()
        tool.RELEASES["gb"] = {"url": "file://" + path, "sha256": digest, "version": "v0.1"}
        return path

    def run_tool(self, *args):
        out, err = io.StringIO(), io.StringIO()
        report = os.path.join(self.root, "report.jsonl")
        with redirect_stdout(out), redirect_stderr(err):
            code = tool.main([*args, "--work", os.path.join(self.root, "work"), "--report", report, "--emulator",
                              f"{sys.executable} {self.emulator} {{program}} {{serial}} {{screen}} {{frames}}"])
        lines = read_lines(report) if os.path.isfile(report) else []
        return code, lines, err.getvalue()

    def test_mooneye_names_give_the_models(self):
        m = tool.gb_models
        self.assertIsNone(m("add_sp_e_timing"))
        self.assertIsNone(m("oam_dma_start"))
        self.assertIsNone(m("rom_512kb"))
        self.assertEqual(m("boot_regs-dmgABC"), {"dmg"})
        self.assertEqual(m("boot_div-dmgABCmgb"), {"dmg", "mgb"})
        self.assertEqual(m("boot_hwio-dmg0"), {"dmg0"})
        self.assertEqual(m("di_timing-GS"), {"dmg0", "dmg", "mgb", "sgb", "sgb2"})
        self.assertEqual(m("boot_div-S"), {"sgb", "sgb2"})
        self.assertEqual(m("boot_regs-sgb2"), {"sgb2"})
        self.assertEqual(m("boot_div-cgbABCDE"), {"cgb"})
        self.assertEqual(m("boot_regs-A"), {"agb", "ags"})
        self.assertEqual(m("boot_hwio-C"), {"cgb", "agb", "ags"})
        self.assertIsNone(m("multicart_rom_8Mb"))

    def test_mooneye_judged_by_its_link_port(self):
        self.release({
            "mooneye-test-suite/acceptance/good.gb": {"serial": "00" + PASS},
            "mooneye-test-suite/acceptance/bad.gb": {"serial": FAIL},
            "mooneye-test-suite/acceptance/quiet.gb": {"serial": "0102"},
            "mooneye-test-suite/acceptance/late.gb": {"serial": PASS, "sleep": 30},
            "mooneye-test-suite/acceptance/boot_regs-sgb.gb": {"serial": PASS},
            "mooneye-test-suite/acceptance/timer/di_timing-GS.gb": {"serial": PASS},
            "mooneye-test-suite/misc/boot_div-dmg0.gb": {"serial": PASS},
            "mooneye-test-suite/manual-only/sprite_priority.gb": {"serial": PASS},
        })
        t0 = time.monotonic()
        code, lines, err = self.run_tool("mooneye-test-suite", "--timeout", "20")
        self.assertLess(time.monotonic() - t0, 15, "the late program was not stopped at its verdict")
        self.assertEqual(code, 1, err)
        cases = {c["name"]: c for c in lines if c["type"] == "case"}
        self.assertEqual(sorted(cases), ["acceptance/bad", "acceptance/good", "acceptance/late", "acceptance/quiet",
                                         "acceptance/timer/di_timing-GS"])
        self.assertEqual(cases["acceptance/good"]["result"], "pass")
        self.assertEqual(cases["acceptance/late"]["result"], "pass")
        self.assertEqual(cases["acceptance/timer/di_timing-GS"]["result"], "pass")
        self.assertEqual((cases["acceptance/bad"]["result"], cases["acceptance/bad"]["detail"]),
                         ("fail", "the link port sent 42 42 42 42 42 42: an assertion failed (the program's screen "
                                  "says which)"))
        self.assertEqual((cases["acceptance/quiet"]["result"], cases["acceptance/quiet"]["detail"]),
                         ("crash", "the link port sent 2 bytes (01 02) and no verdict in 120 s (exit 0)"))
        self.assertIn("autotests: 2 programs of mooneye-test-suite are for other models than dmg: left out", err)
        with open(os.path.join(self.root, "work", "runs", "mooneye-test-suite", "acceptance", "good",
                               "frames.txt")) as f:
            self.assertEqual(f.read(), "7168")
        self.assertEqual(lines[-1], {"type": "summary", "passed": 3, "failed": 1, "skipped": 0, "crashed": 1,
                                     "known": 0})
        code, lines, err = self.run_tool("mooneye-test-suite", "--model", "dmg0", "--only", "misc/", "acceptance/t")
        self.assertEqual((code, [c["name"] for c in lines if c["type"] == "case"]),
                         (0, ["acceptance/timer/di_timing-GS", "misc/boot_div-dmg0"]), err)

    def test_screens_judged_against_the_consoles(self):
        grey = [0x00, 0x55, 0xAA, 0xFF]
        # 4 x 2: the first row the four shades, the second the other way round
        rgb_rows = [bytes(v for g in grey for v in (g, g, g)), bytes(v for g in grey[::-1] for v in (g, g, g))]
        screen = (4, 2, b"".join(rgb_rows).hex())
        other = (4, 2, (b"\x00" * 3 + b"\xAA" * 3 + rgb_rows[0][6:] + rgb_rows[1]).hex())
        tool.BLARGG = (("halt_bug", {"dmg": (2, "halt_bug-dmg-cgb.png")}),
                       ("mem_timing/mem_timing", {"dmg": (3, "mem_timing/mem_timing-dmg-cgb.png")}),
                       ("oam_bug/oam_bug", {"dmg": (1, "oam_bug/oam_bug-dmg.png")}),
                       ("cgb_sound/cgb_sound", {"cgb": (37, "cgb_sound/cgb_sound-cgb.png")}))
        tool.ACID2 = ("dmg-acid2", {"dmg": (2, "dmg-acid2-dmg.png")})
        rgb_png = png(4, 2, rgb_rows, 2, 8, (1, 2))
        grey_png = png(4, 2, [bytes((0b00011011,)), bytes((0b11100100,))], 0, 2, (0, 0))
        self.release({
            "blargg/halt_bug.gb": {"screen": screen},
            "blargg/halt_bug-dmg-cgb.png": rgb_png,
            "blargg/mem_timing/mem_timing.gb": {"screen": other},
            "blargg/mem_timing/mem_timing-dmg-cgb.png": rgb_png,
            "blargg/oam_bug/oam_bug.gb": {},
            "blargg/oam_bug/oam_bug-dmg.png": rgb_png,
            "blargg/cgb_sound/cgb_sound.gb": {"screen": screen},
            "dmg-acid2/dmg-acid2.gb": {"screen": screen},
            "dmg-acid2/dmg-acid2-dmg.png": grey_png,
        })
        code, lines, err = self.run_tool("blargg")
        self.assertEqual(code, 1, err)
        cases = {c["name"]: c for c in lines if c["type"] == "case"}
        self.assertEqual(cases["halt_bug"]["result"], "pass", cases["halt_bug"]["detail"])
        self.assertEqual((cases["mem_timing/mem_timing"]["result"], cases["mem_timing/mem_timing"]["detail"]),
                         ("fail", "1 of 8 pixels differ from the console's screen, the first at (1, 0): #AAAAAA, "
                                  "the console's #555555"))
        self.assertEqual(cases["oam_bug/oam_bug"]["result"], "crash")
        self.assertRegex(cases["oam_bug/oam_bug"]["detail"],
                         r"^the emulator left no screen at .*/screen\.ppm \(exit 0\)$")
        self.assertNotIn("cgb_sound/cgb_sound", cases)
        self.assertIn("autotests: 1 programs of blargg are for other models than dmg: left out", err)
        with open(os.path.join(self.root, "work", "runs", "blargg", "halt_bug", "frames.txt")) as f:
            self.assertEqual(f.read(), "120")
        code, lines, err = self.run_tool("dmg-acid2")
        self.assertEqual((code, lines[0]["result"]), (0, "pass"), err)

    def test_cgb_acid2_on_the_color_alone(self):
        rows = [bytes((0xFF, 0x00, 0x00, 0x00, 0x84, 0xFF)), bytes((0x08, 0x10, 0x18, 0xFF, 0xFF, 0xFF))]
        self.release({
            "cgb-acid2/cgb-acid2.gbc": {"screen": (2, 2, b"".join(rows).hex())},
            "cgb-acid2/cgb-acid2.png": png(2, 2, rows, 2, 8, (0, 0)),
        })
        code, lines, err = self.run_tool("cgb-acid2", "--model", "cgb")
        self.assertEqual((code, [(c["name"], c["result"]) for c in lines if c["type"] == "case"]),
                         (0, [("cgb-acid2", "pass")]), err)
        code, lines, err = self.run_tool("cgb-acid2")
        self.assertEqual(code, 2)
        self.assertIn("the 1 programs of cgb-acid2 are for other models than dmg: none runs", err)

    def test_the_recomp_run_names_the_release(self):
        self.release({"mooneye-test-suite/acceptance/good.gb": {"serial": PASS}})
        recomp = os.path.join(self.root, "run.json")
        code, lines, err = self.run_tool("mooneye-test-suite", "--recomp", recomp, "--build-commit", "0123456789ab")
        with open(recomp) as f:
            run = json.load(f)
        self.assertEqual((code, run["suite"]["name"], run["suite"]["version"]), (0, "mooneye-test-suite", "v0.1"), err)

    def test_refusals(self):
        path = self.release({"mooneye-test-suite/acceptance/good.gb": {"serial": PASS}})
        tool.RELEASES["gb"]["sha256"] = "0" * 64
        code, lines, err = self.run_tool("mooneye-test-suite")
        self.assertEqual(code, 2)
        self.assertRegex(err, r"has SHA-256 [0-9a-f]{16}\.\.\., not the pinned release's 0000000000000000\.\.\.")
        code, lines, err = self.run_tool("mooneye-test-suite", "--suite-dir", self.root)
        self.assertEqual(code, 2)
        self.assertIn(f"--suite-dir {self.root} is no file: mooneye-test-suite takes the release's zip", err)
        code, lines, err = self.run_tool("ps3autotests", "--model", "dmg")
        self.assertEqual(code, 2)
        self.assertIn("--model dmg is a Game Boy's, and ps3autotests is not a Game Boy suite", err)
        code, lines, err = self.run_tool("blargg", "--suite-dir", path, "--screen-file", "../x.ppm")
        self.assertEqual(code, 2)
        self.assertIn("--screen-file ../x.ppm is not a file name in the program's folder", err)


# A fake NES emulator: its program is JSON giving the bytes at addresses (hex), which it prints with the rest of
# $400-$4FF (0) as "peek ADDRESS WORD" lines, and what to exit with; it checks the pad presses Start and leaves the
# {frames} it was given in frames.txt
NES_EMULATOR = r'''
import json, sys
program, pad, frames = sys.argv[1:4]
p = json.load(open(program))
assert "press start" in open(pad).read()
open("frames.txt", "w").write(frames)
mem = {int(a, 16): v for a, v in p.get("bytes", {}).items()}
print("run: a line of the emulator's own")
for base in range(0x400, 0x500, 4):
    w = sum(mem.get(base + i, 0) << (8 * i) for i in range(4))
    print(f"peek {base:08X} {w:08X}")
sys.exit(p.get("exit", 0))
'''

ACCURACYCOIN_ASM = """; TestPages: is searched for, so this comment names it
result_ROMnotWritable = $0405
result_RAMMirror = $0403
result_OpenBus = $0408
result_UnOp_SLO_03 = $409
result_UnOp_SLO_07 = $40A
result_Missing = $410
result_DRAW = $03FF
TestPages:
Suite_CPUBehavior:
\t.byte "CPU Behavior", $FF
\ttable "ROM is not writable",  $FF, result_ROMnotWritable, TEST_ROMnotWritable
\ttable "RAM Mirroring",        $FF, result_RAMMirror,      TEST_RamMirroring
\ttable "Open Bus",             $FF, result_OpenBus,        TEST_OpenBus
\ttable "PPU RAM",              $FF, result_DRAW,           TEST_DRAW
\t.byte $FF
Suite_UnofficialOps_SLO:
\t.byte str_UnofficialInstructions
\t.byte "SLO", $FF
\ttblf2 "$03   SLO", str_Indirect, ",X", $FF, result_UnOp_SLO_03, TEST_SLO_03
\ttblf1 "$07   SLO", str_ZeroPage,       $FF, result_UnOp_SLO_07, TEST_SLO_07
\ttable "Never set", $FF, result_Missing, TEST_Missing
\t.byte $FF
SomethingElse:
\ttable "After the table", $FF, result_RAMMirror, TEST_X
"""

ACCURACYCOIN_README = """# AccuracyCoin
## Page 1: CPU Behavior
### ROM is not Writable
  1: Writing to ROM should not overwrite the byte in ROM.
### RAM Mirroring
  1: Reading from a 13-bit mirror of an address in RAM should have the same value as the 11-bit address.
  2: Writing to a 13-bit mirror of an address in RAM should write to the 11-bit address.
## Pages 3, 4: Unofficial Instructions
### Unofficial Instructions: SLO, RLA
  0: This instruction had the wrong number of operand bytes.
  2: The A register was not the correct value after the test.
"""


class AccuracyCoin(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = self.tmp.name
        self.emulator = os.path.join(self.root, "nesemu.py")
        with open(self.emulator, "w") as f:
            f.write(NES_EMULATOR)
        self.saved = dict(tool.SUITES["accuracycoin"])

    def tearDown(self):
        tool.SUITES["accuracycoin"].update(self.saved)
        self.tmp.cleanup()

    def repo(self, program):
        where = os.path.join(self.root, "AccuracyCoin")
        os.makedirs(where)
        for name, body in (("AccuracyCoin.asm", ACCURACYCOIN_ASM), ("README.md", ACCURACYCOIN_README),
                           ("AccuracyCoin.nes", json.dumps(program))):
            with open(os.path.join(where, name), "w") as f:
                f.write(body)
        git(where, "init", "-q")
        git(where, "add", "-A")
        git(where, "commit", "-q", "-m", "suite")
        tool.SUITES["accuracycoin"]["commit"] = subprocess.run(["git", "rev-parse", "HEAD"], cwd=where, check=True,
                                                               capture_output=True, text=True).stdout.strip()
        return where

    def run_tool(self, where, *args):
        out, err = io.StringIO(), io.StringIO()
        report = os.path.join(self.root, "report.jsonl")
        with redirect_stdout(out), redirect_stderr(err):
            code = tool.main(["accuracycoin", "--suite-dir", where, *args, "--work", os.path.join(self.root, "work"),
                              "--report", report,
                              "--emulator", f"{sys.executable} {self.emulator} {{program}} {{pad}} {{frames}}"])
        lines = read_lines(report) if os.path.isfile(report) else []
        return code, lines, err.getvalue()

    def frames(self):
        with open(os.path.join(self.root, "work", "runs", "accuracycoin", "AccuracyCoin", "frames.txt")) as f:
            return f.read()

    def test_the_table_from_the_asm(self):
        where = self.repo({})
        tests = tool.accuracycoin_tests(where)
        self.assertEqual([(n, hex(a)) for n, a, _ in tests],
                         [("CPU Behavior/ROM is not writable", "0x405"), ("CPU Behavior/RAM Mirroring", "0x403"),
                          ("CPU Behavior/Open Bus", "0x408"),
                          ("Unofficial Instructions: SLO/$03 SLO indirect,X", "0x409"),
                          ("Unofficial Instructions: SLO/$07 SLO zero page", "0x40a"),
                          ("Unofficial Instructions: SLO/Never set", "0x410")])
        self.assertEqual(tests[0][2], {1: "Writing to ROM should not overwrite the byte in ROM."})
        self.assertEqual(tests[3][2][2], "The A register was not the correct value after the test.")
        self.assertEqual(tests[2][2], {})

    def test_each_test_by_its_result_byte(self):
        where = self.repo({"bytes": {"405": 1, "403": 0x0A, "408": 0x0E, "409": 0x05, "40A": 0x03}})
        code, lines, err = self.run_tool(where)
        self.assertEqual(code, 1, err)
        cases = {c["name"]: c for c in lines if c["type"] == "case"}
        self.assertEqual((cases["CPU Behavior/ROM is not writable"]["result"],
                          cases["CPU Behavior/ROM is not writable"]["detail"]), ("pass", ""))
        self.assertEqual((cases["CPU Behavior/RAM Mirroring"]["result"], cases["CPU Behavior/RAM Mirroring"]["detail"]),
                         ("fail", "error 2: Writing to a 13-bit mirror of an address in RAM should write to the 11-bit "
                                  "address."))
        self.assertEqual(cases["CPU Behavior/Open Bus"]["detail"], "error 3 (its README gives no sentence for it)")
        slo = cases["Unofficial Instructions: SLO/$03 SLO indirect,X"]
        self.assertEqual((slo["result"], slo["detail"]), ("pass", "by its accepted behaviour 1"))
        late = cases["Unofficial Instructions: SLO/$07 SLO zero page"]
        self.assertEqual((late["result"], late["detail"]), ("crash", "it did not finish: its result at $040A is 03"))
        never = cases["Unofficial Instructions: SLO/Never set"]
        self.assertEqual((never["result"], never["detail"]), ("crash", "it did not run: its result at $0410 is 00"))
        self.assertEqual(lines[-1], {"type": "summary", "passed": 2, "failed": 2, "skipped": 0, "crashed": 2,
                                     "known": 0})
        code, lines, err = self.run_tool(where, "--only", "CPU Behavior/R")
        self.assertEqual([c["name"] for c in lines if c["type"] == "case"],
                         ["CPU Behavior/ROM is not writable", "CPU Behavior/RAM Mirroring"])

    def test_its_time_reaches_the_last_tests(self):
        # the last tests give their verdict about 70 emulated seconds in: 90 s by default, 5409 frames at 60.0988
        where = self.repo({"bytes": {"405": 1}})
        self.run_tool(where)
        self.assertEqual(self.frames(), "5409")
        self.run_tool(where, "--seconds", "30")
        self.assertEqual(self.frames(), "1803")

    def test_no_memory_and_a_failed_emulator(self):
        where = self.repo({"bytes": {"405": 1}, "exit": 0})
        code, lines, err = self.run_tool(where, "--memory-prefix", "mem: ")
        self.assertEqual(lines[0]["detail"], "the emulator printed no byte at $0405 (lines 'mem: 'ADDRESS WORD)")
        where2 = os.path.join(self.root, "second")
        os.rename(where, where2)
        where = self.repo({"bytes": {"405": 1}, "exit": 4})
        code, lines, err = self.run_tool(where)
        self.assertEqual({(c["result"], c["detail"]) for c in lines if c["type"] == "case"},
                         {("crash", "the emulator exited 4")})
        code, lines, err = self.run_tool(where, "--seconds", "0")
        self.assertEqual(code, 2)
        self.assertIn("--seconds 0.0 is no time", err)


# The fake NES emulator for blargg's programs: its program is JSON giving $6000's status, whether the signature is
# written and the text; it prints the 256 bytes from $6000 as xspe's --peek does
NES_6000_EMULATOR = r'''
import json, sys
p = json.load(open(sys.argv[1]))
assert sys.argv[2].isdigit()
mem = bytearray(256)
if "status" in p:
    mem[0] = p["status"]
    if p.get("signed", True):
        mem[1:4] = bytes((0xDE, 0xB0, 0x61))
    text = p.get("text", "").encode()
    mem[4:4 + len(text)] = text
if p.get("peek", True):
    for base in range(0, 256, 4):
        print(f"peek {0x6000 + base:08X} {int.from_bytes(mem[base:base + 4], 'little'):08X}")
sys.exit(p.get("exit", 0))
'''


class NesTestRoms(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = self.tmp.name
        self.emulator = os.path.join(self.root, "nes6000.py")
        with open(self.emulator, "w") as f:
            f.write(NES_6000_EMULATOR)
        self.saved = dict(tool.SUITES["nes-test-roms"])

    def tearDown(self):
        tool.SUITES["nes-test-roms"].update(self.saved)
        self.tmp.cleanup()

    def repo(self, programs):
        where = os.path.join(self.root, "nes-test-roms")
        for rel, body in programs.items():
            os.makedirs(os.path.dirname(os.path.join(where, rel)), exist_ok=True)
            with open(os.path.join(where, rel), "w") as f:
                f.write(json.dumps(body))
        git(where, "init", "-q")
        git(where, "add", "-A")
        git(where, "commit", "-q", "-m", "suite")
        tool.SUITES["nes-test-roms"]["commit"] = subprocess.run(["git", "rev-parse", "HEAD"], cwd=where, check=True,
                                                                capture_output=True, text=True).stdout.strip()
        return where

    def run_tool(self, where, *args):
        out, err = io.StringIO(), io.StringIO()
        report = os.path.join(self.root, "report.jsonl")
        with redirect_stdout(out), redirect_stderr(err):
            code = tool.main(["nes-test-roms", "--suite-dir", where, *args, "--work", os.path.join(self.root, "work"),
                              "--report", report,
                              "--emulator", f"{sys.executable} {self.emulator} {{program}} {{frames}}"])
        lines = read_lines(report) if os.path.isfile(report) else []
        return code, lines, err.getvalue()

    def test_each_program_by_its_status_at_6000(self):
        where = self.repo({
            "instr_test-v5/official_only.nes": {"status": 0, "text": "All 16 tests passed\n"},
            "instr_test-v5/rom_singles/03-immediate.nes": {"status": 1, "text": "AB ATX #n\n\n03-immediate\nFailed\n"},
            "cpu_interrupts_v2/cpu_interrupts.nes": {"status": 0x80, "text": "running"},
            "apu_test/apu_test.nes": {"status": 0x81, "text": "Press reset"},
            "ppu_vbl_nmi/ppu_vbl_nmi.nes": {"status": 0, "signed": False},
            "mmc3_test_2/rom_singles/6-MMC3_alt.nes": {"status": 1},
            "mmc3_test/1-clocking.nes": {"status": 1},
            "oam_read/oam_read.nes": {"peek": False},
        })
        code, lines, err = self.run_tool(where)
        self.assertEqual(code, 1, err)
        cases = {c["name"]: (c["result"], c["detail"]) for c in lines if c["type"] == "case"}
        self.assertEqual(cases, {
            "instr_test-v5/official_only": ("pass", ""),
            "instr_test-v5/rom_singles/03-immediate": ("fail", "status $01: AB ATX #n / 03-immediate / Failed"),
            "cpu_interrupts_v2/cpu_interrupts": ("crash", "it did not finish in 40 s (status $80): running"),
            "apu_test/apu_test": ("crash", "it asks for the reset button (status $81), which this runner does not "
                                           "press: Press reset"),
            "ppu_vbl_nmi/ppu_vbl_nmi": ("crash", "no verdict: $6001-$6003 hold 00 00 00, not DE B0 61"),
            "oam_read/oam_read": ("crash", "the emulator printed no bytes at $6001-$6003 (lines 'peek 'ADDRESS WORD)"),
        })
        code, lines, err = self.run_tool(where, "--only", "instr_test-v5/o", "--seconds", "2")
        self.assertEqual([c["name"] for c in lines if c["type"] == "case"], ["instr_test-v5/official_only"])

    def test_a_failed_emulator(self):
        where = self.repo({"instr_misc/instr_misc.nes": {"status": 0, "exit": 3}})
        code, lines, err = self.run_tool(where)
        self.assertEqual([(c["result"], c["detail"]) for c in lines if c["type"] == "case"],
                         [("crash", "the emulator exited 3")])


if __name__ == "__main__":
    unittest.main()
