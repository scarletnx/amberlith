// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// The prx suite (kernel family): a library of the firmware's own, the resolution converter,
/// loaded through cellSysmodule, asked, and unloaded (ps3/prx.c). The PS3 alone runs it.
void RunPs3Prx(void);
