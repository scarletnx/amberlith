# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""tools/ps2-report.py: the report from xspe's output, a long line joined from its pieces of 254 bytes and one of
exactly 254 from its empty last piece, xspe's other lines left out; the same from xspe's GameCube, its UART's lines
after "exi uart: "; from a serial capture with its carriage returns; no summary, and a file with no report line,
refused by their exit codes."""

import importlib.util
import io
import os
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
SPEC = importlib.util.spec_from_file_location("ps2_report", os.path.join(HERE, "ps2-report.py"))
tool = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(tool)

NOTE = '{"type":"note","text":"Amberlith 2.0.0 (0123abc) starting"}'
LONG = '{"type":"case","suite":"libc","name":"x","detail":"' + "d" * 600 + '"}'
EXACT = '{"type":"note","text":"' + "e" * (254 - 25) + '"}'
SUMMARY = '{"type":"summary","passed":3,"failed":0,"skipped":0,"crashed":0}'
SAID = "amberlith: the IOP took no rom0:MCMAN (-200)"


def sent(line):
    """a line as platform_ps2.c sends it: pieces of 254 bytes and a shorter last one, each ending in a newline"""
    pieces = [line[i : i + 254] for i in range(0, len(line), 254)]
    if len(line) % 254 == 0:
        pieces.append("")
    return pieces


def xspe(lines, mark="tty: "):
    """xspe's output for those lines: each piece after its mark, among the kit's own lines"""
    out = ["kit: boot cdrom0:\\AMBERLITH.ELF"]
    for line in lines:
        out += [f"{mark}{piece}" for piece in sent(line)]
    return out + ["run: instructions 123, vertical blanks 4"]


class Ps2Report(unittest.TestCase):
    def test_the_exact_line_is_254_bytes(self):
        # the piece the reader joins with an empty one after it
        self.assertEqual(len(EXACT.encode()), 254)
        self.assertEqual(sent(EXACT)[-1], "")

    def run_tool(self, content):
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "in")
            with open(path, "w", newline="") as f:
                f.write(content)
            out, err = io.StringIO(), io.StringIO()
            with redirect_stdout(out), redirect_stderr(err):
                code = tool.main([path])
            return code, out.getvalue().splitlines(), err.getvalue()

    def test_xspe_output_joined_from_its_pieces(self):
        code, report, err = self.run_tool("\n".join(xspe([NOTE, SAID, LONG, EXACT, SUMMARY])) + "\n")
        self.assertEqual(code, 0, err)
        self.assertEqual(report, [NOTE, LONG, EXACT, SUMMARY])
        self.assertIn(f"sent: {SAID}", err)
        self.assertNotIn("run: instructions", err)

    def test_xspe_gamecube_output_from_its_uart(self):
        # the GameCube's DOL sends its lines in the same pieces through the UART, which xspe prints after
        # "exi uart: ", an empty piece as the mark alone
        code, report, err = self.run_tool("\n".join(xspe([NOTE, SAID, LONG, EXACT, SUMMARY], "exi uart: ")) + "\n")
        self.assertEqual(code, 0, err)
        self.assertEqual(report, [NOTE, LONG, EXACT, SUMMARY])
        self.assertIn(f"sent: {SAID}", err)

    def test_a_serial_capture_with_carriage_returns(self):
        pieces = [piece for line in [NOTE, LONG, SUMMARY] for piece in sent(line)]
        code, report, err = self.run_tool("".join(piece + "\r\n" for piece in pieces))
        self.assertEqual(code, 0, err)
        self.assertEqual(report, [NOTE, LONG, SUMMARY])

    def test_no_summary_exits_1(self):
        code, report, err = self.run_tool("\n".join(xspe([NOTE, LONG])) + "\n")
        self.assertEqual(code, 1)
        self.assertEqual(report, [NOTE, LONG])
        self.assertIn("2 lines and no summary at their end", err)

    def test_no_report_line_exits_2(self):
        code, report, err = self.run_tool("kit: boot\nrun: instructions 5\n")
        self.assertEqual(code, 2)
        self.assertEqual(report, [])
        self.assertIn("holds no line of a report: 2 lines, none a JSON object", err)


if __name__ == "__main__":
    unittest.main()
