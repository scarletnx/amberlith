// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oshostref.h"

#include <stdio.h>
#include <string.h>

void Win32AlertReset(Win32AlertState *st, uint32_t count) {
    memset(st, 0, sizeof(*st));
    st->count = (count <= W32_THR_MAX) ? count : W32_THR_MAX;
    for (uint32_t i = 0; i < st->count; ++i) {
        st->tid[i] = 0x14u + i * 4u;
        st->state[i] = W32_THR_RUN;
    }
}

uint32_t Win32AlertThreadById(Win32AlertState *st, uint32_t tid) {
    for (uint32_t i = 0; i < st->count; ++i) {
        if (st->tid[i] == tid) {
            st->alert_pending[i] = true;
            if (st->state[i] == W32_THR_BLOCKED && st->waiting_alert[i]) {
                st->state[i] = W32_THR_RUN;
                st->waiting_alert[i] = false;
            }
            return W32_STATUS_SUCCESS;
        }
    }
    return W32_STATUS_INVALID_CID;
}

bool Win32AlertTake(Win32AlertState *st, uint32_t tid) {
    for (uint32_t i = 0; i < st->count; ++i) {
        if (st->tid[i] == tid) {
            const bool had = st->alert_pending[i];
            st->alert_pending[i] = false;
            return had;
        }
    }
    return false;
}

bool Win32YieldExecution(Win32AlertState *st) {
    for (uint32_t i = 0; i < st->count; ++i) {
        if (i != st->cur && st->state[i] == W32_THR_RUN) {
            st->switch_pending = true;
            return true;
        }
    }
    st->switch_pending = false;
    return false;
}

void Win32VmReset(Win32VmState *vm) {
    memset(vm, 0, sizeof(*vm));
}

bool Win32VmAddRegion(Win32VmState *vm, uint64_t base, uint32_t size, uint32_t protect) {
    if (size == 0u) {
        return false;
    }
    for (uint32_t i = 0; i < W32_VM_MAX_REGIONS; ++i) {
        if (!vm->regions[i].active) {
            vm->regions[i].active = true;
            vm->regions[i].base = base;
            vm->regions[i].size = size;
            vm->regions[i].protect = protect;
            return true;
        }
    }
    return false;
}

bool Win32VmProtect(Win32VmState *vm, uint64_t base, uint32_t size, uint32_t protect) {
    for (uint32_t i = 0; i < W32_VM_MAX_REGIONS; ++i) {
        if (vm->regions[i].active && vm->regions[i].base == base && vm->regions[i].size == size) {
            vm->regions[i].protect = protect;
            return true;
        }
    }
    return false;
}

uint32_t Win32VmPeSectionRights(uint32_t characteristics) {
    uint32_t r = 0u;
    if ((characteristics & 0x40000000u) != 0u) {
        r |= W32_VM_R;
    }
    if ((characteristics & 0x80000000u) != 0u) {
        r |= W32_VM_W;
    }
    if ((characteristics & 0x20000000u) != 0u) {
        r |= W32_VM_X;
    }
    return r;
}

static bool PageAllows(uint32_t protect, uint32_t access_kind) {
    if ((protect & W32_PAGE_GUARD) != 0u) {
        return false;
    }
    const uint32_t base = protect & 0xFFu;
    if (access_kind == W32_ACCESS_READ) {
        return base == W32_PAGE_READONLY || base == W32_PAGE_READWRITE ||
               base == W32_PAGE_EXECUTE_READ;
    }
    if (access_kind == W32_ACCESS_WRITE) {
        return base == W32_PAGE_READWRITE;
    }
    if (access_kind == W32_ACCESS_EXEC) {
        return base == W32_PAGE_EXECUTE_READ;
    }
    return false;
}

static bool FindRegionForPage(const Win32VmState *vm, uint64_t page_addr, uint32_t *protect_out) {
    for (uint32_t i = 0; i < W32_VM_MAX_REGIONS; ++i) {
        const Win32VmRegion *reg = &vm->regions[i];
        if (reg->active && page_addr >= reg->base && page_addr < reg->base + reg->size) {
            *protect_out = reg->protect;
            return true;
        }
    }
    return false;
}

bool Win32VmCheckAccess(Win32VmState *vm, uint64_t addr, uint32_t width, uint32_t access_kind) {
    if (width == 0u) {
        return false;
    }
    const uint64_t end = addr + width - 1ULL;
    uint64_t page = addr & ~0xFFFULL;
    const uint64_t last_page = end & ~0xFFFULL;
    while (page <= last_page) {
        uint32_t prot = 0u;
        const uint64_t fault_addr = (page == (addr & ~0xFFFULL)) ? addr : page;
        if (!FindRegionForPage(vm, page, &prot) || !PageAllows(prot, access_kind)) {
            vm->last_pf_addr = fault_addr;
            vm->last_pf_kind = access_kind;
            return false;
        }
        page += 0x1000ULL;
    }
    return true;
}

Win32TebLayout Win32ComputeTebLayout(uint64_t teb_addr, uint64_t tid, uint32_t tls_need,
                                     uint64_t oob_base) {
    Win32TebLayout lay;
    lay.teb = teb_addr;
    lay.actctx_stack_ptr = teb_addr + 0x290ULL;
    lay.frame_flink = teb_addr + 0x298ULL;
    lay.frame_blink = teb_addr + 0x298ULL;
    lay.real_client_tid = tid;
    lay.static_ustr_buf = teb_addr + 0x1268ULL;
    if (tls_need > W32_TLS_INLINE_CAP) {
        lay.tls_base = oob_base;
        lay.tls_out_of_band = true;
    } else {
        lay.tls_base = teb_addr + W32_TLS_INLINE_OFF;
        lay.tls_out_of_band = false;
    }
    return lay;
}

static bool DeriveSiblingCache(const char *files_path, char *out, size_t out_size) {
    const size_t n = strlen(files_path);
    const char *suffix = "/files";
    const size_t sn = strlen(suffix);
    if (n < sn || strcmp(files_path + n - sn, suffix) != 0) {
        return false;
    }
    const size_t prefix = n - sn;
    const int wrote = snprintf(out, out_size, "%.*s/cache", (int)prefix, files_path);
    return wrote > 0 && (size_t)wrote < out_size;
}

bool AndroidResolveStatePath(const char *internal_files, const char *external_files,
                             AndroidStateKind kind, char *out, size_t out_size) {
    if (internal_files == NULL || internal_files[0] == '\0' || out == NULL || out_size == 0u) {
        return false;
    }
    const char *primary = (external_files != NULL && external_files[0] != '\0') ? external_files
                                                                                : internal_files;
    switch (kind) {
    case ANDROID_ST_DATA:
    case ANDROID_ST_LOG: {
        const int wrote = snprintf(out, out_size, "%s", primary);
        return wrote > 0 && (size_t)wrote < out_size;
    }
    case ANDROID_ST_CONFIG: {
        const int wrote = snprintf(out, out_size, "%s", internal_files);
        return wrote > 0 && (size_t)wrote < out_size;
    }
    case ANDROID_ST_CACHE:
        return DeriveSiblingCache(primary, out, out_size);
    case ANDROID_ST_RUNTIME:
        return DeriveSiblingCache(internal_files, out, out_size);
    default:
        return false;
    }
}

bool AndroidKeyHandled(AndroidKeyCode key, bool back_leaves_app) {
    if (key == ANDROID_KEY_VOLUME_UP) {
        return false;
    }
    if (key == ANDROID_KEY_BACK) {
        return !back_leaves_app;
    }
    if (key == ANDROID_KEY_ENTER) {
        return true;
    }
    return false;
}

void AndroidTouchReset(AndroidTouchState *st) {
    memset(st, 0, sizeof(*st));
}

static uint32_t ScaleQ16(uint32_t coord, uint32_t extent) {
    if (extent == 0u) {
        return 0u;
    }
    return (coord * 65536u) / extent;
}

void AndroidTouchPush(AndroidTouchState *st, AndroidMotionAction action, uint32_t x, uint32_t y,
                      uint32_t width, uint32_t height) {
    const uint32_t qx = ScaleQ16(x, width);
    const uint32_t qy = ScaleQ16(y, height);
    switch (action) {
    case ANDROID_MOTION_DOWN:
        st->down = true;
        st->latched_tap = true;
        st->x_q16 = qx;
        st->y_q16 = qy;
        break;
    case ANDROID_MOTION_MOVE:
        if (st->down) {
            st->x_q16 = qx;
            st->y_q16 = qy;
        }
        break;
    case ANDROID_MOTION_UP:
        st->down = false;
        break;
    case ANDROID_MOTION_CANCEL:
        st->down = false;
        st->latched_tap = false;
        break;
    }
}

bool AndroidTouchRead(AndroidTouchState *st, uint32_t *x_out, uint32_t *y_out) {
    if (!st->down && !st->latched_tap) {
        return false;
    }
    *x_out = st->x_q16 >> 8;
    *y_out = st->y_q16 >> 8;
    if (!st->down) {
        st->latched_tap = false;
    }
    return true;
}
