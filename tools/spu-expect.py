#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""What the PS3's spu suite expects of each instruction row, worked out apart from source/spuref.c.

A register is one 128-bit whole number here, bit 0 of the manual its most significant, and each
instruction is the sentence of its page in the Synergistic Processor Unit Instruction Set
Architecture, version 1.2, said in shifts and masks of that number; in the C it is loops over
sixteen bytes. The lists of instructions, immediates and conditions are read from
source/spuref.h, which the SPU program's assembler reads too; the rows are made here again, by
the same sequence. The reference suite holds the C to the table this prints: each instruction's
rows and the FNV-1a hash of every answer, and the conditions each branch is taken with. A
mistake would have to be made twice, two different ways, to pass.

  tools/spu-expect.py          each instruction's rows, its hash, and its first row worked out
  tools/spu-expect.py --c      the C table source/tests/t_spuref.c holds
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
HEADER = os.path.join(HERE, "..", "source", "spuref.h")
ALL = (1 << 128) - 1
WORD = 0xFFFFFFFF


def read_list(name, text):
    """The X(...) entries of the list #define name(X), each a tuple of its arguments."""
    m = re.search(r"#define %s\(X\)(.*?)\n\n" % name, text, re.S)
    if not m:
        raise SystemExit("spu-expect.py: source/spuref.h has no list %s" % name)
    return [tuple(arg.strip() for arg in entry.split(","))
            for entry in re.findall(r"X\(([^)]*)\)", m.group(1))]


def read_header():
    with open(HEADER) as f:
        text = f.read()
    ops = [(mnemonic, form, int(rows))
           for _, mnemonic, form, _, rows in read_list("SPUREF_OPS", text)]
    fsmbi = [int(v[0], 16) for v in read_list("SPUREF_FSMBI_VALUES", text)]
    branches = [mnemonic for _, mnemonic, _ in read_list("SPUREF_BRANCHES", text)]
    conditions = [int(c[0], 16) for c in read_list("SPUREF_CONDITIONS", text)]
    return ops, fsmbi, branches, conditions


OPS, FSMBI, BRANCHES, CONDITIONS = read_header()


def preferred(r):
    """The preferred word of a register: its leftmost 32 bits."""
    return r >> 96


def bits(word, first, last):
    """Bits first to last of a 32-bit word, numbered from the left as the manual numbers them."""
    return (word >> (31 - last)) & ((1 << (last - first + 1)) - 1)


def mask(value, lanes):
    """Each of the rightmost `lanes` bits of value, left to right, as a lane of ones or noughts."""
    width = 128 // lanes
    r = 0
    for j in range(lanes):
        r <<= width
        if (value >> (lanes - 1 - j)) & 1:
            r |= (1 << width) - 1
    return r


def gather(a, lanes):
    """The rightmost bit of each lane, left to right, in the right of the preferred word."""
    width = 128 // lanes
    s = 0
    for j in range(lanes):
        s = s << 1 | ((a >> (128 - width * (j + 1))) & 1)
    return s << 96


def sumb(a, b):
    r = 0
    for w in range(4):
        wa = (a >> (96 - 32 * w)) & WORD
        wb = (b >> (96 - 32 * w)) & WORD
        r = r << 32 | sum(wb.to_bytes(4, "big")) << 16 | sum(wa.to_bytes(4, "big"))
    return r


def shl(a, n):
    return (a << n) & ALL


def rotl(a, n):
    n %= 128
    return (a << n | a >> (128 - n)) & ALL


def shl_bytes(a, s):
    return shl(a, 8 * s) if s < 16 else 0


def shr_bytes(a, s):
    return a >> (8 * s) if s < 16 else 0


SEMANTICS = {
    # a, b, the immediate -> RT
    "fsmb": lambda a, b, i: mask(bits(preferred(a), 16, 31), 16),
    "fsmh": lambda a, b, i: mask(bits(preferred(a), 24, 31), 8),
    "fsm": lambda a, b, i: mask(bits(preferred(a), 28, 31), 4),
    "gbb": lambda a, b, i: gather(a, 16),
    "gbh": lambda a, b, i: gather(a, 8),
    "gb": lambda a, b, i: gather(a, 4),
    "sumb": lambda a, b, i: sumb(a, b),
    "fsmbi": lambda a, b, i: mask(FSMBI[i], 16),
    "shlqbi": lambda a, b, i: shl(a, bits(preferred(b), 29, 31)),
    "shlqby": lambda a, b, i: shl_bytes(a, bits(preferred(b), 27, 31)),
    "shlqbybi": lambda a, b, i: shl_bytes(a, bits(preferred(b), 24, 28)),
    "rotqbi": lambda a, b, i: rotl(a, bits(preferred(b), 29, 31)),
    "rotqby": lambda a, b, i: rotl(a, 8 * bits(preferred(b), 28, 31)),
    "rotqbybi": lambda a, b, i: rotl(a, 8 * bits(preferred(b), 25, 28)),
    "rotqmbi": lambda a, b, i: a >> (-bits(preferred(b), 29, 31) % 8),
    "rotqmby": lambda a, b, i: shr_bytes(a, -bits(preferred(b), 27, 31) % 32),
    "rotqmbybi": lambda a, b, i: shr_bytes(a, -bits(preferred(b), 24, 28) % 32),
    "shlqbii": lambda a, b, i: shl(a, i & 7),
    "shlqbyi": lambda a, b, i: shl_bytes(a, i & 0x1F),
    "rotqbii": lambda a, b, i: rotl(a, i & 7),
    "rotqbyi": lambda a, b, i: rotl(a, 8 * (i & 0xF)),
    "rotqmbii": lambda a, b, i: a >> (-i % 8),
    "rotqmbyi": lambda a, b, i: shr_bytes(a, -i % 32),
}

TAKEN = {
    # the preferred word of RT -> whether the branch is taken
    "biz": lambda word: word == 0,
    "binz": lambda word: word != 0,
    "bihz": lambda word: word & 0xFFFF == 0,
    "bihnz": lambda word: word & 0xFFFF != 0,
    "brhz": lambda word: word & 0xFFFF == 0,
    "brhnz": lambda word: word & 0xFFFF != 0,
}


def lanes(width, at, rest, one):
    """Lanes of `width` bytes whose last byte is `rest`, lane `at`'s `one`; a lane's other bytes
    say the opposite of its rightmost bit."""
    out = bytearray(16)
    for i in range(16):
        fill = one if i // width == at else rest
        out[i] = fill if i % width == width - 1 else (0x00 if fill & 1 else 0xFF)
    return out


def row(op, j):
    """Row j of instruction op (its place in the list): RA, RB as numbers, and the immediate."""
    mnemonic, form, _ = OPS[op]
    state = ((op + 1) * 0x9E3779B9 ^ (j + 1) * 0x85EBCA6B) & WORD
    out = []
    for _ in range(2):
        register = bytearray(16)
        for i in range(16):
            state = (state * 1664525 + 1013904223) & WORD
            register[i] = state >> 24
        out.append(register)
    a, b = out
    immediate = 0
    if mnemonic == "fsmb":
        if j < 32:
            bit = 1 << (15 - j % 16)
            a[2:4] = (bit if j < 16 else ~bit & 0xFFFF).to_bytes(2, "big")
    elif mnemonic == "fsmh":
        a[3] = j
    elif mnemonic == "fsm":
        a[3] = (a[3] & 0xF0) | (j & 0x0F)
    elif mnemonic in ("gbb", "gbh", "gb"):
        count = {"gbb": 16, "gbh": 8, "gb": 4}[mnemonic]
        if j < 2 * count:
            rest, one = (0xFE, 0x01) if j < count else (0x01, 0xFE)
            a = lanes(16 // count, j % count, rest, one)
    elif mnemonic == "sumb":
        if j < 3:
            a = bytearray([0x00 if j == 2 else 0xFF] * 16)
            b = bytearray([0x00 if j == 1 else 0xFF] * 16)
    elif form == "AB":
        b[3] = j
    else:
        immediate = j
    return int.from_bytes(a, "big"), int.from_bytes(b, "big"), immediate


def fnv(data, h=0xCBF29CE484222325):
    for byte in data:
        h = ((h ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def op_table():
    """Each instruction: its mnemonic, its rows, and the hash of every row's answer in order."""
    table = []
    for op, (mnemonic, _, rows) in enumerate(OPS):
        h = 0xCBF29CE484222325
        for j in range(rows):
            a, b, immediate = row(op, j)
            h = fnv(SEMANTICS[mnemonic](a, b, immediate).to_bytes(16, "big"), h)
        table.append((mnemonic, rows, h))
    return table


def taken_table():
    """Each branch: a word whose bit k says it is taken with condition k."""
    return [(name, sum(1 << k for k, word in enumerate(CONDITIONS) if TAKEN[name](word)))
            for name in BRANCHES]


def print_report():
    print("spu-expect.py: the spu suite's instruction rows, worked out apart from spuref.c")
    for op, (mnemonic, rows, h) in enumerate(op_table()):
        a, b, immediate = row(op, 0)
        print("%-10s %3d rows, hash %016x; row 0: a %032x b %032x immediate %d -> %032x" %
              (mnemonic, rows, h, a, b, immediate, SEMANTICS[mnemonic](a, b, immediate)))
    for name, taken in taken_table():
        print("%-6s taken with conditions 0x%02x of %s" %
              (name, taken, " ".join("%08x" % c for c in CONDITIONS)))


def print_c():
    print("// Generated by tools/spu-expect.py --c; tools/test_spu_expect.py checks it.")
    print("static const SpuPinned PINNED[] = {")
    for mnemonic, rows, h in op_table():
        print('    { "%s", %du, 0x%016xull },' % (mnemonic, rows, h))
    print("};")
    print("static const SpuPinnedBranch PINNED_TAKEN[] = {")
    for name, taken in taken_table():
        print('    { "%s", 0x%02xu },' % (name, taken))
    print("};")


if __name__ == "__main__":
    if sys.argv[1:] == ["--c"]:
        print_c()
    elif sys.argv[1:]:
        raise SystemExit("spu-expect.py: unknown argument %s; it takes --c or nothing" % sys.argv[1])
    else:
        print_report()
