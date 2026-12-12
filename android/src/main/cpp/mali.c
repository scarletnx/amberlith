// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
/* ARM Mali GPU bring-up probes for xspe's src/isa/mali/model/<gpu>.lisp: Android/SoC/sysfs
   identity, /dev/mali0 kbase version check and GET_GPUPROPS (both CSF UK 1.x and JM UK 11.x,
   matching xspe's src/isa/mali/kmd.lisp), Vulkan physical device capabilities (vendor 0x13B5,
   AHB and DRM format modifier extensions), and AHardwareBuffer gralloc scanout/AFBC layout
   probes. Also provides a fast gpuQuickInfo() helper for the interactive Android UI header.
   No root and no build-time link to libvulkan.so. */

#define _POSIX_C_SOURCE 200809L
#define VK_USE_PLATFORM_ANDROID_KHR 1
#define VK_NO_PROTOTYPES 1

#include "probe.h"
#include "report.h"

#include <android/hardware_buffer.h>
#include <dirent.h>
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
#include <unistd.h>
#include <vulkan/vulkan.h>

/* ---- Arm Mali kbase UAPI definitions (matching xspe's src/isa/mali/kmd.lisp) ---- */

#define MALI_KBASE_IOC_TYPE 0x80
#define ARM_VENDOR_ID 0x13B5u
#define DRM_MOD_VENDOR_ARM 0x08u

struct mali_kbase_version_check {
    uint16_t major;
    uint16_t minor;
};

struct mali_kbase_set_flags {
    uint32_t create_flags;
};

struct mali_kbase_get_gpuprops {
    uint64_t buffer;
    uint32_t size;
    uint32_t flags;
};

struct mali_kbase_cs_get_glb_iface_in {
    uint32_t max_group_num;
    uint32_t max_total_stream_num;
    uint64_t groups_ptr;
    uint64_t streams_ptr;
};

struct mali_kbase_cs_get_glb_iface_out {
    uint32_t glb_version;
    uint32_t features;
    uint32_t group_num;
    uint32_t prfcnt_size;
    uint32_t total_stream_num;
    uint32_t instr_features;
};

union mali_kbase_cs_get_glb_iface {
    struct mali_kbase_cs_get_glb_iface_in in;
    struct mali_kbase_cs_get_glb_iface_out out;
};

#define MALI_IOCTL_JM_VERSION_CHECK _IOWR(MALI_KBASE_IOC_TYPE, 0, struct mali_kbase_version_check)
#define MALI_IOCTL_SET_FLAGS _IOW(MALI_KBASE_IOC_TYPE, 1, struct mali_kbase_set_flags)
#define MALI_IOCTL_GET_GPUPROPS _IOW(MALI_KBASE_IOC_TYPE, 3, struct mali_kbase_get_gpuprops)
#define MALI_IOCTL_CS_GET_GLB_IFACE _IOWR(MALI_KBASE_IOC_TYPE, 51, union mali_kbase_cs_get_glb_iface)
#define MALI_IOCTL_CSF_VERSION_CHECK _IOWR(MALI_KBASE_IOC_TYPE, 52, struct mali_kbase_version_check)

_Static_assert(sizeof(struct mali_kbase_version_check) == 4u, "kbase version_check size");
_Static_assert(sizeof(struct mali_kbase_set_flags) == 4u, "kbase set_flags size");
_Static_assert(sizeof(struct mali_kbase_get_gpuprops) == 16u, "kbase get_gpuprops size");
_Static_assert(sizeof(union mali_kbase_cs_get_glb_iface) == 24u, "kbase cs_get_glb_iface size");

/* KBASE_GPUPROP_* keys from Arm Mali kbase UAPI */
enum {
    MALI_PROP_PRODUCT_ID = 1,
    MALI_PROP_VERSION_STATUS = 2,
    MALI_PROP_MINOR_REVISION = 3,
    MALI_PROP_MAJOR_REVISION = 4,
    MALI_PROP_GPU_FREQ_KHZ_MAX = 6,
    MALI_PROP_L2_LOG2_LINE_SIZE = 13,
    MALI_PROP_L2_LOG2_CACHE_SIZE = 14,
    MALI_PROP_L2_NUM_L2_SLICES = 15,
    MALI_PROP_TILER_BIN_SIZE_BYTES = 16,
    MALI_PROP_TILER_MAX_ACTIVE_LEVELS = 17,
    MALI_PROP_MAX_THREADS = 18,
    MALI_PROP_MAX_WORKGROUP_SIZE = 19,
    MALI_PROP_MAX_BARRIER_SIZE = 20,
    MALI_PROP_MAX_REGISTERS = 21,
    MALI_PROP_RAW_SHADER_PRESENT = 25,
    MALI_PROP_RAW_TILER_PRESENT = 26,
    MALI_PROP_RAW_L2_PRESENT = 27,
    MALI_PROP_RAW_STACK_PRESENT = 28,
    MALI_PROP_RAW_L2_FEATURES = 29,
    MALI_PROP_RAW_CORE_FEATURES = 30,
    MALI_PROP_RAW_MEM_FEATURES = 31,
    MALI_PROP_RAW_MMU_FEATURES = 32,
    MALI_PROP_RAW_AS_PRESENT = 33,
    MALI_PROP_RAW_JS_PRESENT = 34,
    MALI_PROP_RAW_GPU_ID = 55,
    MALI_PROP_RAW_THREAD_FEATURES = 56,
    MALI_PROP_RAW_COHERENCY_MODE = 57,
    MALI_PROP_RAW_GPU_FEATURES = 80,
};

/* ---- General helpers ---- */

static uint32_t mali_align_up(uint32_t v, uint32_t a) {
    return (v + a - 1u) / a * a;
}

static uint32_t mali_popcount64(uint64_t v) {
    uint32_t c = 0u;
    while (v != 0u) {
        c += (uint32_t)(v & 1u);
        v >>= 1u;
    }
    return c;
}

static void mali_sanitize_token(char* s) {
    for (; *s != '\0'; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c == '\r' || c == '\n' || c == '\t' || c == ';' || c == '|') *s = ' ';
        else if (c < 0x20u || c >= 0x7Fu) *s = '?';
    }
}

static void mali_read_sysprop(const char* key, char* out, size_t out_size) {
    char tmp[PROP_VALUE_MAX];
    memset(tmp, 0, sizeof tmp);
    int n = __system_property_get(key, tmp);
    if (n > 0) {
        mali_sanitize_token(tmp);
        snprintf(out, out_size, "%s", tmp);
    } else {
        snprintf(out, out_size, "none");
    }
}

static bool mali_read_sysfs_line(const char* path, char* out, size_t out_size) {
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
    mali_sanitize_token(out);
    if (out[0] == '\0') {
        snprintf(out, out_size, "empty");
        return false;
    }
    return true;
}

static bool mali_read_devfreq_child(const char* leaf, char* out, size_t out_size) {
    DIR* dir = opendir("/sys/class/misc/mali0/device/devfreq");
    if (dir == NULL) return false;
    bool found = false;
    struct dirent* de;
    while ((de = readdir(dir)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char path[256];
        snprintf(path, sizeof path, "/sys/class/misc/mali0/device/devfreq/%s/%s", de->d_name, leaf);
        if (mali_read_sysfs_line(path, out, out_size)) {
            found = true;
            break;
        }
    }
    closedir(dir);
    return found;
}

static const char* probe_dev_node(const char* path) {
    int fd = open(path, O_RDWR | O_CLOEXEC | O_NONBLOCK);
    if (fd >= 0) {
        close(fd);
        return "rw";
    }
    int err = errno;
    if (err == EACCES || err == EPERM) {
        fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (fd >= 0) {
            close(fd);
            return "ro";
        }
        return "eacces";
    }
    struct stat st;
    if (stat(path, &st) == 0) {
        return "present_unopenable";
    }
    return "absent";
}

/* ---- Dynamic Vulkan loader (preferring ARM Mali 0x13B5 when requested) ---- */

typedef struct {
    void* lib;
    PFN_vkGetInstanceProcAddr get_inst_proc;
    PFN_vkCreateInstance create_instance;
    PFN_vkDestroyInstance destroy_instance;
    PFN_vkEnumeratePhysicalDevices enum_phys;
    PFN_vkGetPhysicalDeviceProperties get_phys_props;
    PFN_vkGetPhysicalDeviceProperties2 get_phys_props2;
    PFN_vkGetPhysicalDeviceFormatProperties2 get_fmt_props2;
    PFN_vkEnumerateDeviceExtensionProperties enum_dev_ext;
    VkInstance inst;
    VkPhysicalDevice phys;
    VkPhysicalDeviceProperties props;
} MaliVkLoader;

static void mali_vk_close(MaliVkLoader* v) {
    if (v->inst != VK_NULL_HANDLE && v->destroy_instance != NULL) {
        v->destroy_instance(v->inst, NULL);
    }
    if (v->lib != NULL) dlclose(v->lib);
    memset(v, 0, sizeof *v);
}

static bool mali_vk_open(MaliVkLoader* v, uint32_t prefer_vendor, char* why, size_t why_size) {
    memset(v, 0, sizeof *v);
    v->lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (v->lib == NULL) {
        snprintf(why, why_size, "libvulkan.so unavailable");
        return false;
    }
    v->get_inst_proc = (PFN_vkGetInstanceProcAddr)dlsym(v->lib, "vkGetInstanceProcAddr");
    if (v->get_inst_proc == NULL) {
        snprintf(why, why_size, "vkGetInstanceProcAddr missing in libvulkan.so");
        mali_vk_close(v);
        return false;
    }
    v->create_instance = (PFN_vkCreateInstance)v->get_inst_proc(VK_NULL_HANDLE, "vkCreateInstance");
    if (v->create_instance == NULL) {
        snprintf(why, why_size, "vkCreateInstance missing");
        mali_vk_close(v);
        return false;
    }
    VkApplicationInfo app;
    memset(&app, 0, sizeof app);
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "amberlith-mali";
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
        mali_vk_close(v);
        return false;
    }
    v->destroy_instance = (PFN_vkDestroyInstance)v->get_inst_proc(v->inst, "vkDestroyInstance");
    v->enum_phys = (PFN_vkEnumeratePhysicalDevices)v->get_inst_proc(v->inst, "vkEnumeratePhysicalDevices");
    v->get_phys_props = (PFN_vkGetPhysicalDeviceProperties)v->get_inst_proc(v->inst, "vkGetPhysicalDeviceProperties");
    v->get_phys_props2 = (PFN_vkGetPhysicalDeviceProperties2)v->get_inst_proc(v->inst, "vkGetPhysicalDeviceProperties2");
    v->get_fmt_props2 =
        (PFN_vkGetPhysicalDeviceFormatProperties2)v->get_inst_proc(v->inst, "vkGetPhysicalDeviceFormatProperties2");
    v->enum_dev_ext =
        (PFN_vkEnumerateDeviceExtensionProperties)v->get_inst_proc(v->inst, "vkEnumerateDeviceExtensionProperties");
    if (v->enum_phys == NULL || v->get_phys_props == NULL) {
        snprintf(why, why_size, "Vulkan physical device functions missing");
        mali_vk_close(v);
        return false;
    }
    uint32_t n = 0u;
    r = v->enum_phys(v->inst, &n, NULL);
    if (r != VK_SUCCESS || n == 0u) {
        snprintf(why, why_size, "no Vulkan physical device (VkResult %d, count %u)", (int)r, n);
        mali_vk_close(v);
        return false;
    }
    if (n > 8u) n = 8u;
    VkPhysicalDevice devs[8];
    r = v->enum_phys(v->inst, &n, devs);
    if ((r != VK_SUCCESS && r != VK_INCOMPLETE) || n == 0u) {
        snprintf(why, why_size, "vkEnumeratePhysicalDevices failed (VkResult %d)", (int)r);
        mali_vk_close(v);
        return false;
    }
    v->phys = devs[0];
    v->get_phys_props(v->phys, &v->props);
    if (prefer_vendor != 0u) {
        for (uint32_t i = 0; i < n; ++i) {
            VkPhysicalDeviceProperties p;
            v->get_phys_props(devs[i], &p);
            if (p.vendorID == prefer_vendor) {
                v->phys = devs[i];
                v->props = p;
                break;
            }
        }
    }
    return true;
}

static bool mali_vk_has_ext(const VkExtensionProperties* exts, uint32_t count, const char* name) {
    for (uint32_t i = 0; i < count; ++i) {
        if (strcmp(exts[i].extensionName, name) == 0) return true;
    }
    return false;
}

static VkExtensionProperties* mali_vk_list_dev_exts(const MaliVkLoader* v, uint32_t* out_count) {
    *out_count = 0u;
    if (v->enum_dev_ext == NULL) return NULL;
    uint32_t n = 0u;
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

static bool mali_detect_vendor_is_arm(uint32_t* out_vendor) {
    if (out_vendor != NULL) *out_vendor = 0u;
    MaliVkLoader v;
    char why[128] = "";
    if (!mali_vk_open(&v, ARM_VENDOR_ID, why, sizeof why)) return false;
    uint32_t vid = v.props.vendorID;
    mali_vk_close(&v);
    if (out_vendor != NULL) *out_vendor = vid;
    return vid == ARM_VENDOR_ID;
}

/* ---- Dynamic AHardwareBuffer loader ---- */

struct mali_native_handle {
    int version;
    int numFds;
    int numInts;
    int data[1];
};

typedef int (*pfn_mali_ahb_allocate)(const AHardwareBuffer_Desc*, AHardwareBuffer**);
typedef void (*pfn_mali_ahb_describe)(const AHardwareBuffer*, AHardwareBuffer_Desc*);
typedef int (*pfn_mali_ahb_lock)(AHardwareBuffer*, uint64_t, int32_t, const ARect*, void**);
typedef int (*pfn_mali_ahb_unlock)(AHardwareBuffer*, int32_t*);
typedef void (*pfn_mali_ahb_release)(AHardwareBuffer*);
typedef int (*pfn_mali_ahb_send_handle)(const AHardwareBuffer*, int);
typedef const struct mali_native_handle* (*pfn_mali_ahb_get_native_handle)(const AHardwareBuffer*);

typedef struct {
    void* lib_android;
    void* lib_nw;
    pfn_mali_ahb_allocate allocate;
    pfn_mali_ahb_describe describe;
    pfn_mali_ahb_lock lock;
    pfn_mali_ahb_unlock unlock;
    pfn_mali_ahb_release release;
    pfn_mali_ahb_send_handle send_handle;
    pfn_mali_ahb_get_native_handle get_native_handle;
} MaliAhbApi;

static bool mali_ahb_load(MaliAhbApi* api) {
    memset(api, 0, sizeof *api);
    api->lib_android = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
    api->lib_nw = dlopen("libnativewindow.so", RTLD_NOW | RTLD_LOCAL);
    void* primary = api->lib_android != NULL ? api->lib_android : api->lib_nw;
    if (primary == NULL) return false;
    api->allocate = (pfn_mali_ahb_allocate)dlsym(primary, "AHardwareBuffer_allocate");
    api->describe = (pfn_mali_ahb_describe)dlsym(primary, "AHardwareBuffer_describe");
    api->lock = (pfn_mali_ahb_lock)dlsym(primary, "AHardwareBuffer_lock");
    api->unlock = (pfn_mali_ahb_unlock)dlsym(primary, "AHardwareBuffer_unlock");
    api->release = (pfn_mali_ahb_release)dlsym(primary, "AHardwareBuffer_release");
    api->send_handle = (pfn_mali_ahb_send_handle)dlsym(primary, "AHardwareBuffer_sendHandleToUnixSocket");
    if (api->lib_nw != NULL) {
        api->get_native_handle = (pfn_mali_ahb_get_native_handle)dlsym(api->lib_nw, "AHardwareBuffer_getNativeHandle");
    }
    if (api->get_native_handle == NULL && api->lib_android != NULL) {
        api->get_native_handle =
            (pfn_mali_ahb_get_native_handle)dlsym(api->lib_android, "AHardwareBuffer_getNativeHandle");
    }
    if (api->allocate == NULL || api->describe == NULL || api->release == NULL) {
        if (api->lib_nw != NULL) dlclose(api->lib_nw);
        if (api->lib_android != NULL) dlclose(api->lib_android);
        memset(api, 0, sizeof *api);
        return false;
    }
    return true;
}

static void mali_ahb_unload(MaliAhbApi* api) {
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
} MaliAhbHandle;

static void mali_ahb_handle_close(MaliAhbHandle* h) {
    if (h->owns_fd && h->fd >= 0) close(h->fd);
    h->fd = -1;
    h->owns_fd = false;
}

static bool mali_ahb_inspect_handle(const MaliAhbApi* api, AHardwareBuffer* b, MaliAhbHandle* out) {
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
        const struct mali_native_handle* nh = api->get_native_handle(b);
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

static int64_t mali_dmabuf_size_bytes(int fd) {
    off_t sz = lseek(fd, 0, SEEK_END);
    if (sz >= 0) return (int64_t)sz;
    struct stat st;
    if (fstat(fd, &st) == 0 && st.st_size >= 0) return (int64_t)st.st_size;
    return -1;
}

/* ---- Interactive UI quick device/GPU header ---- */

JNIEXPORT jstring JNICALL PROBE_FN(gpuQuickInfo)(JNIEnv* env, jclass cls) {
    (void)cls;
    char soc[64], platform[64], hw[64];
    mali_read_sysprop("ro.soc.model", soc, sizeof soc);
    mali_read_sysprop("ro.board.platform", platform, sizeof platform);
    mali_read_sysprop("ro.hardware", hw, sizeof hw);

    const char* kgsl = probe_dev_node("/dev/kgsl-3d0");
    const char* mali = probe_dev_node("/dev/mali0");

    char vk_name[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE] = "unavailable";
    char vk_api[32] = "none";
    uint32_t vid = 0u;
    MaliVkLoader v;
    char why[128] = "";
    if (mali_vk_open(&v, 0u, why, sizeof why)) {
        snprintf(vk_name, sizeof vk_name, "%s", v.props.deviceName);
        mali_sanitize_token(vk_name);
        vid = v.props.vendorID;
        snprintf(vk_api, sizeof vk_api, "%u.%u.%u", VK_VERSION_MAJOR(v.props.apiVersion),
                 VK_VERSION_MINOR(v.props.apiVersion), VK_VERSION_PATCH(v.props.apiVersion));
        mali_vk_close(&v);
    }

    const char* family = "Other";
    if (vid == 0x5143u || strcmp(kgsl, "absent") != 0) family = "Qualcomm Adreno";
    else if (vid == ARM_VENDOR_ID || strcmp(mali, "absent") != 0) family = "ARM Mali";

    return probe_string(env, "family=%s; soc=%s; platform=%s; hw=%s; vk_name=%s; vk_vendor=0x%04x; vk_api=%s; kgsl=%s; mali0=%s",
                        family, soc, platform, hw, vk_name, vid, vk_api, kgsl, mali);
}

/* ---- Case 1: Mali device & sysfs identity ---- */

JNIEXPORT jstring JNICALL PROBE_FN(maliDeviceIdentity)(JNIEnv* env, jclass cls) {
    (void)cls;
    char platform[64], soc[64], hw[64], model[64], mfg[64], release[32], sdk[32];
    mali_read_sysprop("ro.board.platform", platform, sizeof platform);
    mali_read_sysprop("ro.soc.model", soc, sizeof soc);
    mali_read_sysprop("ro.hardware", hw, sizeof hw);
    mali_read_sysprop("ro.product.model", model, sizeof model);
    mali_read_sysprop("ro.product.manufacturer", mfg, sizeof mfg);
    mali_read_sysprop("ro.build.version.release", release, sizeof release);
    mali_read_sysprop("ro.build.version.sdk", sdk, sizeof sdk);

    const char* dev_mali0 = probe_dev_node("/dev/mali0");
    char gpuinfo[96], core_mask[64], max_clk[64], freqs[160];
    bool has_gpuinfo = mali_read_sysfs_line("/sys/class/misc/mali0/device/gpuinfo", gpuinfo, sizeof gpuinfo);
    bool has_core_mask = mali_read_sysfs_line("/sys/class/misc/mali0/device/core_mask", core_mask, sizeof core_mask);
    if (!has_core_mask) {
        has_core_mask = mali_read_sysfs_line("/sys/class/misc/mali0/device/shader_cores", core_mask, sizeof core_mask);
    }
    bool has_max_clk = mali_read_sysfs_line("/sys/class/misc/mali0/device/max_clock", max_clk, sizeof max_clk);
    if (!has_max_clk) has_max_clk = mali_read_devfreq_child("max_freq", max_clk, sizeof max_clk);
    if (!has_max_clk) has_max_clk = mali_read_sysfs_line("/sys/class/misc/mali0/device/clock", max_clk, sizeof max_clk);
    bool has_freqs = mali_read_devfreq_child("available_frequencies", freqs, sizeof freqs);
    if (!has_freqs) {
        has_freqs = mali_read_sysfs_line("/sys/class/misc/mali0/device/freq_table", freqs, sizeof freqs);
    }
    if (!has_freqs) {
        has_freqs = mali_read_sysfs_line("/sys/class/misc/mali0/device/dvfs_table", freqs, sizeof freqs);
    }

    uint32_t vk_vid = 0u;
    bool vk_is_arm = mali_detect_vendor_is_arm(&vk_vid);
    bool any_mali = strcmp(dev_mali0, "absent") != 0 || has_gpuinfo || has_core_mask || has_max_clk || vk_is_arm;

    ReportNote("mali.device: manufacturer=%s; model=%s; platform=%s; soc=%s; hardware=%s; android=%s; sdk=%s; dev_mali0=%s; gpuinfo=%s; core_mask=%s; max_clock=%s; freqs=%s",
               mfg, model, platform, soc, hw, release, sdk, dev_mali0, gpuinfo, core_mask, max_clk, freqs);

    if (!any_mali) {
        return probe_string(env, "SKIP|not a Mali device (/dev/mali0 and Mali sysfs absent, vk vendor 0x%04x)", vk_vid);
    }
    return probe_string(env, "PASS|dev_mali0=%s gpuinfo=%s", dev_mali0, has_gpuinfo ? gpuinfo : "unreadable");
}

/* ---- Case 2: /dev/mali0 kbase version check & GET_GPUPROPS ---- */

typedef struct {
    bool has_product_id;
    uint32_t product_id;
    uint64_t raw_gpu_id;
    uint32_t major_rev;
    uint32_t minor_rev;
    uint32_t freq_khz_max;
    uint32_t l2_line_log2;
    uint32_t l2_cache_log2;
    uint32_t l2_slices;
    uint32_t tiler_bin_bytes;
    uint32_t max_threads;
    uint32_t max_workgroup;
    uint32_t max_barrier;
    uint32_t max_registers;
    uint64_t shader_present;
    uint64_t tiler_present;
    uint64_t l2_present;
    uint64_t stack_present;
    uint32_t l2_features;
    uint32_t core_features;
    uint32_t mem_features;
    uint32_t mmu_features;
    uint32_t as_present;
    uint32_t js_present;
    uint32_t thread_features;
    uint32_t coherency_mode;
    uint64_t gpu_features;
    uint32_t prop_count;
} MaliKbaseProps;

static uint64_t read_le_val(const uint8_t* p, uint32_t bytes) {
    uint64_t v = 0u;
    for (uint32_t i = 0; i < bytes; ++i) {
        v |= (uint64_t)p[i] << (i * 8u);
    }
    return v;
}

static void parse_kbase_gpuprops(const uint8_t* buf, size_t len, MaliKbaseProps* out) {
    memset(out, 0, sizeof *out);
    size_t at = 0u;
    while (at + 4u <= len) {
        uint32_t tok = (uint32_t)read_le_val(buf + at, 4u);
        uint32_t key = tok >> 2u;
        uint32_t bytes = 1u << (tok & 3u);
        at += 4u;
        if (at + bytes > len) break;
        uint64_t val = read_le_val(buf + at, bytes);
        at += bytes;
        ++out->prop_count;
        switch (key) {
        case MALI_PROP_PRODUCT_ID:
            out->has_product_id = true;
            out->product_id = (uint32_t)val;
            break;
        case MALI_PROP_MINOR_REVISION: out->minor_rev = (uint32_t)val; break;
        case MALI_PROP_MAJOR_REVISION: out->major_rev = (uint32_t)val; break;
        case MALI_PROP_GPU_FREQ_KHZ_MAX: out->freq_khz_max = (uint32_t)val; break;
        case MALI_PROP_L2_LOG2_LINE_SIZE: out->l2_line_log2 = (uint32_t)val; break;
        case MALI_PROP_L2_LOG2_CACHE_SIZE: out->l2_cache_log2 = (uint32_t)val; break;
        case MALI_PROP_L2_NUM_L2_SLICES: out->l2_slices = (uint32_t)val; break;
        case MALI_PROP_TILER_BIN_SIZE_BYTES: out->tiler_bin_bytes = (uint32_t)val; break;
        case MALI_PROP_MAX_THREADS: out->max_threads = (uint32_t)val; break;
        case MALI_PROP_MAX_WORKGROUP_SIZE: out->max_workgroup = (uint32_t)val; break;
        case MALI_PROP_MAX_BARRIER_SIZE: out->max_barrier = (uint32_t)val; break;
        case MALI_PROP_MAX_REGISTERS: out->max_registers = (uint32_t)val; break;
        case MALI_PROP_RAW_SHADER_PRESENT: out->shader_present = val; break;
        case MALI_PROP_RAW_TILER_PRESENT: out->tiler_present = val; break;
        case MALI_PROP_RAW_L2_PRESENT: out->l2_present = val; break;
        case MALI_PROP_RAW_STACK_PRESENT: out->stack_present = val; break;
        case MALI_PROP_RAW_L2_FEATURES: out->l2_features = (uint32_t)val; break;
        case MALI_PROP_RAW_CORE_FEATURES: out->core_features = (uint32_t)val; break;
        case MALI_PROP_RAW_MEM_FEATURES: out->mem_features = (uint32_t)val; break;
        case MALI_PROP_RAW_MMU_FEATURES: out->mmu_features = (uint32_t)val; break;
        case MALI_PROP_RAW_AS_PRESENT: out->as_present = (uint32_t)val; break;
        case MALI_PROP_RAW_JS_PRESENT: out->js_present = (uint32_t)val; break;
        case MALI_PROP_RAW_GPU_ID: out->raw_gpu_id = val; break;
        case MALI_PROP_RAW_THREAD_FEATURES: out->thread_features = (uint32_t)val; break;
        case MALI_PROP_RAW_COHERENCY_MODE: out->coherency_mode = (uint32_t)val; break;
        case MALI_PROP_RAW_GPU_FEATURES: out->gpu_features = val; break;
        default: break;
        }
    }
}

JNIEXPORT jstring JNICALL PROBE_FN(maliKbaseInfo)(JNIEnv* env, jclass cls) {
    (void)cls;
    int fd = open("/dev/mali0", O_RDWR | O_CLOEXEC | O_NONBLOCK);
    int open_err = errno;
    const char* open_mode = "rw";
    if (fd < 0 && (open_err == EACCES || open_err == EPERM)) {
        fd = open("/dev/mali0", O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        open_err = errno;
        open_mode = "ro";
    }
    if (fd < 0) {
        return probe_string(env, "SKIP|cannot open /dev/mali0: %s (errno %d)", strerror(open_err), open_err);
    }

    const char* frontend = "unknown";
    uint16_t uk_major = 0u, uk_minor = 0u;
    int csf_err = 0, jm_err = 0;

    struct mali_kbase_version_check vc = {1u, 20u};
    if (ioctl(fd, MALI_IOCTL_CSF_VERSION_CHECK, &vc) == 0 && vc.major != 0u) {
        frontend = "csf";
        uk_major = vc.major;
        uk_minor = vc.minor;
    } else {
        csf_err = errno;
        vc.major = 11u;
        vc.minor = 36u;
        if (ioctl(fd, MALI_IOCTL_JM_VERSION_CHECK, &vc) == 0 && vc.major != 0u) {
            frontend = "jm";
            uk_major = vc.major;
            uk_minor = vc.minor;
        } else {
            jm_err = errno;
            close(fd);
            return probe_string(env, "SKIP|kbase VERSION_CHECK refused (csf_errno=%d jm_errno=%d)", csf_err, jm_err);
        }
    }

    struct mali_kbase_set_flags sf = {0u};
    int sf_rc = ioctl(fd, MALI_IOCTL_SET_FLAGS, &sf);
    int sf_err = sf_rc == 0 ? 0 : errno;

    struct mali_kbase_get_gpuprops gp;
    memset(&gp, 0, sizeof gp);
    int prop_size = ioctl(fd, MALI_IOCTL_GET_GPUPROPS, &gp);
    if (prop_size <= 0) {
        int e = prop_size < 0 ? errno : 0;
        close(fd);
        return probe_string(env, "SKIP|KBASE_IOCTL_GET_GPUPROPS size refused: %s (errno %d, set_flags_errno=%d)",
                            strerror(e), e, sf_err);
    }
    if (prop_size > 65536) prop_size = 65536;

    uint8_t* prop_buf = (uint8_t*)calloc(1u, (size_t)prop_size);
    if (prop_buf == NULL) {
        close(fd);
        return probe_string(env, "FAIL|out of memory for GET_GPUPROPS (%d bytes)", prop_size);
    }
    gp.buffer = (uint64_t)(uintptr_t)prop_buf;
    gp.size = (uint32_t)prop_size;
    gp.flags = 0u;
    int got = ioctl(fd, MALI_IOCTL_GET_GPUPROPS, &gp);
    if (got < 0) {
        int e = errno;
        free(prop_buf);
        close(fd);
        return probe_string(env, "SKIP|KBASE_IOCTL_GET_GPUPROPS read refused: %s (errno %d)", strerror(e), e);
    }
    if (got > prop_size) got = prop_size;

    MaliKbaseProps p;
    parse_kbase_gpuprops(prop_buf, (size_t)got, &p);
    free(prop_buf);

    uint32_t csf_glb_ver = 0u, csf_groups = 0u, csf_streams = 0u;
    if (strcmp(frontend, "csf") == 0) {
        union mali_kbase_cs_get_glb_iface glb;
        memset(&glb, 0, sizeof glb);
        if (ioctl(fd, MALI_IOCTL_CS_GET_GLB_IFACE, &glb) == 0) {
            csf_glb_ver = glb.out.glb_version;
            csf_groups = glb.out.group_num;
            csf_streams = glb.out.total_stream_num;
        }
    }
    close(fd);

    uint32_t prod = p.product_id;
    uint32_t arch_major = (prod >> 12u) & 0xFu;
    uint32_t arch_minor = (prod >> 8u) & 0xFu;
    uint32_t arch_rev = (prod >> 4u) & 0xFu;
    uint32_t prod_major = prod & 0xFu;
    uint32_t kbase_prod = prod & 0xF00Fu;
    uint32_t cores = mali_popcount64(p.shader_present);
    uint32_t l2_kb = (p.l2_cache_log2 >= 10u && p.l2_cache_log2 <= 30u) ? (1u << (p.l2_cache_log2 - 10u)) : 0u;

    ReportNote("mali.kbase: open=%s; frontend=%s; uk=%u.%u; props=%u; product_id=0x%04x; kbase_product=0x%04x; raw_gpu_id=0x%" PRIx64 "; arch=%u.%u.%u; product_major=%u; rev=r%up%u; shader_present=0x%" PRIx64 "; shader_cores=%u; l2_present=0x%" PRIx64 "; l2_slices=%u; l2_cache_kb=%u; tiler_present=0x%" PRIx64 "; max_threads=%u; max_workgroup=%u; max_registers=%u; freq_khz_max=%u; core_features=0x%x; mem_features=0x%x; mmu_features=0x%x; gpu_features=0x%" PRIx64 "; csf_glb_ver=0x%x; csf_groups=%u; csf_streams=%u",
               open_mode, frontend, (unsigned)uk_major, (unsigned)uk_minor, p.prop_count, prod, kbase_prod,
               p.raw_gpu_id, arch_major, arch_minor, arch_rev, prod_major, p.major_rev, p.minor_rev,
               p.shader_present, cores, p.l2_present, p.l2_slices, l2_kb, p.tiler_present,
               p.max_threads, p.max_workgroup, p.max_registers, p.freq_khz_max, p.core_features,
               p.mem_features, p.mmu_features, p.gpu_features, csf_glb_ver, csf_groups, csf_streams);

    if (!p.has_product_id || prod == 0u) {
        return probe_string(env, "FAIL|KBASE_IOCTL_GET_GPUPROPS returned product_id 0");
    }
    return probe_string(env, "PASS|frontend=%s uk=%u.%u product=0x%04x cores=%u", frontend, (unsigned)uk_major,
                        (unsigned)uk_minor, prod, cores);
}

/* ---- Case 3: Mali Vulkan physical device & extensions ---- */

JNIEXPORT jstring JNICALL PROBE_FN(maliVulkanInfo)(JNIEnv* env, jclass cls) {
    (void)cls;
    MaliVkLoader v;
    char why[160] = "";
    if (!mali_vk_open(&v, ARM_VENDOR_ID, why, sizeof why)) {
        return probe_string(env, "SKIP|%s", why);
    }
    if (v.props.vendorID != ARM_VENDOR_ID) {
        uint32_t vid = v.props.vendorID;
        mali_vk_close(&v);
        return probe_string(env, "SKIP|Vulkan physical device is not ARM Mali (vendor 0x%04x)", vid);
    }

    uint32_t ext_count = 0u;
    VkExtensionProperties* exts = mali_vk_list_dev_exts(&v, &ext_count);
    bool has_ahb = mali_vk_has_ext(exts, ext_count, "VK_ANDROID_external_memory_android_hardware_buffer");
    bool has_foreign = mali_vk_has_ext(exts, ext_count, "VK_EXT_queue_family_foreign");
    bool has_ext_mem = mali_vk_has_ext(exts, ext_count, "VK_KHR_external_memory");
    bool has_ycbcr = mali_vk_has_ext(exts, ext_count, "VK_KHR_sampler_ycbcr_conversion");
    bool has_ded = mali_vk_has_ext(exts, ext_count, "VK_KHR_dedicated_allocation");
    bool has_req2 = mali_vk_has_ext(exts, ext_count, "VK_KHR_get_memory_requirements2");
    bool has_drm_mod = mali_vk_has_ext(exts, ext_count, "VK_EXT_image_drm_format_modifier");
    bool has_fc = mali_vk_has_ext(exts, ext_count, "VK_KHR_shader_float_controls") ||
                  v.props.apiVersion >= VK_API_VERSION_1_2;
    bool has_dp4a = mali_vk_has_ext(exts, ext_count, "VK_KHR_shader_integer_dot_product") ||
                    v.props.apiVersion >= VK_API_VERSION_1_3;
    bool has_f16_i8 = mali_vk_has_ext(exts, ext_count, "VK_KHR_shader_float16_int8") ||
                      v.props.apiVersion >= VK_API_VERSION_1_2;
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

    uint32_t drm_mod_count = 0u, afbc_mod_count = 0u;
    if (has_drm_mod && v.get_fmt_props2 != NULL) {
        VkDrmFormatModifierPropertiesListEXT ml;
        memset(&ml, 0, sizeof ml);
        ml.sType = VK_STRUCTURE_TYPE_DRM_FORMAT_MODIFIER_PROPERTIES_LIST_EXT;
        VkFormatProperties2 fp2;
        memset(&fp2, 0, sizeof fp2);
        fp2.sType = VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2;
        fp2.pNext = &ml;
        v.get_fmt_props2(v.phys, VK_FORMAT_R8G8B8A8_UNORM, &fp2);
        drm_mod_count = ml.drmFormatModifierCount;
        if (drm_mod_count > 0u && drm_mod_count <= 256u) {
            VkDrmFormatModifierPropertiesEXT* mods =
                (VkDrmFormatModifierPropertiesEXT*)calloc(drm_mod_count, sizeof(*mods));
            if (mods != NULL) {
                ml.pDrmFormatModifierProperties = mods;
                v.get_fmt_props2(v.phys, VK_FORMAT_R8G8B8A8_UNORM, &fp2);
                for (uint32_t i = 0; i < ml.drmFormatModifierCount; ++i) {
                    if ((uint32_t)(mods[i].drmFormatModifier >> 56u) == DRM_MOD_VENDOR_ARM) {
                        ++afbc_mod_count;
                    }
                }
                free(mods);
            }
        }
    }

    char name[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE];
    snprintf(name, sizeof name, "%s", v.props.deviceName);
    mali_sanitize_token(name);

    ReportNote("mali.vulkan: vendor_id=0x%04x; device_id=0x%08x; device_type=%u; api=%u.%u.%u; driver=0x%08x; name=%s; ahb_ext=%d; foreign_ext=%d; ext_mem=%d; ycbcr=%d; ded_alloc=%d; mem_req2=%d; drm_mod_ext=%d; drm_mods=%u; afbc_mods=%u; f16_int8=%d; cs_shared_mem=%u; max_img_2d=%u; max_wg_inv=%u; subgroup_size=%u; f16_denorm_preserve=%d; f16_denorm_ftz=%d; dp4a_signed=%d; dp4a_unsigned=%d; dp4a_mixed=%d",
               v.props.vendorID, v.props.deviceID, (unsigned)v.props.deviceType,
               VK_VERSION_MAJOR(v.props.apiVersion), VK_VERSION_MINOR(v.props.apiVersion),
               VK_VERSION_PATCH(v.props.apiVersion), v.props.driverVersion, name,
               has_ahb ? 1 : 0, has_foreign ? 1 : 0, has_ext_mem ? 1 : 0, has_ycbcr ? 1 : 0,
               has_ded ? 1 : 0, has_req2 ? 1 : 0, has_drm_mod ? 1 : 0, drm_mod_count, afbc_mod_count,
               has_f16_i8 ? 1 : 0, v.props.limits.maxComputeSharedMemorySize, v.props.limits.maxImageDimension2D,
               v.props.limits.maxComputeWorkGroupInvocations, subgroup_size,
               f16_preserve, f16_ftz, dp4_signed, dp4_unsigned, dp4_mixed);

    uint32_t vid = v.props.vendorID;
    uint32_t did = v.props.deviceID;
    mali_vk_close(&v);
    return probe_string(env, "PASS|vendor=0x%04x device=0x%08x ahb=%d drm_mod=%d", vid, did,
                        has_ahb ? 1 : 0, has_drm_mod ? 1 : 0);
}

/* ---- Case 4: Mali AHardwareBuffer gralloc scanout & AFBC layout probe ---- */

static uint64_t afbc_16x16_estimate_bytes(uint32_t w, uint32_t h) {
    uint32_t bw = (w + 15u) / 16u;
    uint32_t bh = (h + 15u) / 16u;
    uint32_t hdr = mali_align_up(bw * bh * 16u, 4096u);
    uint64_t body = (uint64_t)bw * 16u * (uint64_t)bh * 16u * 4u;
    return ((uint64_t)hdr + body + 4095u) / 4096u * 4096u;
}

static const char* classify_mali_ahb_layout(uint32_t w, uint32_t h, uint32_t stride, int64_t bytes) {
    if (bytes < 0) return "unknown_size";
    uint64_t lintight = (uint64_t)stride * 4u * h;
    uint64_t lintight_pg = (lintight + 4095u) / 4096u * 4096u;
    uint64_t lin16 = (uint64_t)stride * 4u * mali_align_up(h, 16u);
    uint64_t lin16_pg = (lin16 + 4095u) / 4096u * 4096u;
    uint64_t lin32 = (uint64_t)stride * 4u * mali_align_up(h, 32u);
    uint64_t lin32_pg = (lin32 + 4095u) / 4096u * 4096u;
    uint64_t afbc = afbc_16x16_estimate_bytes(w, h);
    if ((uint64_t)bytes == afbc && afbc != lintight_pg && afbc != lin16_pg) {
        return "afbc_16x16_match";
    }
    if ((uint64_t)bytes == lintight || (uint64_t)bytes == lintight_pg) {
        return "linear_tight";
    }
    if ((uint64_t)bytes == lin16 || (uint64_t)bytes == lin16_pg) {
        return "linear_align16";
    }
    if ((uint64_t)bytes == lin32 || (uint64_t)bytes == lin32_pg) {
        return "linear_align32";
    }
    if ((uint64_t)bytes > lin16_pg) {
        return "afbc_or_tiled_extra";
    }
    return "other";
}

static bool mali_probe_cpu_linear_sentinel(const MaliAhbApi* api, char* status, size_t status_size) {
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

    MaliAhbHandle h;
    if (!mali_ahb_inspect_handle(api, b, &h)) {
        api->release(b);
        snprintf(status, status_size, "no_handle");
        return false;
    }
    int64_t sz = mali_dmabuf_size_bytes(h.fd);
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
    mali_ahb_handle_close(&h);
    api->release(b);
    return ok;
}

JNIEXPORT jstring JNICALL PROBE_FN(maliAhbGralloc)(JNIEnv* env, jclass cls) {
    (void)cls;
    uint32_t vk_vid = 0u;
    bool vk_is_arm = mali_detect_vendor_is_arm(&vk_vid);
    const char* dev_mali0 = probe_dev_node("/dev/mali0");
    if (!vk_is_arm && strcmp(dev_mali0, "absent") == 0) {
        return probe_string(env, "SKIP|not a Mali device (vk vendor 0x%04x, /dev/mali0 absent)", vk_vid);
    }

    MaliAhbApi api;
    if (!mali_ahb_load(&api)) {
        return probe_string(env, "SKIP|AHardwareBuffer API unavailable in libandroid.so");
    }

    static const uint32_t SIZES[][2] = {
        {1280u, 720u},
        {1920u, 1080u},
        {512u, 512u},
        {64u, 64u},
        {1u, 1u},
    };
    static const struct {
        const char* name;
        uint64_t usage;
    } USAGES[] = {
        {"android_sc", AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE |
                           AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY},
        {"gpu", AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE},
        {"cpu_write+gpu", AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN | AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT |
                              AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE},
    };

    uint32_t total_ok = 0u, sc_afbc_n = 0u, sc_total_n = 0u;
    const char* sc_720_layout = "untested";
    uint32_t sc_720_stride = 0u;
    int64_t sc_720_bytes = -1;

    for (size_t u = 0; u < sizeof(USAGES) / sizeof(USAGES[0]); ++u) {
        for (size_t i = 0; i < sizeof(SIZES) / sizeof(SIZES[0]); ++i) {
            uint32_t w = SIZES[i][0], h = SIZES[i][1];
            if (u == 2u && !((w == 64u && h == 64u) || (w == 1280u && h == 720u))) continue;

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
                    ReportNote("mali.ahb.probe: usage=%s; fmt=RGBA8; size=%ux%u; alloc_rc=%d",
                               USAGES[u].name, w, h, alloc_rc);
                }
                continue;
            }
            ++total_ok;
            api.describe(b, &d);
            MaliAhbHandle hh;
            bool got_h = mali_ahb_inspect_handle(&api, b, &hh);
            int64_t bytes = got_h ? mali_dmabuf_size_bytes(hh.fd) : -1;
            const char* layout = classify_mali_ahb_layout(w, h, d.stride, bytes);
            uint64_t afbc_est = afbc_16x16_estimate_bytes(w, h);

            if (u == 0u && !(w == 1u && h == 1u)) {
                ++sc_total_n;
                if (strncmp(layout, "afbc", 4u) == 0) ++sc_afbc_n;
            }
            if (u == 0u && w == 1280u && h == 720u) {
                sc_720_layout = layout;
                sc_720_stride = d.stride;
                sc_720_bytes = bytes;
            }

            ReportNote("mali.ahb.probe: usage=%s; fmt=RGBA8; size=%ux%u; stride=%u; bytes=%lld; nfds=%u; nints=%u; ints=%08x,%08x,%08x,%08x; layout=%s; afbc16_est=%" PRIu64,
                       USAGES[u].name, w, h, d.stride, (long long)bytes, hh.nfds, hh.nints,
                       hh.ints[0], hh.ints[1], hh.ints[2], hh.ints[3], layout, afbc_est);
            mali_ahb_handle_close(&hh);
            api.release(b);
        }
    }

    char cpu_status[64] = "";
    (void)mali_probe_cpu_linear_sentinel(&api, cpu_status, sizeof cpu_status);
    mali_ahb_unload(&api);

    ReportNote("mali.ahb.summary: scanout_afbc=%s; sc_720_layout=%s; sc_720_stride=%u; sc_720_bytes=%lld; sc_afbc=%u/%u; cpu_linear=%s",
               (sc_total_n > 0u && sc_afbc_n > 0u) ? "true" : "false", sc_720_layout, sc_720_stride,
               (long long)sc_720_bytes, sc_afbc_n, sc_total_n, cpu_status);

    if (total_ok == 0u) {
        return probe_string(env, "FAIL|no AHardwareBuffer allocation succeeded");
    }
    return probe_string(env, "PASS|ok=%u sc_afbc=%u/%u cpu=%s", total_ok, sc_afbc_n, sc_total_n, cpu_status);
}
