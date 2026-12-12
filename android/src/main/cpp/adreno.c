// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
/* Adreno GPU bring-up probes for xspe's src/isa/adreno/model/<gpu>.lisp: device and KGSL identity,
   Vulkan physical device capabilities, AHardwareBuffer gralloc scanout/UBWC layout (after
   xspe's ahbprobe.c), Vulkan AHB import and UBWC plane verification (after xspe's ubwcvk.c),
   and KGSL submission/fence/wait latencies. No root and no build-time link to libvulkan.so. */

#define _POSIX_C_SOURCE 200809L
#define VK_USE_PLATFORM_ANDROID_KHR 1
#define VK_NO_PROTOTYPES 1

#include "probe.h"
#include "report.h"

#include <android/hardware_buffer.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <linux/dma-buf.h>
#include <linux/ioctl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>

/* ---- KGSL UAPI definitions (msm_kgsl.h) ---- */

#define KGSL_IOC_TYPE 0x09

#define KGSL_PROP_DEVICE_INFO 0x1u
#define KGSL_PROP_VERSION 0x8u
#define KGSL_PROP_UCHE_GMEM_VADDR 0x13u
#define KGSL_PROP_HIGHEST_BANK_BIT 0x17u
#define KGSL_PROP_DEVICE_BITNESS 0x18u
#define KGSL_PROP_MIN_ACCESS_LENGTH 0x1Au
#define KGSL_PROP_UBWC_MODE 0x1Bu
#define KGSL_PROP_GPU_MODEL 0x29u
#define KGSL_PROP_VK_DEVICE_ID 0x2Au
#define KGSL_PROP_GPU_VA64_SIZE 0x2Cu

#define KGSL_CONTEXT_SAVE_GMEM 0x00000001u
#define KGSL_CONTEXT_NO_GMEM_ALLOC 0x00000002u
#define KGSL_CONTEXT_PREAMBLE 0x00000010u

#define KGSL_CMDBATCH_SUBMIT_IB_LIST 0x00000004u
#define KGSL_CMDLIST_IB 0x00000001u

#define KGSL_CACHEMODE_WRITECOMBINE 0u
#define KGSL_CACHEMODE_SHIFT 26u

#define KGSL_USER_MEM_TYPE_DMABUF 3u
#define KGSL_TIMESTAMP_EVENT_FENCE 2

struct adreno_kgsl_device_getproperty {
    unsigned int type;
    void* value;
    size_t sizebytes;
};

struct adreno_kgsl_devinfo {
    unsigned int device_id;
    unsigned int chip_id;
    unsigned int mmu_enabled;
    unsigned long gmem_gpubaseaddr;
    unsigned int gpu_id;
    size_t gmem_sizebytes;
};

struct adreno_kgsl_version {
    unsigned int drv_major;
    unsigned int drv_minor;
    unsigned int dev_major;
    unsigned int dev_minor;
};

struct adreno_kgsl_gpu_model {
    char gpu_model[32];
};

struct adreno_kgsl_drawctxt_create {
    unsigned int flags;
    unsigned int drawctxt_id;
};

struct adreno_kgsl_drawctxt_destroy {
    unsigned int drawctxt_id;
};

struct adreno_kgsl_gpumem_alloc_id {
    unsigned int id;
    unsigned int flags;
    size_t size;
    size_t mmapsize;
    unsigned long gpuaddr;
    unsigned long pad[2];
};

struct adreno_kgsl_gpumem_free_id {
    unsigned int id;
    unsigned int pad;
};

struct adreno_kgsl_command_object {
    uint64_t offset;
    uint64_t gpuaddr;
    uint64_t size;
    unsigned int flags;
    unsigned int id;
};

struct adreno_kgsl_gpu_command {
    uint64_t flags;
    uint64_t cmdlist;
    unsigned int cmdsize;
    unsigned int numcmds;
    uint64_t objlist;
    unsigned int objsize;
    unsigned int numobjs;
    uint64_t synclist;
    unsigned int syncsize;
    unsigned int numsyncs;
    unsigned int context_id;
    unsigned int timestamp;
};

struct adreno_kgsl_device_waittimestamp_ctxtid {
    unsigned int context_id;
    unsigned int timestamp;
    unsigned int timeout;
};

struct adreno_kgsl_timestamp_event {
    int type;
    unsigned int timestamp;
    unsigned int context_id;
    void* priv;
    size_t len;
};

struct adreno_kgsl_timestamp_event_fence {
    int fence_fd;
};

struct adreno_kgsl_gpuobj_import {
    uint64_t priv;
    uint64_t priv_len;
    uint64_t flags;
    unsigned int type;
    unsigned int id;
};

struct adreno_kgsl_gpuobj_import_dma_buf {
    int fd;
};

struct adreno_kgsl_gpuobj_info {
    uint64_t gpuaddr;
    uint64_t flags;
    uint64_t size;
    uint64_t va_len;
    uint64_t va_addr;
    unsigned int id;
};

#define ADRENO_IOCTL_KGSL_DEVICE_GETPROPERTY \
    _IOWR(KGSL_IOC_TYPE, 0x02, struct adreno_kgsl_device_getproperty)
#define ADRENO_IOCTL_KGSL_DEVICE_WAITTIMESTAMP_CTXTID \
    _IOW(KGSL_IOC_TYPE, 0x07, struct adreno_kgsl_device_waittimestamp_ctxtid)
#define ADRENO_IOCTL_KGSL_DRAWCTXT_CREATE \
    _IOWR(KGSL_IOC_TYPE, 0x13, struct adreno_kgsl_drawctxt_create)
#define ADRENO_IOCTL_KGSL_DRAWCTXT_DESTROY \
    _IOW(KGSL_IOC_TYPE, 0x14, struct adreno_kgsl_drawctxt_destroy)
#define ADRENO_IOCTL_KGSL_TIMESTAMP_EVENT \
    _IOWR(KGSL_IOC_TYPE, 0x33, struct adreno_kgsl_timestamp_event)
#define ADRENO_IOCTL_KGSL_GPUMEM_ALLOC_ID \
    _IOWR(KGSL_IOC_TYPE, 0x34, struct adreno_kgsl_gpumem_alloc_id)
#define ADRENO_IOCTL_KGSL_GPUMEM_FREE_ID \
    _IOWR(KGSL_IOC_TYPE, 0x35, struct adreno_kgsl_gpumem_free_id)
#define ADRENO_IOCTL_KGSL_GPUOBJ_INFO \
    _IOWR(KGSL_IOC_TYPE, 0x47, struct adreno_kgsl_gpuobj_info)
#define ADRENO_IOCTL_KGSL_GPUOBJ_IMPORT \
    _IOWR(KGSL_IOC_TYPE, 0x48, struct adreno_kgsl_gpuobj_import)
#define ADRENO_IOCTL_KGSL_GPU_COMMAND \
    _IOWR(KGSL_IOC_TYPE, 0x4A, struct adreno_kgsl_gpu_command)

#if defined(__LP64__)
_Static_assert(sizeof(struct adreno_kgsl_device_getproperty) == 24u, "kgsl_device_getproperty LP64");
_Static_assert(sizeof(struct adreno_kgsl_devinfo) == 40u, "kgsl_devinfo LP64");
_Static_assert(sizeof(struct adreno_kgsl_gpumem_alloc_id) == 48u, "kgsl_gpumem_alloc_id LP64");
_Static_assert(sizeof(struct adreno_kgsl_command_object) == 32u, "kgsl_command_object LP64");
_Static_assert(sizeof(struct adreno_kgsl_gpu_command) == 64u, "kgsl_gpu_command LP64");
_Static_assert(sizeof(struct adreno_kgsl_timestamp_event) == 32u, "kgsl_timestamp_event LP64");
_Static_assert(sizeof(struct adreno_kgsl_gpuobj_info) == 48u, "kgsl_gpuobj_info LP64");
_Static_assert(sizeof(struct adreno_kgsl_gpuobj_import) == 32u, "kgsl_gpuobj_import LP64");
#endif

/* ---- General helpers ---- */

#define QCOM_VENDOR_ID 0x5143u
#define GRALLOC_GMSM ((uint32_t)'g' << 24 | (uint32_t)'m' << 16 | (uint32_t)'s' << 8 | (uint32_t)'m')
#define GRALLOC_PRIV_UBWC_ALIGNED 0x08000000u
#define AHB_USAGE_VENDOR_0 (1ULL << 28)

/* PM4 type-7 CP_NOP (opcode 0x10, 0 payload dwords): valid on a5xx/a6xx/a7xx/a8xx */
#define PM4_CP_NOP_0 0x70108000u

static uint32_t align_up(uint32_t v, uint32_t a) {
    return (v + a - 1u) / a * a;
}

static uint64_t now_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0u;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void sanitize_token(char* s) {
    for (; *s != '\0'; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c == '\r' || c == '\n' || c == '\t' || c == ';' || c == '|') *s = ' ';
        else if (c < 0x20u || c >= 0x7Fu) *s = '?';
    }
}

static void read_sysprop(const char* key, char* out, size_t out_size) {
    char tmp[PROP_VALUE_MAX];
    memset(tmp, 0, sizeof tmp);
    int n = __system_property_get(key, tmp);
    if (n > 0) {
        sanitize_token(tmp);
        snprintf(out, out_size, "%s", tmp);
    } else {
        snprintf(out, out_size, "none");
    }
}

static bool read_sysfs_line(const char* path, char* out, size_t out_size) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        snprintf(out, out_size, "unreadable(errno=%d)", errno);
        return false;
    }
    ssize_t n = read(fd, out, out_size - 1u);
    int saved = errno;
    close(fd);
    if (n <= 0) {
        snprintf(out, out_size, "empty(errno=%d)", n < 0 ? saved : 0);
        return false;
    }
    out[n] = '\0';
    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) out[--n] = '\0';
    sanitize_token(out);
    if (out[0] == '\0') {
        snprintf(out, out_size, "empty");
        return false;
    }
    return true;
}

static int kgsl_getprop(int fd, unsigned int type, void* value, size_t size) {
    struct adreno_kgsl_device_getproperty prop;
    memset(&prop, 0, sizeof prop);
    prop.type = type;
    prop.value = value;
    prop.sizebytes = size;
    if (ioctl(fd, ADRENO_IOCTL_KGSL_DEVICE_GETPROPERTY, &prop) != 0) return -errno;
    return 0;
}

/* ---- Dynamic AHardwareBuffer loader ---- */

struct adreno_native_handle {
    int version;
    int numFds;
    int numInts;
    int data[1];
};

typedef int (*pfn_ahb_allocate)(const AHardwareBuffer_Desc*, AHardwareBuffer**);
typedef void (*pfn_ahb_describe)(const AHardwareBuffer*, AHardwareBuffer_Desc*);
typedef int (*pfn_ahb_lock)(AHardwareBuffer*, uint64_t, int32_t, const ARect*, void**);
typedef int (*pfn_ahb_unlock)(AHardwareBuffer*, int32_t*);
typedef void (*pfn_ahb_release)(AHardwareBuffer*);
typedef int (*pfn_ahb_send_handle)(const AHardwareBuffer*, int);
typedef const struct adreno_native_handle* (*pfn_ahb_get_native_handle)(const AHardwareBuffer*);

typedef struct {
    void* lib_android;
    void* lib_nw;
    pfn_ahb_allocate allocate;
    pfn_ahb_describe describe;
    pfn_ahb_lock lock;
    pfn_ahb_unlock unlock;
    pfn_ahb_release release;
    pfn_ahb_send_handle send_handle;
    pfn_ahb_get_native_handle get_native_handle;
} AhbApi;

static bool ahb_load(AhbApi* api) {
    memset(api, 0, sizeof *api);
    api->lib_android = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
    api->lib_nw = dlopen("libnativewindow.so", RTLD_NOW | RTLD_LOCAL);
    void* primary = api->lib_android != NULL ? api->lib_android : api->lib_nw;
    if (primary == NULL) return false;
    api->allocate = (pfn_ahb_allocate)dlsym(primary, "AHardwareBuffer_allocate");
    api->describe = (pfn_ahb_describe)dlsym(primary, "AHardwareBuffer_describe");
    api->lock = (pfn_ahb_lock)dlsym(primary, "AHardwareBuffer_lock");
    api->unlock = (pfn_ahb_unlock)dlsym(primary, "AHardwareBuffer_unlock");
    api->release = (pfn_ahb_release)dlsym(primary, "AHardwareBuffer_release");
    api->send_handle = (pfn_ahb_send_handle)dlsym(primary, "AHardwareBuffer_sendHandleToUnixSocket");
    if (api->lib_nw != NULL) {
        api->get_native_handle = (pfn_ahb_get_native_handle)dlsym(api->lib_nw, "AHardwareBuffer_getNativeHandle");
    }
    if (api->get_native_handle == NULL && api->lib_android != NULL) {
        api->get_native_handle = (pfn_ahb_get_native_handle)dlsym(api->lib_android, "AHardwareBuffer_getNativeHandle");
    }
    if (api->allocate == NULL || api->describe == NULL || api->release == NULL) {
        if (api->lib_nw != NULL) dlclose(api->lib_nw);
        if (api->lib_android != NULL) dlclose(api->lib_android);
        memset(api, 0, sizeof *api);
        return false;
    }
    return true;
}

static void ahb_unload(AhbApi* api) {
    if (api->lib_nw != NULL) dlclose(api->lib_nw);
    if (api->lib_android != NULL) dlclose(api->lib_android);
    memset(api, 0, sizeof *api);
}

typedef struct {
    int fd;
    bool owns_fd;
    uint32_t nfds;
    uint32_t nints;
    uint32_t ints[20];
} AhbHandle;

static void ahb_handle_close(AhbHandle* h) {
    if (h->owns_fd && h->fd >= 0) close(h->fd);
    h->fd = -1;
    h->owns_fd = false;
}

/* Extracts the dma-buf fd and private handle ints via AHardwareBuffer_sendHandleToUnixSocket
   (same flattened GraphicBuffer wire format as xspe's ahbprobe.c), falling back to
   AHardwareBuffer_getNativeHandle if available. */
static bool ahb_inspect_handle(const AhbApi* api, AHardwareBuffer* b, AhbHandle* out) {
    memset(out, 0, sizeof *out);
    out->fd = -1;
    if (api->send_handle != NULL) {
        int sv[2] = {-1, -1};
        if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv) == 0) {
            if (api->send_handle(b, sv[0]) == 0) {
                uint32_t words[64];
                memset(words, 0, sizeof words);
                union {
                    struct cmsghdr h;
                    char c[CMSG_SPACE(sizeof(int) * 8)];
                } u;
                memset(&u, 0, sizeof u);
                struct iovec io = {words, sizeof words};
                struct msghdr m;
                memset(&m, 0, sizeof m);
                m.msg_iov = &io;
                m.msg_iovlen = 1;
                m.msg_control = u.c;
                m.msg_controllen = sizeof u.c;
                ssize_t n = recvmsg(sv[1], &m, 0);
                if (n >= (ssize_t)(13u * 4u)) {
                    out->nfds = words[10];
                    out->nints = words[11];
                    uint32_t max_words = (uint32_t)(n / 4);
                    for (uint32_t k = 0; k < 20u && k < out->nints && 13u + k < max_words; ++k) {
                        out->ints[k] = words[13u + k];
                    }
                    struct cmsghdr* c = CMSG_FIRSTHDR(&m);
                    if (c != NULL && c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) {
                        int nf = (int)((c->cmsg_len - CMSG_LEN(0)) / sizeof(int));
                        int fds[8];
                        int copy_n = nf > 8 ? 8 : nf;
                        if (copy_n > 0) {
                            memcpy(fds, CMSG_DATA(c), (size_t)copy_n * sizeof(int));
                            out->fd = fds[0];
                            out->owns_fd = true;
                            for (int k = 1; k < copy_n; ++k) close(fds[k]);
                        }
                    }
                }
            }
            close(sv[0]);
            close(sv[1]);
        }
    }
    if (out->fd < 0 && api->get_native_handle != NULL) {
        const struct adreno_native_handle* nh = api->get_native_handle(b);
        if (nh != NULL && nh->numFds > 0 && nh->numInts >= 0) {
            out->nfds = (uint32_t)nh->numFds;
            out->nints = (uint32_t)nh->numInts;
            out->fd = dup(nh->data[0]);
            out->owns_fd = out->fd >= 0;
            for (uint32_t k = 0; k < 20u && k < out->nints; ++k) {
                out->ints[k] = (uint32_t)nh->data[nh->numFds + (int)k];
            }
        }
    }
    return out->fd >= 0;
}

static int64_t dmabuf_size_bytes(int fd) {
    off_t sz = lseek(fd, 0, SEEK_END);
    if (sz >= 0) return (int64_t)sz;
    struct stat st;
    if (fstat(fd, &st) == 0 && st.st_size >= 0) return (int64_t)st.st_size;
    return -1;
}

/* ---- UBWC layout formula matching xspe's src/isa/adreno/ubwc.lisp (RGBA8/RGBX8, cpp=4) ---- */

typedef struct {
    uint32_t flag_pitch;
    uint32_t flag_rows;
    uint32_t flag_size;
    uint32_t color_pitch;
    uint32_t color_rows;
    uint32_t color_size;
    uint32_t total_size;
} UbwcLayout;

static UbwcLayout ubwc_layout_cpp4(uint32_t w, uint32_t h) {
    UbwcLayout l;
    l.flag_pitch = align_up((w + 15u) / 16u, 64u);
    l.flag_rows = align_up((h + 3u) / 4u, 16u);
    l.flag_size = align_up(l.flag_pitch * l.flag_rows, 4096u);
    l.color_pitch = align_up(w * 4u, 256u);
    l.color_rows = align_up(h, 16u);
    l.color_size = l.color_pitch * l.color_rows;
    l.total_size = align_up(l.flag_size + l.color_size, 4096u);
    return l;
}

/* ---- Dynamic Vulkan loader ---- */

typedef struct {
    void* lib;
    PFN_vkGetInstanceProcAddr get_inst_proc;
    PFN_vkCreateInstance create_instance;
    PFN_vkDestroyInstance destroy_instance;
    PFN_vkEnumeratePhysicalDevices enum_phys;
    PFN_vkGetPhysicalDeviceProperties get_phys_props;
    PFN_vkGetPhysicalDeviceProperties2 get_phys_props2;
    PFN_vkGetPhysicalDeviceMemoryProperties get_mem_props;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties get_qfam_props;
    PFN_vkEnumerateDeviceExtensionProperties enum_dev_ext;
    PFN_vkCreateDevice create_device;
    PFN_vkGetDeviceProcAddr get_dev_proc;
    VkInstance inst;
    VkPhysicalDevice phys;
    VkPhysicalDeviceProperties props;
} VkLoader;

static void vk_loader_close(VkLoader* v) {
    if (v->inst != VK_NULL_HANDLE && v->destroy_instance != NULL) {
        v->destroy_instance(v->inst, NULL);
    }
    if (v->lib != NULL) dlclose(v->lib);
    memset(v, 0, sizeof *v);
}

static bool vk_loader_open(VkLoader* v, char* why, size_t why_size) {
    memset(v, 0, sizeof *v);
    v->lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (v->lib == NULL) {
        snprintf(why, why_size, "libvulkan.so unavailable");
        return false;
    }
    v->get_inst_proc = (PFN_vkGetInstanceProcAddr)dlsym(v->lib, "vkGetInstanceProcAddr");
    if (v->get_inst_proc == NULL) {
        snprintf(why, why_size, "vkGetInstanceProcAddr missing in libvulkan.so");
        vk_loader_close(v);
        return false;
    }
    v->create_instance = (PFN_vkCreateInstance)v->get_inst_proc(VK_NULL_HANDLE, "vkCreateInstance");
    if (v->create_instance == NULL) {
        snprintf(why, why_size, "vkCreateInstance missing");
        vk_loader_close(v);
        return false;
    }
    VkApplicationInfo app;
    memset(&app, 0, sizeof app);
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "amberlith-adreno";
    app.applicationVersion = 1;
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ici;
    memset(&ici, 0, sizeof ici);
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    VkResult r = v->create_instance(&ici, NULL, &v->inst);
    if (r != VK_SUCCESS) {
        app.apiVersion = VK_API_VERSION_1_0;
        r = v->create_instance(&ici, NULL, &v->inst);
    }
    if (r != VK_SUCCESS || v->inst == VK_NULL_HANDLE) {
        snprintf(why, why_size, "vkCreateInstance failed (VkResult %d)", (int)r);
        vk_loader_close(v);
        return false;
    }
    v->destroy_instance = (PFN_vkDestroyInstance)v->get_inst_proc(v->inst, "vkDestroyInstance");
    v->enum_phys = (PFN_vkEnumeratePhysicalDevices)v->get_inst_proc(v->inst, "vkEnumeratePhysicalDevices");
    v->get_phys_props = (PFN_vkGetPhysicalDeviceProperties)v->get_inst_proc(v->inst, "vkGetPhysicalDeviceProperties");
    v->get_phys_props2 = (PFN_vkGetPhysicalDeviceProperties2)v->get_inst_proc(v->inst, "vkGetPhysicalDeviceProperties2");
    v->get_mem_props = (PFN_vkGetPhysicalDeviceMemoryProperties)v->get_inst_proc(v->inst, "vkGetPhysicalDeviceMemoryProperties");
    v->get_qfam_props = (PFN_vkGetPhysicalDeviceQueueFamilyProperties)v->get_inst_proc(v->inst, "vkGetPhysicalDeviceQueueFamilyProperties");
    v->enum_dev_ext = (PFN_vkEnumerateDeviceExtensionProperties)v->get_inst_proc(v->inst, "vkEnumerateDeviceExtensionProperties");
    v->create_device = (PFN_vkCreateDevice)v->get_inst_proc(v->inst, "vkCreateDevice");
    v->get_dev_proc = (PFN_vkGetDeviceProcAddr)v->get_inst_proc(v->inst, "vkGetDeviceProcAddr");
    if (v->enum_phys == NULL || v->get_phys_props == NULL) {
        snprintf(why, why_size, "Vulkan physical device functions missing");
        vk_loader_close(v);
        return false;
    }
    uint32_t n = 0;
    r = v->enum_phys(v->inst, &n, NULL);
    if (r != VK_SUCCESS || n == 0u) {
        snprintf(why, why_size, "no Vulkan physical device (VkResult %d, count %u)", (int)r, n);
        vk_loader_close(v);
        return false;
    }
    if (n > 8u) n = 8u;
    VkPhysicalDevice devs[8];
    r = v->enum_phys(v->inst, &n, devs);
    if ((r != VK_SUCCESS && r != VK_INCOMPLETE) || n == 0u) {
        snprintf(why, why_size, "vkEnumeratePhysicalDevices failed (VkResult %d)", (int)r);
        vk_loader_close(v);
        return false;
    }
    v->phys = devs[0];
    v->get_phys_props(v->phys, &v->props);
    for (uint32_t i = 0; i < n; ++i) {
        VkPhysicalDeviceProperties p;
        v->get_phys_props(devs[i], &p);
        if (p.vendorID == QCOM_VENDOR_ID) {
            v->phys = devs[i];
            v->props = p;
            break;
        }
    }
    return true;
}

static bool vk_has_ext(const VkExtensionProperties* exts, uint32_t count, const char* name) {
    for (uint32_t i = 0; i < count; ++i) {
        if (strcmp(exts[i].extensionName, name) == 0) return true;
    }
    return false;
}

static VkExtensionProperties* vk_list_dev_exts(const VkLoader* v, uint32_t* out_count) {
    *out_count = 0;
    if (v->enum_dev_ext == NULL) return NULL;
    uint32_t n = 0;
    if (v->enum_dev_ext(v->phys, NULL, &n, NULL) != VK_SUCCESS || n == 0u) return NULL;
    VkExtensionProperties* list = (VkExtensionProperties*)calloc(n, sizeof(*list));
    if (list == NULL) return NULL;
    if (v->enum_dev_ext(v->phys, NULL, &n, list) != VK_SUCCESS) {
        free(list);
        return NULL;
    }
    *out_count = n;
    return list;
}

/* ---- Case 1: Device & KGSL identity ---- */

JNIEXPORT jstring JNICALL PROBE_FN(adrenoDeviceIdentity)(JNIEnv* env, jclass cls) {
    (void)cls;
    char platform[64], soc[64], hw[64], model[64], mfg[64], release[32], sdk[32];
    read_sysprop("ro.board.platform", platform, sizeof platform);
    read_sysprop("ro.soc.model", soc, sizeof soc);
    read_sysprop("ro.hardware", hw, sizeof hw);
    read_sysprop("ro.product.model", model, sizeof model);
    read_sysprop("ro.product.manufacturer", mfg, sizeof mfg);
    read_sysprop("ro.build.version.release", release, sizeof release);
    read_sysprop("ro.build.version.sdk", sdk, sizeof sdk);

    char sysfs_model[64], freqs[160], max_clk[48];
    read_sysfs_line("/sys/class/kgsl/kgsl-3d0/gpu_model", sysfs_model, sizeof sysfs_model);
    if (!read_sysfs_line("/sys/class/kgsl/kgsl-3d0/gpu_available_frequencies", freqs, sizeof freqs)) {
        read_sysfs_line("/sys/class/kgsl/kgsl-3d0/devfreq/available_frequencies", freqs, sizeof freqs);
    }
    read_sysfs_line("/sys/class/kgsl/kgsl-3d0/max_gpuclk", max_clk, sizeof max_clk);

    ReportNote("adreno.device: manufacturer=%s; model=%s; platform=%s; soc=%s; hardware=%s; android=%s; sdk=%s; sysfs_model=%s; max_gpuclk=%s; freqs=%s",
               mfg, model, platform, soc, hw, release, sdk, sysfs_model, max_clk, freqs);

    int kfd = open("/dev/kgsl-3d0", O_RDWR);
    int open_err = errno;
    const char* open_mode = "rw";
    if (kfd < 0 && (open_err == EACCES || open_err == EPERM)) {
        kfd = open("/dev/kgsl-3d0", O_RDONLY);
        open_err = errno;
        open_mode = "ro";
    }
    if (kfd < 0) {
        return probe_string(env, "SKIP|cannot open /dev/kgsl-3d0: %s (errno %d)", strerror(open_err), open_err);
    }

    struct adreno_kgsl_devinfo di;
    memset(&di, 0, sizeof di);
    int rc = kgsl_getprop(kfd, KGSL_PROP_DEVICE_INFO, &di, sizeof di);
    if (rc != 0) {
        close(kfd);
        return probe_string(env, "SKIP|KGSL_PROP_DEVICE_INFO refused: %s (errno %d)", strerror(-rc), -rc);
    }

    unsigned int ubwc_mode = 0u, hbb = 0u, bitness = 0u, min_access = 0u, vk_dev_id = 0u;
    uint64_t uche_gmem = 0u, va64_size = 0u;
    struct adreno_kgsl_gpu_model kgsl_model;
    memset(&kgsl_model, 0, sizeof kgsl_model);
    struct adreno_kgsl_version ver;
    memset(&ver, 0, sizeof ver);

    bool has_ubwc = kgsl_getprop(kfd, KGSL_PROP_UBWC_MODE, &ubwc_mode, sizeof ubwc_mode) == 0;
    bool has_hbb = kgsl_getprop(kfd, KGSL_PROP_HIGHEST_BANK_BIT, &hbb, sizeof hbb) == 0;
    bool has_uche = kgsl_getprop(kfd, KGSL_PROP_UCHE_GMEM_VADDR, &uche_gmem, sizeof uche_gmem) == 0;
    bool has_bitness = kgsl_getprop(kfd, KGSL_PROP_DEVICE_BITNESS, &bitness, sizeof bitness) == 0;
    bool has_min_access = kgsl_getprop(kfd, KGSL_PROP_MIN_ACCESS_LENGTH, &min_access, sizeof min_access) == 0;
    bool has_model = kgsl_getprop(kfd, KGSL_PROP_GPU_MODEL, &kgsl_model, sizeof kgsl_model) == 0;
    bool has_vk_id = kgsl_getprop(kfd, KGSL_PROP_VK_DEVICE_ID, &vk_dev_id, sizeof vk_dev_id) == 0;
    bool has_va64 = kgsl_getprop(kfd, KGSL_PROP_GPU_VA64_SIZE, &va64_size, sizeof va64_size) == 0;
    bool has_ver = kgsl_getprop(kfd, KGSL_PROP_VERSION, &ver, sizeof ver) == 0;
    close(kfd);

    kgsl_model.gpu_model[sizeof(kgsl_model.gpu_model) - 1u] = '\0';
    sanitize_token(kgsl_model.gpu_model);

    char s_ubwc[24], s_hbb[24], s_uche[32], s_bit[24], s_min[24], s_vk[24], s_va64[32], s_ver[40];
    if (has_ubwc) snprintf(s_ubwc, sizeof s_ubwc, "%u", ubwc_mode);
    else snprintf(s_ubwc, sizeof s_ubwc, "unsupported");
    if (has_hbb) snprintf(s_hbb, sizeof s_hbb, "%u", hbb);
    else snprintf(s_hbb, sizeof s_hbb, "unsupported");
    if (has_uche) snprintf(s_uche, sizeof s_uche, "0x%" PRIx64, uche_gmem);
    else snprintf(s_uche, sizeof s_uche, "unsupported");
    if (has_bitness) snprintf(s_bit, sizeof s_bit, "%u", bitness);
    else snprintf(s_bit, sizeof s_bit, "unsupported");
    if (has_min_access) snprintf(s_min, sizeof s_min, "%u", min_access);
    else snprintf(s_min, sizeof s_min, "unsupported");
    if (has_vk_id) snprintf(s_vk, sizeof s_vk, "0x%08x", vk_dev_id);
    else snprintf(s_vk, sizeof s_vk, "unsupported");
    if (has_va64) snprintf(s_va64, sizeof s_va64, "0x%" PRIx64, va64_size);
    else snprintf(s_va64, sizeof s_va64, "unsupported");
    if (has_ver) snprintf(s_ver, sizeof s_ver, "%u.%u/%u.%u", ver.drv_major, ver.drv_minor, ver.dev_major, ver.dev_minor);
    else snprintf(s_ver, sizeof s_ver, "unsupported");

    ReportNote("adreno.kgsl: open=%s; chip_id=0x%08x; gpu_id=%u; device_id=%u; mmu=%u; gmem_base=0x%lx; gmem_size=%zu; ubwc_mode=%s; highest_bank_bit=%s; uche_gmem_vaddr=%s; bitness=%s; min_access=%s; vk_device_id=%s; va64_size=%s; kgsl_ver=%s; kgsl_model=%s",
               open_mode, di.chip_id, di.gpu_id, di.device_id, di.mmu_enabled, di.gmem_gpubaseaddr, di.gmem_sizebytes,
               s_ubwc, s_hbb, s_uche, s_bit, s_min, s_vk, s_va64, s_ver,
               has_model && kgsl_model.gpu_model[0] != '\0' ? kgsl_model.gpu_model : "unsupported");

    if (di.chip_id == 0u) {
        return probe_string(env, "FAIL|KGSL_PROP_DEVICE_INFO returned chip_id 0");
    }
    return probe_string(env, "PASS|chip_id=0x%08x gpu_id=%u gmem=%zu", di.chip_id, di.gpu_id, di.gmem_sizebytes);
}

/* ---- Case 2: Vulkan physical device & extensions ---- */

JNIEXPORT jstring JNICALL PROBE_FN(adrenoVulkanInfo)(JNIEnv* env, jclass cls) {
    (void)cls;
    VkLoader v;
    char why[160] = "";
    if (!vk_loader_open(&v, why, sizeof why)) {
        return probe_string(env, "SKIP|%s", why);
    }

    uint32_t ext_count = 0;
    VkExtensionProperties* exts = vk_list_dev_exts(&v, &ext_count);
    bool has_ahb = vk_has_ext(exts, ext_count, "VK_ANDROID_external_memory_android_hardware_buffer");
    bool has_foreign = vk_has_ext(exts, ext_count, "VK_EXT_queue_family_foreign");
    bool has_ext_mem = vk_has_ext(exts, ext_count, "VK_KHR_external_memory");
    bool has_ycbcr = vk_has_ext(exts, ext_count, "VK_KHR_sampler_ycbcr_conversion");
    bool has_ded = vk_has_ext(exts, ext_count, "VK_KHR_dedicated_allocation");
    bool has_req2 = vk_has_ext(exts, ext_count, "VK_KHR_get_memory_requirements2");
    bool has_drm_mod = vk_has_ext(exts, ext_count, "VK_EXT_image_drm_format_modifier");
    bool has_fc = vk_has_ext(exts, ext_count, "VK_KHR_shader_float_controls") ||
                  v.props.apiVersion >= VK_API_VERSION_1_2;
    bool has_dp4a = vk_has_ext(exts, ext_count, "VK_KHR_shader_integer_dot_product") ||
                    v.props.apiVersion >= VK_API_VERSION_1_3;
    free(exts);

    int f16_preserve = -1, f16_ftz = -1, dp4_signed = -1, dp4_unsigned = -1, dp4_mixed = -1;
    uint32_t subgroup_size = 0u;
    if (v.get_phys_props2 != NULL && v.props.apiVersion >= VK_API_VERSION_1_1) {
        VkPhysicalDeviceProperties2 p2;
        VkPhysicalDeviceSubgroupProperties sg;
        VkPhysicalDeviceFloatControlsProperties fc;
        VkPhysicalDeviceShaderIntegerDotProductProperties dp;
        memset(&p2, 0, sizeof p2);
        memset(&sg, 0, sizeof sg);
        memset(&fc, 0, sizeof fc);
        memset(&dp, 0, sizeof dp);
        p2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        sg.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;
        fc.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT_CONTROLS_PROPERTIES;
        dp.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_INTEGER_DOT_PRODUCT_PROPERTIES;
        p2.pNext = &sg;
        void** tail = &sg.pNext;
        if (has_fc) {
            *tail = &fc;
            tail = &fc.pNext;
        }
        if (has_dp4a) {
            *tail = &dp;
            tail = &dp.pNext;
        }
        v.get_phys_props2(v.phys, &p2);
        subgroup_size = sg.subgroupSize;
        if (has_fc) {
            f16_preserve = fc.shaderDenormPreserveFloat16 ? 1 : 0;
            f16_ftz = fc.shaderDenormFlushToZeroFloat16 ? 1 : 0;
        }
        if (has_dp4a) {
            dp4_signed = dp.integerDotProduct4x8BitPackedSignedAccelerated ? 1 : 0;
            dp4_unsigned = dp.integerDotProduct4x8BitPackedUnsignedAccelerated ? 1 : 0;
            dp4_mixed = dp.integerDotProduct4x8BitPackedMixedSignednessAccelerated ? 1 : 0;
        }
    }

    char name[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE];
    snprintf(name, sizeof name, "%s", v.props.deviceName);
    sanitize_token(name);

    ReportNote("adreno.vulkan: vendor_id=0x%04x; device_id=0x%08x; device_type=%u; api=%u.%u.%u; driver=0x%08x; name=%s; ahb_ext=%d; foreign_ext=%d; ext_mem=%d; ycbcr=%d; ded_alloc=%d; mem_req2=%d; drm_mod_ext=%d; cs_shared_mem=%u; max_img_2d=%u; subgroup_size=%u; f16_denorm_preserve=%d; f16_denorm_ftz=%d; dp4a_signed=%d; dp4a_unsigned=%d; dp4a_mixed=%d",
               v.props.vendorID, v.props.deviceID, (unsigned)v.props.deviceType,
               VK_VERSION_MAJOR(v.props.apiVersion), VK_VERSION_MINOR(v.props.apiVersion),
               VK_VERSION_PATCH(v.props.apiVersion), v.props.driverVersion, name,
               has_ahb ? 1 : 0, has_foreign ? 1 : 0, has_ext_mem ? 1 : 0, has_ycbcr ? 1 : 0,
               has_ded ? 1 : 0, has_req2 ? 1 : 0, has_drm_mod ? 1 : 0,
               v.props.limits.maxComputeSharedMemorySize, v.props.limits.maxImageDimension2D,
               subgroup_size, f16_preserve, f16_ftz, dp4_signed, dp4_unsigned, dp4_mixed);

    uint32_t vid = v.props.vendorID;
    uint32_t did = v.props.deviceID;
    vk_loader_close(&v);
    return probe_string(env, "PASS|vendor=0x%04x device=0x%08x ahb=%d", vid, did, has_ahb ? 1 : 0);
}

/* ---- Case 3: AHardwareBuffer / Gralloc scanout & UBWC probe (after xspe's ahbprobe.c) ---- */

static const char* classify_ahb_layout(uint32_t h, uint32_t stride, int64_t bytes, const UbwcLayout* u) {
    if (bytes < 0) return "unknown_size";
    uint64_t lin32 = (uint64_t)stride * 4u * align_up(h, 32u);
    uint64_t lin32_pg = (lin32 + 4095u) / 4096u * 4096u;
    uint64_t lintight = (uint64_t)stride * 4u * h;
    uint64_t lintight_pg = (lintight + 4095u) / 4096u * 4096u;
    if ((uint64_t)bytes == u->total_size && stride * 4u == u->color_pitch) {
        return "ubwc_match";
    }
    if ((uint64_t)bytes == lin32 || (uint64_t)bytes == lin32_pg) {
        return "linear_align32";
    }
    if ((uint64_t)bytes == lintight || (uint64_t)bytes == lintight_pg) {
        return "linear_tight";
    }
    return "other";
}

static bool probe_cpu_linear_sentinel(const AhbApi* api, char* status, size_t status_size) {
    if (api->lock == NULL || api->unlock == NULL) {
        snprintf(status, status_size, "skipped_no_lock");
        return false;
    }
    AHardwareBuffer_Desc d;
    memset(&d, 0, sizeof d);
    d.width = 64u;
    d.height = 64u;
    d.layers = 1u;
    d.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
    d.usage = AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN | AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT |
              AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE;
    AHardwareBuffer* b = NULL;
    if (api->allocate(&d, &b) != 0 || b == NULL) {
        snprintf(status, status_size, "alloc_refused");
        return false;
    }
    api->describe(b, &d);
    if (d.stride < 64u) {
        api->release(b);
        snprintf(status, status_size, "bad_stride(%u)", d.stride);
        return false;
    }
    void* ptr = NULL;
    if (api->lock(b, AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN, -1, NULL, &ptr) != 0 || ptr == NULL) {
        api->release(b);
        snprintf(status, status_size, "lock_refused");
        return false;
    }
    uint32_t* px = (uint32_t*)ptr;
    for (uint32_t y = 0; y < 64u; ++y) {
        for (uint32_t x = 0; x < 64u; ++x) {
            px[(size_t)y * d.stride + x] = 0xFF000000u | (y << 16) | (x << 8) | ((x ^ y) & 0xFFu);
        }
    }
    px[0] = 0xDEADBEEFu;
    px[1] = 0x11223344u;
    api->unlock(b, NULL);

    AhbHandle h;
    if (!ahb_inspect_handle(api, b, &h)) {
        api->release(b);
        snprintf(status, status_size, "no_handle");
        return false;
    }
    int64_t sz = dmabuf_size_bytes(h.fd);
    bool ok = false;
    if (sz >= (int64_t)((size_t)d.stride * 64u * 4u)) {
        void* raw = mmap(NULL, (size_t)sz, PROT_READ, MAP_SHARED, h.fd, 0);
        if (raw != MAP_FAILED) {
            struct dma_buf_sync sync = {DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ};
            (void)ioctl(h.fd, DMA_BUF_IOCTL_SYNC, &sync);
            const uint32_t* rpx = (const uint32_t*)raw;
            uint32_t first_px = rpx[0];
            bool row0 = first_px == 0xDEADBEEFu && rpx[1] == 0x11223344u;
            bool row1 = rpx[d.stride] == (0xFF000000u | (1u << 16) | 1u);
            bool row63 = rpx[63u * d.stride + 63u] == (0xFF000000u | (63u << 16) | (63u << 8));
            sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
            (void)ioctl(h.fd, DMA_BUF_IOCTL_SYNC, &sync);
            munmap(raw, (size_t)sz);
            ok = row0 && row1 && row63;
            snprintf(status, status_size, ok ? "linear_verified" : "non_linear_raw(0x%08x)", first_px);
        } else {
            snprintf(status, status_size, "mmap_failed(errno=%d)", errno);
        }
    } else {
        snprintf(status, status_size, "size_too_small(%lld)", (long long)sz);
    }
    ahb_handle_close(&h);
    api->release(b);
    return ok;
}

JNIEXPORT jstring JNICALL PROBE_FN(adrenoAhbGralloc)(JNIEnv* env, jclass cls) {
    (void)cls;
    AhbApi api;
    if (!ahb_load(&api)) {
        return probe_string(env, "SKIP|AHardwareBuffer API unavailable in libandroid.so");
    }

    static const uint32_t SIZES[][2] = {
        {1280u, 720u}, {1920u, 1080u}, {2400u, 1080u}, {1080u, 2400u},
        {640u, 448u},  {512u, 512u},   {100u, 100u},   {64u, 64u},
        {2049u, 129u}, {1u, 1u},
    };
    static const struct {
        const char* name;
        uint64_t usage;
    } USAGES[] = {
        {"android_sc", AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE |
                           AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY},
        {"android_sc+vendor0", AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE |
                                   AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY | AHB_USAGE_VENDOR_0},
        {"gpu", AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE},
        {"cpu_write+gpu", AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN | AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT |
                              AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE},
    };

    uint32_t total_ok = 0u, sc_ubwc_n = 0u, sc_total_n = 0u, v0_ubwc_n = 0u, v0_total_n = 0u;
    uint32_t handle_magic = 0u;
    int ubwc_bit_idx = -1;
    const char* sc_720_layout = "untested";
    const char* v0_720_layout = "untested";
    uint32_t sc_720_stride = 0u, v0_720_stride = 0u;

    for (size_t u = 0; u < sizeof(USAGES) / sizeof(USAGES[0]); ++u) {
        for (size_t i = 0; i < sizeof(SIZES) / sizeof(SIZES[0]); ++i) {
            uint32_t w = SIZES[i][0], h = SIZES[i][1];
            /* For cpu_write+gpu only probe representative sizes to keep report concise */
            if (u == 3u && !((w == 64u && h == 64u) || (w == 1280u && h == 720u))) continue;

            AHardwareBuffer_Desc d;
            memset(&d, 0, sizeof d);
            d.width = w;
            d.height = h;
            d.layers = 1u;
            d.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
            d.usage = USAGES[u].usage;
            AHardwareBuffer* b = NULL;
            int alloc_rc = api.allocate(&d, &b);
            if (alloc_rc != 0 || b == NULL) {
                if (w == 1280u && h == 720u) {
                    ReportNote("adreno.ahb.probe: usage=%s; fmt=RGBA8; size=%ux%u; alloc_rc=%d",
                               USAGES[u].name, w, h, alloc_rc);
                }
                continue;
            }
            ++total_ok;
            api.describe(b, &d);
            AhbHandle hh;
            bool got_h = ahb_inspect_handle(&api, b, &hh);
            int64_t bytes = got_h ? dmabuf_size_bytes(hh.fd) : -1;
            UbwcLayout ul = ubwc_layout_cpp4(w, h);
            const char* layout = classify_ahb_layout(h, d.stride, bytes, &ul);

            bool ubwc_bit = false;
            if (got_h && hh.nints >= 2u) {
                if (handle_magic == 0u) handle_magic = hh.ints[0];
                if (hh.ints[0] == GRALLOC_GMSM && (hh.ints[1] & GRALLOC_PRIV_UBWC_ALIGNED) != 0u) {
                    ubwc_bit = true;
                    ubwc_bit_idx = 1;
                } else if (hh.nints >= 3u && (hh.ints[2] & GRALLOC_PRIV_UBWC_ALIGNED) != 0u) {
                    ubwc_bit = true;
                    ubwc_bit_idx = 2;
                }
            }

            if (u == 0u && !(w == 1u && h == 1u)) {
                ++sc_total_n;
                if (strcmp(layout, "ubwc_match") == 0 || ubwc_bit) ++sc_ubwc_n;
            }
            if (u == 1u && !(w == 1u && h == 1u)) {
                ++v0_total_n;
                if (strcmp(layout, "ubwc_match") == 0) ++v0_ubwc_n;
            }
            if (w == 1280u && h == 720u) {
                if (u == 0u) {
                    sc_720_layout = layout;
                    sc_720_stride = d.stride;
                } else if (u == 1u) {
                    v0_720_layout = layout;
                    v0_720_stride = d.stride;
                }
            }

            bool emit = (w == 1280u && h == 720u) || (w == 1920u && h == 1080u) ||
                        (w == 64u && h == 64u) || (w == 1u && h == 1u) ||
                        strcmp(layout, "other") == 0;
            if (emit) {
                ReportNote("adreno.ahb.probe: usage=%s; fmt=RGBA8; size=%ux%u; stride=%u; bytes=%lld; nfds=%u; nints=%u; ints=%08x,%08x,%08x,%08x; ubwc_bit=%d; layout=%s; ubwc_flag_size=%u; ubwc_pitch=%u; ubwc_total=%u",
                           USAGES[u].name, w, h, d.stride, (long long)bytes, hh.nfds, hh.nints,
                           hh.ints[0], hh.ints[1], hh.ints[2], hh.ints[3], ubwc_bit ? 1 : 0, layout,
                           ul.flag_size, ul.color_pitch, ul.total_size);
            }
            ahb_handle_close(&hh);
            api.release(b);
        }
    }

    /* Also probe RGBX8 at 1280x720 for android_sc and android_sc+vendor0 */
    for (size_t u = 0; u < 2u; ++u) {
        AHardwareBuffer_Desc d;
        memset(&d, 0, sizeof d);
        d.width = 1280u;
        d.height = 720u;
        d.layers = 1u;
        d.format = AHARDWAREBUFFER_FORMAT_R8G8B8X8_UNORM;
        d.usage = USAGES[u].usage;
        AHardwareBuffer* b = NULL;
        if (api.allocate(&d, &b) == 0 && b != NULL) {
            api.describe(b, &d);
            AhbHandle hh;
            bool got_h = ahb_inspect_handle(&api, b, &hh);
            int64_t bytes = got_h ? dmabuf_size_bytes(hh.fd) : -1;
            UbwcLayout ul = ubwc_layout_cpp4(1280u, 720u);
            const char* layout = classify_ahb_layout(720u, d.stride, bytes, &ul);
            ReportNote("adreno.ahb.probe: usage=%s; fmt=RGBX8; size=1280x720; stride=%u; bytes=%lld; nfds=%u; nints=%u; ints=%08x,%08x,%08x,%08x; layout=%s; ubwc_flag_size=%u; ubwc_pitch=%u; ubwc_total=%u",
                       USAGES[u].name, d.stride, (long long)bytes, hh.nfds, hh.nints,
                       hh.ints[0], hh.ints[1], hh.ints[2], hh.ints[3], layout,
                       ul.flag_size, ul.color_pitch, ul.total_size);
            ahb_handle_close(&hh);
            api.release(b);
        }
    }

    char cpu_status[64] = "";
    (void)probe_cpu_linear_sentinel(&api, cpu_status, sizeof cpu_status);
    ahb_unload(&api);

    /* scanout_ubwc is true if either default android_sc or android_sc+vendor0 produces UBWC layout */
    bool scanout_ubwc = (v0_total_n > 0u && v0_ubwc_n == v0_total_n) ||
                        (sc_total_n > 0u && sc_ubwc_n == sc_total_n);

    ReportNote("adreno.ahb.summary: scanout_ubwc=%s; sc_720_layout=%s; sc_720_stride=%u; v0_720_layout=%s; v0_720_stride=%u; sc_ubwc=%u/%u; v0_ubwc_match=%u/%u; handle_magic=0x%08x; ubwc_bit_idx=%d; cpu_linear=%s",
               scanout_ubwc ? "true" : "false", sc_720_layout, sc_720_stride, v0_720_layout, v0_720_stride,
               sc_ubwc_n, sc_total_n, v0_ubwc_n, v0_total_n, handle_magic, ubwc_bit_idx, cpu_status);

    if (total_ok == 0u) {
        return probe_string(env, "FAIL|no AHardwareBuffer allocation succeeded");
    }
    return probe_string(env, "PASS|ok=%u v0_ubwc=%u/%u cpu=%s", total_ok, v0_ubwc_n, v0_total_n, cpu_status);
}

/* ---- Case 4: Vulkan UBWC plane layout & AHB import (after xspe's ubwcvk.c) ---- */

typedef struct {
    VkDevice dev;
    VkQueue queue;
    uint32_t qfam;
    VkCommandPool pool;
    PFN_vkDestroyDevice destroy_device;
    PFN_vkGetDeviceQueue get_queue;
    PFN_vkCreateCommandPool create_pool;
    PFN_vkDestroyCommandPool destroy_pool;
    PFN_vkAllocateCommandBuffers alloc_cb;
    PFN_vkFreeCommandBuffers free_cb;
    PFN_vkBeginCommandBuffer begin_cb;
    PFN_vkEndCommandBuffer end_cb;
    PFN_vkCmdPipelineBarrier cmd_barrier;
    PFN_vkCmdCopyBufferToImage cmd_copy_b2i;
    PFN_vkCmdCopyImageToBuffer cmd_copy_i2b;
    PFN_vkQueueSubmit queue_submit;
    PFN_vkQueueWaitIdle queue_wait_idle;
    PFN_vkCreateBuffer create_buffer;
    PFN_vkDestroyBuffer destroy_buffer;
    PFN_vkGetBufferMemoryRequirements get_buf_req;
    PFN_vkCreateImage create_image;
    PFN_vkDestroyImage destroy_image;
    PFN_vkGetImageSubresourceLayout get_img_layout;
    PFN_vkAllocateMemory alloc_mem;
    PFN_vkFreeMemory free_mem;
    PFN_vkBindBufferMemory bind_buf_mem;
    PFN_vkBindImageMemory bind_img_mem;
    PFN_vkMapMemory map_mem;
    PFN_vkUnmapMemory unmap_mem;
    PFN_vkGetAndroidHardwareBufferPropertiesANDROID get_ahb_props;
} VkDevApi;

static int vk_find_mem_type(const VkLoader* v, uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties mp;
    v->get_mem_props(v->phys, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if ((bits & (1u << i)) != 0u && (mp.memoryTypes[i].propertyFlags & want) == want) {
            return (int)i;
        }
    }
    return -1;
}

static size_t count_nonzero(const uint8_t* p, size_t lo, size_t hi) {
    size_t n = 0;
    for (size_t i = lo; i < hi; ++i) n += p[i] != 0u;
    return n;
}

static bool vk_make_host_buf(const VkLoader* v, const VkDevApi* d, VkDeviceSize sz, VkBufferUsageFlags usage,
                             VkBuffer* buf, VkDeviceMemory* mem, void** ptr) {
    *buf = VK_NULL_HANDLE;
    *mem = VK_NULL_HANDLE;
    *ptr = NULL;
    VkBufferCreateInfo bi;
    memset(&bi, 0, sizeof bi);
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = sz;
    bi.usage = usage;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (d->create_buffer(d->dev, &bi, NULL, buf) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    d->get_buf_req(d->dev, *buf, &req);
    int mt = vk_find_mem_type(v, req.memoryTypeBits,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mt < 0) return false;
    VkMemoryAllocateInfo ai;
    memset(&ai, 0, sizeof ai);
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = (uint32_t)mt;
    if (d->alloc_mem(d->dev, &ai, NULL, mem) != VK_SUCCESS) return false;
    if (d->bind_buf_mem(d->dev, *buf, *mem, 0) != VK_SUCCESS) return false;
    if (d->map_mem(d->dev, *mem, 0, sz, 0, ptr) != VK_SUCCESS) return false;
    return true;
}

static void vk_img_barrier(const VkDevApi* d, VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b;
    memset(&b, 0, sizeof b);
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = 1u;
    b.subresourceRange.layerCount = 1u;
    d->cmd_barrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &b);
}

/* mode: 0 = pseudo-random (incompressible), 1 = solid color, 2 = 16x4-block checkerboard */
static int run_ubwcvk_case(const AhbApi* ahb_api, const VkLoader* v, const VkDevApi* d, const char* label,
                           uint64_t usage, uint32_t w, uint32_t h, int pattern_mode, char* err, size_t err_size) {
    AHardwareBuffer_Desc desc;
    memset(&desc, 0, sizeof desc);
    desc.width = w;
    desc.height = h;
    desc.layers = 1u;
    desc.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
    desc.usage = usage;
    AHardwareBuffer* ahb = NULL;
    if (ahb_api->allocate(&desc, &ahb) != 0 || ahb == NULL) {
        ReportNote("adreno.ubwcvk: case=%s; size=%ux%u; status=alloc_refused", label, w, h);
        return 0; /* non-fatal if vendor0 refused */
    }
    ahb_api->describe(ahb, &desc);
    AhbHandle hh;
    bool got_h = ahb_inspect_handle(ahb_api, ahb, &hh);
    int64_t raw_size = got_h ? dmabuf_size_bytes(hh.fd) : -1;

    VkAndroidHardwareBufferFormatPropertiesANDROID fp;
    memset(&fp, 0, sizeof fp);
    fp.sType = VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_FORMAT_PROPERTIES_ANDROID;
    VkAndroidHardwareBufferPropertiesANDROID hp;
    memset(&hp, 0, sizeof hp);
    hp.sType = VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID;
    hp.pNext = &fp;

    VkImage img = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE, sm = VK_NULL_HANDLE, rm = VK_NULL_HANDLE;
    VkBuffer sb = VK_NULL_HANDLE, rb = VK_NULL_HANDLE;
    VkCommandBuffer cb = VK_NULL_HANDLE;
    void *sp = NULL, *rp = NULL;
    int result = 0;

    VkResult r = d->get_ahb_props(d->dev, ahb, &hp);
    if (r != VK_SUCCESS) {
        snprintf(err, err_size, "%s: vkGetAndroidHardwareBufferPropertiesANDROID failed (%d)", label, (int)r);
        result = -1;
        goto cleanup;
    }

    VkExternalMemoryImageCreateInfo emi;
    memset(&emi, 0, sizeof emi);
    emi.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    emi.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;

    VkImageCreateInfo ii;
    memset(&ii, 0, sizeof ii);
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.pNext = &emi;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_R8G8B8A8_UNORM;
    ii.extent.width = w;
    ii.extent.height = h;
    ii.extent.depth = 1u;
    ii.mipLevels = 1u;
    ii.arrayLayers = 1u;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    r = d->create_image(d->dev, &ii, NULL, &img);
    if (r != VK_SUCCESS) {
        snprintf(err, err_size, "%s: vkCreateImage failed (%d)", label, (int)r);
        result = -1;
        goto cleanup;
    }

    int mt = vk_find_mem_type(v, hp.memoryTypeBits, 0);
    if (mt < 0) {
        snprintf(err, err_size, "%s: no memory type for bits 0x%x", label, hp.memoryTypeBits);
        result = -1;
        goto cleanup;
    }

    VkImportAndroidHardwareBufferInfoANDROID imp;
    memset(&imp, 0, sizeof imp);
    imp.sType = VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID;
    imp.buffer = ahb;

    VkMemoryDedicatedAllocateInfo ded;
    memset(&ded, 0, sizeof ded);
    ded.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
    ded.pNext = &imp;
    ded.image = img;

    VkMemoryAllocateInfo ai;
    memset(&ai, 0, sizeof ai);
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.pNext = &ded;
    ai.allocationSize = hp.allocationSize;
    ai.memoryTypeIndex = (uint32_t)mt;

    r = d->alloc_mem(d->dev, &ai, NULL, &mem);
    if (r != VK_SUCCESS) {
        snprintf(err, err_size, "%s: vkAllocateMemory(import AHB) failed (%d)", label, (int)r);
        result = -1;
        goto cleanup;
    }
    r = d->bind_img_mem(d->dev, img, mem, 0);
    if (r != VK_SUCCESS) {
        snprintf(err, err_size, "%s: vkBindImageMemory failed (%d)", label, (int)r);
        result = -1;
        goto cleanup;
    }

    size_t bytes = (size_t)w * (size_t)h * 4u;
    if (!vk_make_host_buf(v, d, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &sb, &sm, &sp) ||
        !vk_make_host_buf(v, d, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &rb, &rm, &rp)) {
        snprintf(err, err_size, "%s: staging buffer allocation failed", label);
        result = -1;
        goto cleanup;
    }

    uint8_t* src = (uint8_t*)sp;
    if (pattern_mode == 0) {
        /* Deterministic xorshift32 pseudo-random incompressible payload */
        uint32_t s = 0x12345678u;
        for (size_t i = 0; i < bytes; ++i) {
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            src[i] = (uint8_t)(s & 0xFFu);
        }
    } else if (pattern_mode == 1) {
        static const uint8_t SOLID[4] = {0xC0u, 0x80u, 0x20u, 0xFFu};
        for (size_t i = 0; i < bytes; ++i) src[i] = SOLID[i & 3u];
    } else {
        /* 16x4 UBWC macroblock checkerboard of two solid colours */
        static const uint8_t C0[4] = {0x20u, 0x60u, 0xE0u, 0xFFu};
        static const uint8_t C1[4] = {0xE0u, 0x40u, 0x20u, 0xFFu};
        for (uint32_t y = 0; y < h; ++y) {
            for (uint32_t x = 0; x < w; ++x) {
                const uint8_t* c = (((x / 16u) ^ (y / 4u)) & 1u) ? C1 : C0;
                memcpy(src + ((size_t)y * w + x) * 4u, c, 4u);
            }
        }
    }
    memset(rp, 0, bytes);

    VkCommandBufferAllocateInfo cai;
    memset(&cai, 0, sizeof cai);
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.commandPool = d->pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1u;
    r = d->alloc_cb(d->dev, &cai, &cb);
    if (r != VK_SUCCESS) {
        snprintf(err, err_size, "%s: vkAllocateCommandBuffers failed (%d)", label, (int)r);
        result = -1;
        goto cleanup;
    }

    VkCommandBufferBeginInfo cbi;
    memset(&cbi, 0, sizeof cbi);
    cbi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VkBufferImageCopy bic;
    memset(&bic, 0, sizeof bic);
    bic.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    bic.imageSubresource.layerCount = 1u;
    bic.imageExtent.width = w;
    bic.imageExtent.height = h;
    bic.imageExtent.depth = 1u;

    d->begin_cb(cb, &cbi);
    vk_img_barrier(d, cb, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    d->cmd_copy_b2i(cb, sb, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &bic);
    vk_img_barrier(d, cb, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    d->cmd_copy_i2b(cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb, 1u, &bic);
    vk_img_barrier(d, cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
    d->end_cb(cb);

    VkSubmitInfo si;
    memset(&si, 0, sizeof si);
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1u;
    si.pCommandBuffers = &cb;
    r = d->queue_submit(d->queue, 1u, &si, VK_NULL_HANDLE);
    if (r == VK_SUCCESS) r = d->queue_wait_idle(d->queue);
    if (r != VK_SUCCESS) {
        snprintf(err, err_size, "%s: Vulkan submit/wait failed (%d)", label, (int)r);
        result = -1;
        goto cleanup;
    }

    bool readback_ok = memcmp(sp, rp, bytes) == 0;
    if (!readback_ok) {
        snprintf(err, err_size, "%s: Vulkan readback differed from uploaded pixels", label);
        result = 1;
    }

    UbwcLayout ul = ubwc_layout_cpp4(w, h);
    if (got_h && raw_size > 0) {
        uint8_t* raw = (uint8_t*)mmap(NULL, (size_t)raw_size, PROT_READ, MAP_SHARED, hh.fd, 0);
        if (raw != MAP_FAILED) {
            struct dma_buf_sync sync = {DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ};
            (void)ioctl(hh.fd, DMA_BUF_IOCTL_SYNC, &sync);
            if ((usage & AHB_USAGE_VENDOR_0) != 0ULL && (uint64_t)raw_size >= ul.total_size) {
                size_t f_used = (size_t)ul.flag_pitch * ((h + 3u) / 4u);
                size_t c_used = (size_t)ul.color_pitch * h;
                size_t nz_flag = count_nonzero(raw, 0u, f_used);
                size_t nz_fpad = count_nonzero(raw, f_used, ul.flag_size);
                size_t nz_col = count_nonzero(raw, ul.flag_size, ul.flag_size + c_used);
                size_t nz_cpad = count_nonzero(raw, ul.flag_size + c_used, ul.flag_size + ul.color_size);
                size_t nz_tail = count_nonzero(raw, ul.flag_size + ul.color_size, (size_t)raw_size);
                ReportNote("adreno.ubwcvk: case=%s; size=%ux%u; bytes=%lld; layout_total=%u; stride=%u; alloc_size=%" PRIu64 "; mem_bits=0x%x; readback=%s; flag_off=0; flag_pitch=%u; flag_size=%u; color_off=%u; color_pitch=%u; nz_flag=%zu/%zu; nz_flag_pad=%zu; nz_color=%zu/%zu; nz_color_pad=%zu; nz_tail=%zu",
                           label, w, h, (long long)raw_size, ul.total_size, desc.stride, (uint64_t)hp.allocationSize,
                           hp.memoryTypeBits, readback_ok ? "ok" : "mismatch", ul.flag_pitch, ul.flag_size,
                           ul.flag_size, ul.color_pitch, nz_flag, f_used, nz_fpad, nz_col, c_used, nz_cpad, nz_tail);
            } else {
                VkSubresourceLayout sub_layout;
                memset(&sub_layout, 0, sizeof sub_layout);
                bool has_sub = false;
                if (d->get_img_layout != NULL) {
                    VkImageCreateInfo li = ii;
                    li.tiling = VK_IMAGE_TILING_LINEAR;
                    VkImage limg = VK_NULL_HANDLE;
                    if (d->create_image(d->dev, &li, NULL, &limg) == VK_SUCCESS && limg != VK_NULL_HANDLE) {
                        VkImageSubresource sr = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u};
                        d->get_img_layout(d->dev, limg, &sr, &sub_layout);
                        has_sub = true;
                        d->destroy_image(d->dev, limg, NULL);
                    }
                }
                size_t lp = (size_t)desc.stride * 4u;
                size_t used = lp * h;
                if (used > (size_t)raw_size) used = (size_t)raw_size;
                size_t nz_used = count_nonzero(raw, 0u, used);
                size_t nz_tail = count_nonzero(raw, used, (size_t)raw_size);
                bool row0_eq = (size_t)raw_size >= (size_t)w * 4u && memcmp(raw, sp, (size_t)w * 4u) == 0;
                ReportNote("adreno.ubwcvk: case=%s; size=%ux%u; bytes=%lld; stride=%u; alloc_size=%" PRIu64 "; mem_bits=0x%x; vk_linear_pitch=%" PRIu64 "; vk_linear_size=%" PRIu64 "; readback=%s; nz_rows=%zu/%zu; nz_tail=%zu; first_row_linear=%s",
                           label, w, h, (long long)raw_size, desc.stride, (uint64_t)hp.allocationSize,
                           hp.memoryTypeBits, has_sub ? (uint64_t)sub_layout.rowPitch : (uint64_t)0u,
                           has_sub ? (uint64_t)sub_layout.size : (uint64_t)0u,
                           readback_ok ? "ok" : "mismatch", nz_used, used, nz_tail,
                           row0_eq ? "yes" : "no");
            }
            sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
            (void)ioctl(hh.fd, DMA_BUF_IOCTL_SYNC, &sync);
            munmap(raw, (size_t)raw_size);
        } else {
            ReportNote("adreno.ubwcvk: case=%s; size=%ux%u; bytes=%lld; stride=%u; alloc_size=%" PRIu64 "; readback=%s; mmap=failed(errno=%d)",
                       label, w, h, (long long)raw_size, desc.stride, (uint64_t)hp.allocationSize,
                       readback_ok ? "ok" : "mismatch", errno);
        }
    }

cleanup:
    if (cb != VK_NULL_HANDLE) d->free_cb(d->dev, d->pool, 1u, &cb);
    if (sp != NULL) d->unmap_mem(d->dev, sm);
    if (rp != NULL) d->unmap_mem(d->dev, rm);
    if (sb != VK_NULL_HANDLE) d->destroy_buffer(d->dev, sb, NULL);
    if (sm != VK_NULL_HANDLE) d->free_mem(d->dev, sm, NULL);
    if (rb != VK_NULL_HANDLE) d->destroy_buffer(d->dev, rb, NULL);
    if (rm != VK_NULL_HANDLE) d->free_mem(d->dev, rm, NULL);
    if (img != VK_NULL_HANDLE) d->destroy_image(d->dev, img, NULL);
    if (mem != VK_NULL_HANDLE) d->free_mem(d->dev, mem, NULL);
    ahb_handle_close(&hh);
    ahb_api->release(ahb);
    return result;
}

JNIEXPORT jstring JNICALL PROBE_FN(adrenoVulkanUbwc)(JNIEnv* env, jclass cls) {
    (void)cls;
    AhbApi ahb_api;
    if (!ahb_load(&ahb_api)) {
        return probe_string(env, "SKIP|AHardwareBuffer API unavailable");
    }
    VkLoader v;
    char why[160] = "";
    if (!vk_loader_open(&v, why, sizeof why)) {
        ahb_unload(&ahb_api);
        return probe_string(env, "SKIP|%s", why);
    }
    if (v.props.vendorID != QCOM_VENDOR_ID) {
        uint32_t vid = v.props.vendorID;
        vk_loader_close(&v);
        ahb_unload(&ahb_api);
        return probe_string(env, "SKIP|Vulkan physical device is not Qualcomm Adreno (vendor 0x%04x)", vid);
    }

    static const char* const REQ_EXTS[] = {
        "VK_ANDROID_external_memory_android_hardware_buffer",
        "VK_EXT_queue_family_foreign",
        "VK_KHR_external_memory",
        "VK_KHR_sampler_ycbcr_conversion",
        "VK_KHR_dedicated_allocation",
        "VK_KHR_get_memory_requirements2",
    };
    uint32_t ext_count = 0;
    VkExtensionProperties* exts = vk_list_dev_exts(&v, &ext_count);
    for (size_t i = 0; i < sizeof(REQ_EXTS) / sizeof(REQ_EXTS[0]); ++i) {
        if (!vk_has_ext(exts, ext_count, REQ_EXTS[i])) {
            free(exts);
            vk_loader_close(&v);
            ahb_unload(&ahb_api);
            return probe_string(env, "SKIP|Vulkan device lacks %s", REQ_EXTS[i]);
        }
    }
    free(exts);

    uint32_t nq = 0;
    v.get_qfam_props(v.phys, &nq, NULL);
    if (nq > 16u) nq = 16u;
    VkQueueFamilyProperties qp[16];
    v.get_qfam_props(v.phys, &nq, qp);
    uint32_t qfam = nq;
    for (uint32_t i = 0; i < nq; ++i) {
        if ((qp[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0u) {
            qfam = i;
            break;
        }
    }
    if (qfam >= nq) {
        vk_loader_close(&v);
        ahb_unload(&ahb_api);
        return probe_string(env, "SKIP|no Vulkan graphics queue family");
    }

    float prio = 1.0f;
    VkDeviceQueueCreateInfo dq;
    memset(&dq, 0, sizeof dq);
    dq.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    dq.queueFamilyIndex = qfam;
    dq.queueCount = 1u;
    dq.pQueuePriorities = &prio;

    VkDeviceCreateInfo dci;
    memset(&dci, 0, sizeof dci);
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1u;
    dci.pQueueCreateInfos = &dq;
    dci.enabledExtensionCount = (uint32_t)(sizeof(REQ_EXTS) / sizeof(REQ_EXTS[0]));
    dci.ppEnabledExtensionNames = REQ_EXTS;

    VkDevApi d;
    memset(&d, 0, sizeof d);
    d.qfam = qfam;
    VkResult r = v.create_device(v.phys, &dci, NULL, &d.dev);
    if (r != VK_SUCCESS || d.dev == VK_NULL_HANDLE) {
        vk_loader_close(&v);
        ahb_unload(&ahb_api);
        return probe_string(env, "SKIP|vkCreateDevice with AHB extensions failed (VkResult %d)", (int)r);
    }

#define LOAD_DEV(field, sym) d.field = (PFN_##sym)v.get_dev_proc(d.dev, #sym)
    LOAD_DEV(destroy_device, vkDestroyDevice);
    LOAD_DEV(get_queue, vkGetDeviceQueue);
    LOAD_DEV(create_pool, vkCreateCommandPool);
    LOAD_DEV(destroy_pool, vkDestroyCommandPool);
    LOAD_DEV(alloc_cb, vkAllocateCommandBuffers);
    LOAD_DEV(free_cb, vkFreeCommandBuffers);
    LOAD_DEV(begin_cb, vkBeginCommandBuffer);
    LOAD_DEV(end_cb, vkEndCommandBuffer);
    LOAD_DEV(cmd_barrier, vkCmdPipelineBarrier);
    LOAD_DEV(cmd_copy_b2i, vkCmdCopyBufferToImage);
    LOAD_DEV(cmd_copy_i2b, vkCmdCopyImageToBuffer);
    LOAD_DEV(queue_submit, vkQueueSubmit);
    LOAD_DEV(queue_wait_idle, vkQueueWaitIdle);
    LOAD_DEV(create_buffer, vkCreateBuffer);
    LOAD_DEV(destroy_buffer, vkDestroyBuffer);
    LOAD_DEV(get_buf_req, vkGetBufferMemoryRequirements);
    LOAD_DEV(create_image, vkCreateImage);
    LOAD_DEV(destroy_image, vkDestroyImage);
    LOAD_DEV(get_img_layout, vkGetImageSubresourceLayout);
    LOAD_DEV(alloc_mem, vkAllocateMemory);
    LOAD_DEV(free_mem, vkFreeMemory);
    LOAD_DEV(bind_buf_mem, vkBindBufferMemory);
    LOAD_DEV(bind_img_mem, vkBindImageMemory);
    LOAD_DEV(map_mem, vkMapMemory);
    LOAD_DEV(unmap_mem, vkUnmapMemory);
    LOAD_DEV(get_ahb_props, vkGetAndroidHardwareBufferPropertiesANDROID);
#undef LOAD_DEV

    if (d.get_ahb_props == NULL || d.create_pool == NULL || d.destroy_pool == NULL ||
        d.destroy_device == NULL || d.get_queue == NULL || d.cmd_copy_b2i == NULL ||
        d.cmd_copy_i2b == NULL || d.queue_submit == NULL || d.queue_wait_idle == NULL) {
        if (d.destroy_device != NULL) d.destroy_device(d.dev, NULL);
        vk_loader_close(&v);
        ahb_unload(&ahb_api);
        return probe_string(env, "SKIP|required Vulkan device functions missing");
    }

    d.get_queue(d.dev, qfam, 0u, &d.queue);
    VkCommandPoolCreateInfo pci;
    memset(&pci, 0, sizeof pci);
    pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = qfam;
    r = d.create_pool(d.dev, &pci, NULL, &d.pool);
    if (r != VK_SUCCESS) {
        d.destroy_device(d.dev, NULL);
        vk_loader_close(&v);
        ahb_unload(&ahb_api);
        return probe_string(env, "SKIP|vkCreateCommandPool failed (VkResult %d)", (int)r);
    }

    const uint64_t sc = AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE |
                        AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY;
    char err[256] = "";
    int rc = 0;
    int sub;
    sub = run_ubwcvk_case(&ahb_api, &v, &d, "ubwc_random", sc | AHB_USAGE_VENDOR_0, 1280u, 720u, 0, err, sizeof err);
    if (sub != 0 && rc == 0) rc = sub;
    sub = run_ubwcvk_case(&ahb_api, &v, &d, "ubwc_solid", sc | AHB_USAGE_VENDOR_0, 1280u, 720u, 1, err, sizeof err);
    if (sub != 0 && rc == 0) rc = sub;
    sub = run_ubwcvk_case(&ahb_api, &v, &d, "ubwc_checker", sc | AHB_USAGE_VENDOR_0, 1280u, 720u, 2, err, sizeof err);
    if (sub != 0 && rc == 0) rc = sub;
    sub = run_ubwcvk_case(&ahb_api, &v, &d, "linear_random", sc, 1280u, 720u, 0, err, sizeof err);
    if (sub != 0 && rc == 0) rc = sub;

    d.destroy_pool(d.dev, d.pool, NULL);
    d.destroy_device(d.dev, NULL);
    vk_loader_close(&v);
    ahb_unload(&ahb_api);

    if (rc != 0) {
        return probe_string(env, "FAIL|%s", err[0] != '\0' ? err : "Vulkan UBWC probe failed");
    }
    return probe_string(env, "PASS|1280x720 ubwc_random ubwc_solid ubwc_checker linear_random readback ok");
}

/* ---- Case 5: KGSL submit, fence and timestamp latencies (:kgsl-calls) ---- */

static int cmp_u64(const void* a, const void* b) {
    uint64_t va = *(const uint64_t*)a;
    uint64_t vb = *(const uint64_t*)b;
    return (va > vb) - (va < vb);
}

static void stats_ns(uint64_t* samples, size_t n, uint64_t* median, uint64_t* p99) {
    qsort(samples, n, sizeof(samples[0]), cmp_u64);
    *median = samples[n / 2u];
    size_t idx = (n * 99u) / 100u;
    if (idx >= n) idx = n - 1u;
    *p99 = samples[idx];
}

static void test_kgsl_dmabuf_import(int kfd, char* out, size_t out_size) {
    AhbApi api;
    if (!ahb_load(&api)) {
        snprintf(out, out_size, "skipped_no_ahb");
        return;
    }
    AHardwareBuffer_Desc d;
    memset(&d, 0, sizeof d);
    d.width = 64u;
    d.height = 64u;
    d.layers = 1u;
    d.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
    d.usage = AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE;
    AHardwareBuffer* b = NULL;
    if (api.allocate(&d, &b) != 0 || b == NULL) {
        ahb_unload(&api);
        snprintf(out, out_size, "alloc_failed");
        return;
    }
    AhbHandle hh;
    if (!ahb_inspect_handle(&api, b, &hh)) {
        api.release(b);
        ahb_unload(&api);
        snprintf(out, out_size, "no_handle");
        return;
    }
    struct adreno_kgsl_gpuobj_import_dma_buf db = {hh.fd};
    struct adreno_kgsl_gpuobj_import imp;
    memset(&imp, 0, sizeof imp);
    imp.priv = (uint64_t)(uintptr_t)&db;
    imp.priv_len = sizeof db;
    imp.type = KGSL_USER_MEM_TYPE_DMABUF;
    imp.flags = (uint64_t)KGSL_CACHEMODE_WRITECOMBINE << KGSL_CACHEMODE_SHIFT;
    if (ioctl(kfd, ADRENO_IOCTL_KGSL_GPUOBJ_IMPORT, &imp) != 0) {
        snprintf(out, out_size, "import_errno_%d", errno);
    } else {
        struct adreno_kgsl_gpuobj_info info;
        memset(&info, 0, sizeof info);
        info.id = imp.id;
        if (ioctl(kfd, ADRENO_IOCTL_KGSL_GPUOBJ_INFO, &info) != 0) {
            snprintf(out, out_size, "info_errno_%d", errno);
        } else {
            snprintf(out, out_size, "ok(va=0x%" PRIx64 ",size=%" PRIu64 ")", info.gpuaddr, info.size);
        }
        struct adreno_kgsl_gpumem_free_id fr;
        memset(&fr, 0, sizeof fr);
        fr.id = imp.id;
        (void)ioctl(kfd, ADRENO_IOCTL_KGSL_GPUMEM_FREE_ID, &fr);
    }
    ahb_handle_close(&hh);
    api.release(b);
    ahb_unload(&api);
}

JNIEXPORT jstring JNICALL PROBE_FN(adrenoKgslCalls)(JNIEnv* env, jclass cls) {
    (void)cls;
    int kfd = open("/dev/kgsl-3d0", O_RDWR);
    if (kfd < 0) {
        return probe_string(env, "SKIP|cannot open /dev/kgsl-3d0 O_RDWR: %s (errno %d)", strerror(errno), errno);
    }

    struct adreno_kgsl_drawctxt_create dc;
    memset(&dc, 0, sizeof dc);
    dc.flags = KGSL_CONTEXT_SAVE_GMEM | KGSL_CONTEXT_NO_GMEM_ALLOC | KGSL_CONTEXT_PREAMBLE;
    if (ioctl(kfd, ADRENO_IOCTL_KGSL_DRAWCTXT_CREATE, &dc) != 0) {
        int e = errno;
        close(kfd);
        if (e == EACCES || e == EPERM || e == ENOTTY || e == EINVAL) {
            return probe_string(env, "SKIP|IOCTL_KGSL_DRAWCTXT_CREATE refused: %s (errno %d)", strerror(e), e);
        }
        return probe_string(env, "FAIL|IOCTL_KGSL_DRAWCTXT_CREATE failed: %s (errno %d)", strerror(e), e);
    }
    unsigned int ctx_id = dc.drawctxt_id;

    struct adreno_kgsl_gpumem_alloc_id alloc;
    memset(&alloc, 0, sizeof alloc);
    alloc.size = 4096u;
    alloc.flags = KGSL_CACHEMODE_WRITECOMBINE << KGSL_CACHEMODE_SHIFT;
    uint64_t t0 = now_ns();
    int alloc_rc = ioctl(kfd, ADRENO_IOCTL_KGSL_GPUMEM_ALLOC_ID, &alloc);
    uint64_t alloc_ns = now_ns() - t0;
    if (alloc_rc != 0) {
        int e = errno;
        struct adreno_kgsl_drawctxt_destroy dd = {ctx_id};
        (void)ioctl(kfd, ADRENO_IOCTL_KGSL_DRAWCTXT_DESTROY, &dd);
        close(kfd);
        return probe_string(env, "FAIL|IOCTL_KGSL_GPUMEM_ALLOC_ID failed: %s (errno %d)", strerror(e), e);
    }

    if (alloc.mmapsize < 4096u) {
        struct adreno_kgsl_gpumem_free_id fr = {alloc.id, 0u};
        struct adreno_kgsl_drawctxt_destroy dd = {ctx_id};
        (void)ioctl(kfd, ADRENO_IOCTL_KGSL_GPUMEM_FREE_ID, &fr);
        (void)ioctl(kfd, ADRENO_IOCTL_KGSL_DRAWCTXT_DESTROY, &dd);
        close(kfd);
        return probe_string(env, "FAIL|KGSL command buffer mmapsize too small (%zu)", alloc.mmapsize);
    }

    uint32_t* map = (uint32_t*)mmap(NULL, alloc.mmapsize, PROT_READ | PROT_WRITE, MAP_SHARED, kfd,
                                    (off_t)alloc.id << 12);
    if (map == MAP_FAILED) {
        int e = errno;
        struct adreno_kgsl_gpumem_free_id fr = {alloc.id, 0u};
        struct adreno_kgsl_drawctxt_destroy dd = {ctx_id};
        (void)ioctl(kfd, ADRENO_IOCTL_KGSL_GPUMEM_FREE_ID, &fr);
        (void)ioctl(kfd, ADRENO_IOCTL_KGSL_DRAWCTXT_DESTROY, &dd);
        close(kfd);
        return probe_string(env, "FAIL|mmap of KGSL command buffer failed: %s (errno %d)", strerror(e), e);
    }
    map[0] = PM4_CP_NOP_0;

    enum { WARMUP = 4, SAMPLES = 32 };
    uint64_t submit_ns[SAMPLES], fence_ns[SAMPLES], wait_ns[SAMPLES];
    bool fence_ok = true;
    int fail_errno = 0;
    const char* fail_op = NULL;

    for (int i = -WARMUP; i < SAMPLES; ++i) {
        struct adreno_kgsl_command_object obj;
        memset(&obj, 0, sizeof obj);
        obj.gpuaddr = (uint64_t)alloc.gpuaddr;
        obj.size = 4u;
        obj.flags = KGSL_CMDLIST_IB;
        obj.id = alloc.id;

        struct adreno_kgsl_gpu_command cmd;
        memset(&cmd, 0, sizeof cmd);
        cmd.flags = KGSL_CMDBATCH_SUBMIT_IB_LIST;
        cmd.cmdlist = (uint64_t)(uintptr_t)&obj;
        cmd.cmdsize = (unsigned int)sizeof(obj);
        cmd.numcmds = 1u;
        cmd.context_id = ctx_id;

        uint64_t ts_s0 = now_ns();
        int rc = ioctl(kfd, ADRENO_IOCTL_KGSL_GPU_COMMAND, &cmd);
        uint64_t ts_s1 = now_ns();
        if (rc != 0) {
            fail_op = "IOCTL_KGSL_GPU_COMMAND";
            fail_errno = errno;
            break;
        }

        uint64_t dt_fence = 0u;
        if (fence_ok) {
            struct adreno_kgsl_timestamp_event_fence fe = {-1};
            struct adreno_kgsl_timestamp_event ev;
            memset(&ev, 0, sizeof ev);
            ev.type = KGSL_TIMESTAMP_EVENT_FENCE;
            ev.timestamp = cmd.timestamp;
            ev.context_id = ctx_id;
            ev.priv = &fe;
            ev.len = sizeof fe;
            uint64_t ts_f0 = now_ns();
            int frc = ioctl(kfd, ADRENO_IOCTL_KGSL_TIMESTAMP_EVENT, &ev);
            uint64_t ts_f1 = now_ns();
            if (frc == 0) {
                dt_fence = ts_f1 - ts_f0;
                if (fe.fence_fd >= 0) close(fe.fence_fd);
            } else {
                fence_ok = false;
            }
        }

        struct adreno_kgsl_device_waittimestamp_ctxtid wt;
        memset(&wt, 0, sizeof wt);
        wt.context_id = ctx_id;
        wt.timestamp = cmd.timestamp;
        wt.timeout = 2000u;
        uint64_t ts_w0 = now_ns();
        rc = ioctl(kfd, ADRENO_IOCTL_KGSL_DEVICE_WAITTIMESTAMP_CTXTID, &wt);
        uint64_t ts_w1 = now_ns();
        if (rc != 0) {
            fail_op = "IOCTL_KGSL_DEVICE_WAITTIMESTAMP_CTXTID";
            fail_errno = errno;
            break;
        }

        if (i >= 0) {
            submit_ns[i] = ts_s1 - ts_s0;
            fence_ns[i] = dt_fence;
            wait_ns[i] = ts_w1 - ts_w0;
        }
    }

    char dmabuf_status[64] = "";
    if (fail_op == NULL) {
        test_kgsl_dmabuf_import(kfd, dmabuf_status, sizeof dmabuf_status);
    }

    munmap(map, alloc.mmapsize);
    struct adreno_kgsl_gpumem_free_id fr = {alloc.id, 0u};
    struct adreno_kgsl_drawctxt_destroy dd = {ctx_id};
    (void)ioctl(kfd, ADRENO_IOCTL_KGSL_GPUMEM_FREE_ID, &fr);
    (void)ioctl(kfd, ADRENO_IOCTL_KGSL_DRAWCTXT_DESTROY, &dd);
    close(kfd);

    if (fail_op != NULL) {
        return probe_string(env, "FAIL|%s failed: %s (errno %d)", fail_op, strerror(fail_errno), fail_errno);
    }

    uint64_t sub_med = 0, sub_p99 = 0, fnc_med = 0, fnc_p99 = 0, wt_med = 0, wt_p99 = 0;
    stats_ns(submit_ns, SAMPLES, &sub_med, &sub_p99);
    if (fence_ok) stats_ns(fence_ns, SAMPLES, &fnc_med, &fnc_p99);
    stats_ns(wait_ns, SAMPLES, &wt_med, &wt_p99);

    ReportNote("adreno.kgsl_calls: samples=%d; alloc_ns=%" PRIu64 "; alloc_us=%" PRIu64 "; submit_median_ns=%" PRIu64 "; submit_p99_ns=%" PRIu64 "; submit_us=%" PRIu64 "; fence_ok=%d; fence_median_ns=%" PRIu64 "; fence_p99_ns=%" PRIu64 "; wait_median_ns=%" PRIu64 "; wait_p99_ns=%" PRIu64 "; wait_us=%" PRIu64 "; dmabuf_import=%s",
               SAMPLES, alloc_ns, alloc_ns / 1000u, sub_med, sub_p99, sub_med / 1000u,
               fence_ok ? 1 : 0, fnc_med, fnc_p99, wt_med, wt_p99, wt_med / 1000u, dmabuf_status);

    return probe_string(env, "PASS|alloc_us=%" PRIu64 " submit_us=%" PRIu64 " wait_us=%" PRIu64,
                        alloc_ns / 1000u, sub_med / 1000u, wt_med / 1000u);
}
