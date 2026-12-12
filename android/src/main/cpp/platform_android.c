// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <android/log.h>

#include "platform.h"

// Android's side of platform.h: logcat for the log, bionic's sockets, which need nothing brought up
// (the manifest's INTERNET permission is what lets an app open one). No drawing surface yet: the
// graphics family here is the gles suite, Android's own.

static void (*g_log_sink)(const char *line, size_t length);

void AndroidSetLogSink(void (*sink)(const char *line, size_t length)) {
    g_log_sink = sink;
}

void PlatformLog(const char *line, size_t length) {
    __android_log_write(ANDROID_LOG_INFO, "amberlith", line);
    void (*sink)(const char *, size_t) = g_log_sink;
    if (sink != NULL) {
        sink(line, length);
    }
}

bool PlatformLogIsStandardOutput(void) {
    return false;
}

const char *PlatformError(void) {
    return "";
}

bool PlatformSocketsOpen(void) {
    return true;
}

void PlatformSocketsClose(void) {}

size_t PlatformNetworkOff(char *out, size_t out_size) {
    // bionic's loopback works in flight mode, so there is nothing to ask.
    if (out != NULL && out_size > 0u) {
        out[0] = '\0';
    }
    return 0;
}

const PlatformClocks *PlatformClocksOf(void) {
    // No time sources listed yet: no step of Android's runs the clocks family
    return NULL;
}
