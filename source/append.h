// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <errno.h>
#include <stdio.h>

/// Opens the file at @p path to add to its end, made when it is not there: fopen's "a" elsewhere.
/// On the PS2 "a" asks the memory card for O_CREAT, which MCMAN takes as "make it anew" over a
/// file that is there (docs/PS2.md, "Its memory card"), so there the file is opened as it is and
/// its end sought, and made only when there is none.
static inline FILE *AppendOpen(const char *path) {
#ifdef _EE
    FILE *const file = fopen(path, "r+");
    if (file == NULL) {
        return errno == ENOENT ? fopen(path, "w") : NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    return file;
#else
    return fopen(path, "a");
#endif
}
