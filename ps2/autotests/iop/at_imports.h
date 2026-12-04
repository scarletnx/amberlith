// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The IOP libraries the port's programs call (at_iop.h), whose import tables
// each folder's imports.lst lists: at_iop.c's own (sysclib, sysmem, intrman,
// sifman) and the program's.

#pragma once

#include <intrman.h>
#include <irx.h>
#include <loadcore.h>
#include <sifman.h>
#include <sysclib.h>
#include <sysmem.h>
#include <thbase.h>
#include <thevent.h>
#include <thmsgbx.h>
#include <thsemap.h>
#include <thvpool.h>
