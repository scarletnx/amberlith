// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The PS1's CD-ROM controller as a program drives it through its registers, without the BIOS or an
// SDK (docs/families/Fs.md, "ps1cd"): which interrupt answers each command and in which order,
// what Init and Stop do to an answer still to come, the TOC of Amberlith's own disc, the rate of a
// read and the time Pause takes, each against psx-spx's "CDROM Drive". The CD-ROM's IRQ is masked
// while it runs, so the program reads the controller's interrupts itself; a machine with no disc
// in its drive runs the first case alone.

/// The suite: its cases, in order, on the drive the program booted with
void RunPs1Cd(void);
