// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// The ctr-svc suite (kernel family): the ARM11 kernel's calls that tell a program about a handle, a
/// thread and its process, and the process's data cache calls, each with a handle of the kind it
/// takes and one of another (3ds/ctrsvc.c). The 3DS alone runs it.
void RunCtrSvc(void);
