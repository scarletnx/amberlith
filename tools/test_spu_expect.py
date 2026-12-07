# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""The table source/tests/t_spuref.c holds is the one tools/spu-expect.py prints."""

import importlib.util
import io
import os
import re
import subprocess
import sys
import unittest
from contextlib import redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "spu-expect.py")
SPEC = importlib.util.spec_from_file_location("spu_expect", SCRIPT)
spu_expect = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(spu_expect)


def held():
    with open(os.path.join(HERE, "..", "source", "tests", "t_spuref.c")) as f:
        text = f.read()
    m = re.search(r"// BEGIN tools/spu-expect.py --c\n(.*)// END tools/spu-expect.py --c", text, re.S)
    return m.group(1) if m else None


def register(text):
    return int(text.replace(" ", ""), 16)


class PinnedTable(unittest.TestCase):
    def test_the_c_table_is_the_scripts(self):
        printed = io.StringIO()
        with redirect_stdout(printed):
            spu_expect.print_c()
        self.assertEqual(held(), printed.getvalue())

    def test_the_header_gives_every_list(self):
        self.assertEqual(len(spu_expect.OPS), 23)
        self.assertEqual(sorted(m for m, _, _ in spu_expect.OPS), sorted(spu_expect.SEMANTICS))
        self.assertEqual(len(spu_expect.FSMBI), 16)
        self.assertEqual(spu_expect.BRANCHES, ["biz", "binz", "bihz", "bihnz", "brhz", "brhnz"])
        self.assertEqual(len(spu_expect.CONDITIONS), 8)

    def test_each_count_and_immediate_has_its_row(self):
        for op, (mnemonic, form, rows) in enumerate(spu_expect.OPS):
            made = [spu_expect.row(op, j) for j in range(rows)]
            if form == "I7":
                self.assertEqual([i for _, _, i in made], list(range(128)), mnemonic)
            elif form == "AB" and mnemonic != "sumb":
                # the byte a count is read from, the rightmost of RB's preferred word
                self.assertEqual([(b >> 96) & 0xFF for _, b, _ in made], list(range(256)), mnemonic)
            elif form == "FSMBI":
                self.assertEqual([i for _, _, i in made], list(range(16)), mnemonic)

    def test_answers_worked_out_by_hand(self):
        s = spu_expect.SEMANTICS
        places = register("00112233 44556677 8899aabb ccddeeff")
        count = lambda byte: register("ffffff%02x ffffffff ffffffff ffffffff" % byte)
        # the rightmost bit of each byte: 1010 1010 1100 1010
        self.assertEqual(s["gbb"](register("010003 02fffe8180 01010000 7f7e1110"), 0, 0),
                         register("0000aaca 00000000 00000000 00000000"))
        # RB's bytes in the left half of each word, RA's in the right
        self.assertEqual(s["sumb"](register("01020304 ffffffff 00000000 10203040"),
                                   register("0a0b0c0d 00000001 ffffffff 80808080"), 0),
                         register("002e000a 000103fc 03fc0000 020000a0"))
        # 0xe8 has 29 in bits 24 to 28; nought less 29, modulo 32, is three bytes to the right
        self.assertEqual(s["rotqmbybi"](places, count(0xE8), 0),
                         register("00000000 11223344 55667788 99aabbcc"))
        # bit 24 of 0x9f counts for nothing in a rotate: three bytes
        self.assertEqual(s["rotqbybi"](places, count(0x9F), 0),
                         register("33445566 778899aa bbccddee ff001122"))
        self.assertEqual(s["shlqbyi"](places, 0, 0x50), 0)
        self.assertEqual(s["rotqmbii"](places, 0, 0x7C),
                         register("00011223 34455667 78899aab bccddeef"))
        self.assertEqual(s["fsmbi"](0, 0, 8), register("000000ff 0000ff00 0000ffff 00ff0000"))

    def test_a_wrong_rule_changes_the_hash(self):
        # A table no wrong rule moves would hold the C to nothing: gbb by the leftmost bits
        right = dict((m, h) for m, _, h in spu_expect.op_table())
        kept = spu_expect.SEMANTICS["gbb"]
        spu_expect.SEMANTICS["gbb"] = lambda a, b, i: sum(
            ((a >> (127 - 8 * j)) & 1) << (15 - j) for j in range(16)) << 96
        try:
            wrong = dict((m, h) for m, _, h in spu_expect.op_table())
        finally:
            spu_expect.SEMANTICS["gbb"] = kept
        self.assertNotEqual(right["gbb"], wrong["gbb"])
        self.assertEqual(right["gbh"], wrong["gbh"])

    def test_an_unknown_argument_is_refused_with_its_value(self):
        ran = subprocess.run([sys.executable, SCRIPT, "--table"], capture_output=True, text=True)
        self.assertNotEqual(ran.returncode, 0)
        self.assertIn("unknown argument --table", ran.stderr)


if __name__ == "__main__":
    unittest.main()
