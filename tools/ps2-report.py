#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""The PS2's report, read back from its serial port (docs/PS2.md): the lines the program sent there, as xspe prints
them after "tty: " among its own, or as a serial cable captured them, each line of the program in pieces of 254 bytes
and a shorter last one (ps2/platform_ps2.c), empty for a line whose length is a multiple of 254. The PS1's TTY and the
GameCube's UART (docs/GameCube.md), which xspe prints after "exi uart: ", carry it the same way.

    python3 tools/ps2-report.py OUTPUT [-o REPORT]

Writes the report's lines (the JSON objects) to REPORT, standard output without -o, and says on standard error each
other line the program sent. Exits 0 when the report ends with its summary, 1 when it does not (the run did not
finish), 2 when the file holds nothing of the program's."""

import argparse
import json
import sys

MARKS = ("tty: ", "exi uart: ")
PIECE = 254


def pieces(text):
    """the program's pieces: after xspe's mark where any line has one, else every line of a capture"""
    raw = [line.rstrip("\r") for line in text.splitlines()]
    for mark in MARKS:
        if any(line.startswith(mark) for line in raw):
            return [line[len(mark) :] for line in raw if line.startswith(mark)]
    return raw


def joined(held_pieces):
    """the program's lines, a piece of 254 bytes joined to the one after it"""
    lines, held = [], []
    for piece in held_pieces:
        held.append(piece)
        if len(piece.encode()) < PIECE:
            lines.append("".join(held))
            held = []
    if held:
        lines.append("".join(held))
    return lines


def is_summary(line):
    try:
        return json.loads(line).get("type") == "summary"
    except (ValueError, AttributeError):
        return False


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("source", help="xspe's output for the PS2, or a serial capture of the console's")
    parser.add_argument("-o", "--out", help="where the report goes (standard output without it)")
    args = parser.parse_args(argv)
    try:
        with open(args.source, "rb") as f:
            text = f.read().decode("utf-8", "replace")
    except OSError as error:
        print(f"ps2-report: {error}", file=sys.stderr)
        return 2
    lines = [line for line in joined(pieces(text)) if line != ""]
    report = [line for line in lines if line.startswith("{")]
    if not report:
        print(f"ps2-report: {args.source} holds no line of a report: {len(lines)} lines, none a JSON object",
              file=sys.stderr)
        return 2
    for line in lines:
        if not line.startswith("{"):
            print(f"ps2-report: sent: {line}", file=sys.stderr)
    text = "".join(line + "\n" for line in report)
    if args.out:
        with open(args.out, "w") as sink:
            sink.write(text)
    else:
        sys.stdout.write(text)
    if not is_summary(report[-1]):
        print(f"ps2-report: {len(report)} lines and no summary at their end: the run did not finish here",
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
