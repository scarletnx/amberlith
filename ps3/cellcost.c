// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// PS3 Cell Broadband Engine hardware cost-calibration probes (suite "cellcost", pace family):
// measures real PPU scalar latency, SPU mailbox/kickoff + MFC DMA round-trips, 1x SPE and 6x SPE
// double-buffered XDR streaming bandwidth vs PPU VMX, and RSX NV0039 local-to-local copy vs
// direct uncached PPU GDDR3 readback, with 5x interleaved runs, bit-exact verification, and
// bounded mftb timeout guards. Emits structured "type":"metric" lines in report.jsonl plus
// sanitised cost_profile.json and drop-in xspe-cost-ps3-cell.lisp files in the run folder.

#include "cellcost.h"

#include <lv2/spu.h>
#include <malloc.h>
#include <math.h>
#include <ppu-asm.h>
#include <ppu-lv2.h>
#include <rsx/gcm_sys.h>
#include <rsx/rsx.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/spu.h>
#include <sys/systime.h>

#include "check.h"
#include "cores.h"
#include "costexport.h"
#include "report.h"
#include "reservation.h"
#include "runner.h"
#include "screen.h"
#include "spu/spu_protocol.h"

static const char *const SUITE = "cellcost";
static const char *const NOTIME_REASON =
    "the mode word notime asks for no times, and a time is all this case has";

/// The embedded SPU program shared with ps3/spu.c (ps3.mk, bin2s).
extern const uint8_t amberlith_spu_elf[];

constexpr uint32_t COST_RUNS = COST_SAMPLES_MAX;
constexpr uint32_t COST_W1_PPU_BATCH = 2000u;
constexpr uint32_t COST_W1_SPU_BATCH = 64u;
constexpr uint32_t COST_TIMEOUT_SEC = 3u;
constexpr uint32_t COST_SPU_EBUSY = 0x8001000Au;
constexpr uint32_t COST_W2_FLOATS = SPU_COST_TILE_FLOATS;
constexpr uint32_t COST_W3_BYTES = SPU_COST_STREAM_TILES * SPU_COST_TILE_BYTES;
constexpr uint32_t COST_W3_FLOATS = COST_W3_BYTES / 4u;
constexpr uint32_t COST_RSX_LABEL_IDX = 66u;
constexpr uint32_t COST_W1_EXPECT_FNV = 0x813a0cf5u;
constexpr uint32_t COST_W2_EXPECT_FNV = 0x006f4dc5u;
constexpr uint32_t COST_W3_EXPECT_FNV = 0x6b729dc5u;

/// Single-allocation XDR arena layout (all regions 64 KiB aligned).
constexpr size_t ARENA_W1_SRC = 0u;
constexpr size_t ARENA_W1_PPU = ARENA_W1_SRC + 65536u;
constexpr size_t ARENA_W1_SPU = ARENA_W1_PPU + 65536u;
constexpr size_t ARENA_W2_SRC = ARENA_W1_SPU + 65536u;
constexpr size_t ARENA_W2_SPU = ARENA_W2_SRC + 65536u;
constexpr size_t ARENA_W2_PPU = ARENA_W2_SPU + 65536u;
constexpr size_t ARENA_W3_SRC = ARENA_W2_PPU + 65536u;
constexpr size_t ARENA_W3_SPU = ARENA_W3_SRC + COST_W3_BYTES;
constexpr size_t ARENA_W3_PPU = ARENA_W3_SPU + COST_W3_BYTES;
constexpr size_t ARENA_XDR_TMP = ARENA_W3_PPU + COST_W3_BYTES;
constexpr size_t ARENA_BYTES = ARENA_XDR_TMP + 65536u;

static_assert(sizeof(SpuCostJob) == 128u, "SpuCostJob must occupy one 128-byte cache line");
static_assert(sizeof(SpuCostAck) == 128u, "SpuCostAck must occupy one 128-byte cache line");
static_assert(COST_RUNS == 5u, "cost calibration uses 5 interleaved runs");

static struct {
    char run_dir[RUNNER_PATH_MAX];
    bool timing;
    uint64_t tb_hz;
    uint64_t timeout_ticks;
    uint8_t *arena;
    alignas(128) SpuCostJob jobs[SPU_THREADS];
    alignas(128) volatile SpuCostAck acks[SPU_THREADS];
    sysSpuImage image;
    sys_spu_group_t group;
    sys_spu_thread_t threads[SPU_THREADS];
    bool spu_up;
    uint32_t seq;
    uint32_t rsx_label_val;
    CostProfile profile;
} g_cellcost = { .timing = true, .seq = 1u, .rsx_label_val = 100u };

void Ps3CellCostConfigure(const char *run_directory, bool timing) {
    g_cellcost.timing = timing;
    if (run_directory != nullptr) {
        snprintf(g_cellcost.run_dir, sizeof(g_cellcost.run_dir), "%s", run_directory);
    } else {
        g_cellcost.run_dir[0] = '\0';
    }
}

static inline uint64_t NowTicks(void) {
    return Ps3TimeBase();
}

static double TicksToNs(double ticks) {
    return g_cellcost.tb_hz > 0u ? (ticks * 1e9) / (double)g_cellcost.tb_hz : 0.0;
}

static uint32_t NsToUs(double ns) {
    if (!(ns > 0.0)) {
        return 1u;
    }
    const double us = ns / 1000.0 + 0.5;
    if (us < 1.0) {
        return 1u;
    }
    return us >= 4294967295.0 ? 4294967295u : (uint32_t)us;
}

static uint64_t RoundPosU64(double v) {
    if (!(v > 0.0)) {
        return 1u;
    }
    const double r = v + 0.5;
    return r < 1.0 ? 1u : (uint64_t)r;
}

static double Median5(const double v[COST_RUNS]) {
    double tmp[COST_RUNS] = { v[0], v[1], v[2], v[3], v[4] };
    for (uint32_t i = 0u; i < COST_RUNS; ++i) {
        for (uint32_t j = i + 1u; j < COST_RUNS; ++j) {
            if (tmp[j] < tmp[i]) {
                const double t = tmp[i];
                tmp[i] = tmp[j];
                tmp[j] = t;
            }
        }
    }
    return tmp[COST_RUNS / 2u];
}

static uint32_t Fnv1aU32(const uint32_t *buf, uint32_t count) {
    uint32_t h = 2166136261u;
    for (uint32_t i = 0u; i < count; ++i) {
        const uint32_t v = buf[i];
        h ^= (v & 0xFFu);
        h *= 16777619u;
        h ^= ((v >> 8) & 0xFFu);
        h *= 16777619u;
        h ^= ((v >> 16) & 0xFFu);
        h *= 16777619u;
        h ^= ((v >> 24) & 0xFFu);
        h *= 16777619u;
    }
    return h;
}

static bool CompareU32(const uint32_t *a, const uint32_t *b, uint32_t count) {
    for (uint32_t i = 0u; i < count; ++i) {
        if (a[i] != b[i]) {
            return false;
        }
    }
    return true;
}

static void SeedU32(uint32_t *dst, uint32_t count, uint32_t seed) {
    for (uint32_t i = 0u; i < count; ++i) {
        dst[i] = seed + i * 5u;
    }
}

/// Exact dyadic IEEE-754 f32 values (0.5, 1.0, ..., 32.0 repeating) so y = 2.0 * x + 1.5 is
/// bit-identical across PPU VMX and SPU SIMD regardless of rounding mode.
static void SeedF32Dyadic(uint32_t *dst, uint32_t count) {
    uint32_t lut[64] = { 0 };
    for (uint32_t k = 0u; k < 64u; ++k) {
        const float f = 0.5f * (float)(k + 1u);
        uint32_t bits = 0u;
        memcpy(&bits, &f, sizeof(bits));
        lut[k] = bits;
    }
    for (uint32_t i = 0u; i < count; ++i) {
        dst[i] = lut[i & 63u];
    }
}

static void PpuScalarUpdate(const uint32_t *src, uint32_t *dst, uint32_t count) {
    for (uint32_t i = 0u; i < count; ++i) {
        dst[i] = src[i] * 3u + 7u;
    }
}

/// PPU 128-bit VMX SAXPY (y = 2.0f * x + 1.5f) over 16-byte-aligned float arrays.
static void PpuVmxSaxpy(const float *src, float *dst, uint32_t count) {
    static const alignas(16) float VA[4] = { 2.0f, 2.0f, 2.0f, 2.0f };
    static const alignas(16) float VB[4] = { 1.5f, 1.5f, 1.5f, 1.5f };
    const uint32_t nvec = count / 4u;
    if (nvec == 0u) {
        return;
    }
    uint64_t off = 0u;
    __asm__ volatile("lvx 2, 0, %2\n"
                     "lvx 3, 0, %3\n"
                     "mtctr %1\n"
                     "1:\n"
                     "lvx 0, %0, %4\n"
                     "vmaddfp 1, 0, 2, 3\n"
                     "stvx 1, %0, %5\n"
                     "addi %0, %0, 16\n"
                     "bdnz 1b\n"
                     : "+b"(off)
                     : "r"(nvec), "r"(VA), "r"(VB), "r"(src), "r"(dst)
                     : "ctr", "memory", "v0", "v1", "v2", "v3");
}

static void RecordMetric(const char *domain, const char *name, const char *unit, uint32_t bytes,
                         const double samples[COST_RUNS], double median, double mbps,
                         bool has_fnv1a, uint32_t fnv1a, bool ok) {
    CostMetric m = {
        .domain = domain,
        .name = name,
        .unit = unit,
        .bytes = bytes,
        .median = median,
        .sample_count = COST_RUNS,
        .mbps = mbps,
        .fs_per_byte = CostMbpsToFsPerByte(mbps),
        .fnv1a = fnv1a,
        .has_fnv1a = has_fnv1a,
        .ok = ok,
    };
    for (uint32_t i = 0u; i < COST_RUNS; ++i) {
        m.samples[i] = samples[i];
    }
    CostExportEmitMetricLine(SUITE, &m);
    if (g_cellcost.profile.metric_count < COST_METRICS_MAX) {
        g_cellcost.profile.metrics[g_cellcost.profile.metric_count++] = m;
    }
}

static void AddRate(const char *key_lisp, uint64_t fs_value) {
    if (fs_value == 0u || g_cellcost.profile.rate_count >= COST_RATES_MAX) {
        return;
    }
    g_cellcost.profile.rates[g_cellcost.profile.rate_count++] = (CostRate){
        .key_lisp = key_lisp,
        .fs_value = fs_value,
    };
}

static void AddProp(const char *model, const char *prop, uint64_t value) {
    if (value == 0u || g_cellcost.profile.prop_count >= COST_PROPS_MAX) {
        return;
    }
    g_cellcost.profile.props[g_cellcost.profile.prop_count++] = (CostModelProp){
        .model = model,
        .prop = prop,
        .value = value,
    };
}

static bool BeginCase(const char *name, bool needs_spu) {
    if (!g_cellcost.timing) {
        ReportSkip(SUITE, name, REPORT_REASON_ASKED, NOTIME_REASON);
        return false;
    }
    if (!ReportStart(SUITE, name)) {
        return false;
    }
    if (needs_spu && CoresDeterministic()) {
        ReportSkip(SUITE, name, REPORT_REASON_ASKED,
                   "the mode word deterministic asks for one thread of one core, and this case's "
                   "question is the Cell's SPUs, other processors");
        return false;
    }
    return true;
}

static bool SpuStartGroup(void) {
    if (g_cellcost.spu_up) {
        return true;
    }
    memset(g_cellcost.jobs, 0, sizeof(g_cellcost.jobs));
    memset((void *)g_cellcost.acks, 0, sizeof(g_cellcost.acks));
    const s32 init_rc = sysSpuInitialize(SPU_THREADS, 0);
    if (init_rc != 0 && (uint32_t)init_rc != COST_SPU_EBUSY) {
        return false;
    }
    if (sysSpuImageImport(&g_cellcost.image, amberlith_spu_elf, SPU_IMAGE_DIRECT) != 0) {
        return false;
    }
    static const char GNAME[] = "ambrcst";
    sysSpuThreadGroupAttribute gattr = { 0 };
    sysSpuThreadGroupAttributeInitialize(gattr);
    sysSpuThreadGroupAttributeName(gattr, GNAME);
    if (sysSpuThreadGroupCreate(&g_cellcost.group, SPU_THREADS, 100, &gattr) != 0) {
        return false;
    }
    static const char TNAME[] = "ambrct";
    const uint64_t shared_ea = (uint64_t)(uintptr_t)g_cellcost.jobs;
    for (uint32_t i = 0u; i < SPU_THREADS; ++i) {
        sysSpuThreadAttribute tattr = { 0 };
        sysSpuThreadAttributeInitialize(tattr);
        sysSpuThreadAttributeName(tattr, TNAME);
        sysSpuThreadArgument targ = { SPU_COMMAND_COST, shared_ea, (uint64_t)i, 0u };
        if (sysSpuThreadInitialize(&g_cellcost.threads[i], g_cellcost.group, i, &g_cellcost.image,
                                   &tattr, &targ) != 0) {
            (void)sysSpuThreadGroupDestroy(g_cellcost.group);
            return false;
        }
    }
    if (sysSpuThreadGroupStart(g_cellcost.group) != 0) {
        (void)sysSpuThreadGroupDestroy(g_cellcost.group);
        return false;
    }
    g_cellcost.spu_up = true;
    return true;
}

static bool SpuDispatch(uint32_t count, uint32_t cmd, uint64_t *wall_ticks,
                        uint32_t *max_dec_ticks) {
    if (!g_cellcost.spu_up || count == 0u || count > SPU_THREADS) {
        return false;
    }
    const uint32_t seq = g_cellcost.seq++;
    const uint32_t msg = (cmd << 24) | (seq & 0x00FFFFFFu);
    __asm__ volatile("sync" ::: "memory");
    const uint64_t t0 = NowTicks();
    for (uint32_t s = 0u; s < count; ++s) {
        if (sysSpuThreadWriteMb(g_cellcost.threads[s], msg) != 0) {
            return false;
        }
    }
    const uint64_t deadline = t0 + g_cellcost.timeout_ticks;
    for (uint32_t s = 0u; s < count; ++s) {
        while (g_cellcost.acks[s].seq != seq) {
            if (NowTicks() > deadline) {
                return false;
            }
        }
    }
    const uint64_t t1 = NowTicks();
    __asm__ volatile("lwsync" ::: "memory");
    uint32_t max_dec = 0u;
    for (uint32_t s = 0u; s < count; ++s) {
        if (g_cellcost.acks[s].status != 1u && cmd != SPU_COST_CMD_EXIT) {
            return false;
        }
        if (g_cellcost.acks[s].dec_ticks > max_dec) {
            max_dec = g_cellcost.acks[s].dec_ticks;
        }
    }
    if (wall_ticks != nullptr) {
        *wall_ticks = t1 - t0;
    }
    if (max_dec_ticks != nullptr) {
        *max_dec_ticks = max_dec;
    }
    return true;
}

static void SpuStopGroup(void) {
    if (!g_cellcost.spu_up) {
        return;
    }
    if (!SpuDispatch(SPU_THREADS, SPU_COST_CMD_EXIT, nullptr, nullptr)) {
        (void)sysSpuThreadGroupTerminate(g_cellcost.group, 0);
    }
    u32 cause = 0u;
    u32 status = 0u;
    (void)sysSpuThreadGroupJoin(g_cellcost.group, &cause, &status);
    (void)sysSpuThreadGroupDestroy(g_cellcost.group);
    (void)sysSpuImageClose(&g_cellcost.image);
    g_cellcost.spu_up = false;
}

static void ProbePpuTinyScalar(void) {
    static const char *const NAME = "PPU tiny scalar control (128 B) and 79.8 MHz timebase";
    if (!BeginCase(NAME, false)) {
        return;
    }
    uint32_t *const src = (uint32_t *)(g_cellcost.arena + ARENA_W1_SRC);
    uint32_t *const dst = (uint32_t *)(g_cellcost.arena + ARENA_W1_PPU);
    SeedU32(src, SPU_COST_W1_WORDS, 3u);
    for (uint32_t k = 0u; k < 16u; ++k) {
        PpuScalarUpdate(src, dst, SPU_COST_W1_WORDS);
    }
    double runs_ns[COST_RUNS] = { 0 };
    for (uint32_t r = 0u; r < COST_RUNS; ++r) {
        const uint64_t t0 = NowTicks();
        for (uint32_t k = 0u; k < COST_W1_PPU_BATCH; ++k) {
            PpuScalarUpdate(src, dst, SPU_COST_W1_WORDS);
        }
        const uint64_t t1 = NowTicks();
        runs_ns[r] = TicksToNs((double)(t1 - t0) / (double)COST_W1_PPU_BATCH);
    }
    const double med = Median5(runs_ns);
    const uint32_t hash = Fnv1aU32(dst, SPU_COST_W1_WORDS);
    const bool ok = g_cellcost.tb_hz > 0u && hash == COST_W1_EXPECT_FNV;
    RecordMetric("ppu", "ppu_tiny_scalar_128b", "ns", SPU_COST_W1_WORDS * 4u, runs_ns, med, 0.0,
                 true, hash, ok);
    char detail[256];
    snprintf(detail, sizeof(detail),
             "timebase=%llu Hz; 128 B scalar median %.2f ns (fnv1a 0x%08x, expected 0x%08x)",
             (unsigned long long)g_cellcost.tb_hz, med, (unsigned)hash,
             (unsigned)COST_W1_EXPECT_FNV);
    ReportCaseTimeFrom(SUITE, NAME, CHECK_EXACT, REPORT_FROM_SPEC, ok, detail, NsToUs(med));
}

static void ProbeSpuMailboxAndTinyDma(void) {
    static const char *const NAME = "SPU mailbox round-trip and 128 B MFC DMA offload latency";
    if (!BeginCase(NAME, true)) {
        return;
    }
    if (!SpuStartGroup()) {
        ReportSkip(SUITE, NAME, REPORT_REASON_UNAVAILABLE,
                   "sys_spu thread group could not be started");
        return;
    }
    uint32_t *const src = (uint32_t *)(g_cellcost.arena + ARENA_W1_SRC);
    uint32_t *const dst_ppu = (uint32_t *)(g_cellcost.arena + ARENA_W1_PPU);
    uint32_t *const dst_spu = (uint32_t *)(g_cellcost.arena + ARENA_W1_SPU);
    SeedU32(src, SPU_COST_W1_WORDS, 3u);
    PpuScalarUpdate(src, dst_ppu, SPU_COST_W1_WORDS);
    memset(dst_spu, 0, SPU_COST_W1_WORDS * 4u);

    g_cellcost.jobs[0] = (SpuCostJob){
        .src_ea = (uint64_t)(uintptr_t)src,
        .dst_ea = (uint64_t)(uintptr_t)dst_spu,
        .tile_start = 0u,
        .tile_count = 0u,
    };

    bool ok = SpuDispatch(1u, SPU_COST_CMD_TINY_128B, nullptr, nullptr);
    double wall_ns[COST_RUNS] = { 0 };
    double dec_ns[COST_RUNS] = { 0 };
    for (uint32_t r = 0u; r < COST_RUNS && ok; ++r) {
        uint64_t sum_wall = 0u;
        uint64_t sum_dec = 0u;
        for (uint32_t k = 0u; k < COST_W1_SPU_BATCH; ++k) {
            uint64_t wt = 0u;
            uint32_t dt = 0u;
            if (!SpuDispatch(1u, SPU_COST_CMD_TINY_128B, &wt, &dt)) {
                ok = false;
                break;
            }
            sum_wall += wt;
            sum_dec += dt;
        }
        if (ok) {
            wall_ns[r] = TicksToNs((double)sum_wall / (double)COST_W1_SPU_BATCH);
            dec_ns[r] = TicksToNs((double)sum_dec / (double)COST_W1_SPU_BATCH);
        }
    }
    const double med_wall = Median5(wall_ns);
    const double med_dec = Median5(dec_ns);
    const uint32_t hash = Fnv1aU32(dst_spu, SPU_COST_W1_WORDS);
    const bool parity = ok && CompareU32(dst_ppu, dst_spu, SPU_COST_W1_WORDS);
    RecordMetric("spu", "spu_tiny_offload_128b_wall", "ns", SPU_COST_W1_WORDS * 4u, wall_ns,
                 med_wall, 0.0, true, hash, parity);
    RecordMetric("spu", "spu_tiny_offload_128b_dec", "ns", SPU_COST_W1_WORDS * 4u, dec_ns, med_dec,
                 0.0, true, hash, parity);

    if (parity) {
        const double kick_ns = med_wall > med_dec ? (med_wall - med_dec) : med_wall;
        AddProp("cell-ppu", ":spu-mbox-kick-ns", RoundPosU64(kick_ns));
        AddProp("cell-spu", ":dispatch-overhead-ns", RoundPosU64(kick_ns));
        AddProp("cell-spu", ":mfc-setup-ns", RoundPosU64(med_dec));
        AddRate("(:spu :kick)", RoundPosU64(kick_ns * 1e6));
    }
    char detail[256];
    snprintf(detail, sizeof(detail),
             "128 B SPU offload wall=%.2f ns, dec=%.2f ns, parity=%s (fnv1a 0x%08x)", med_wall,
             med_dec, parity ? "ok" : "mismatch", (unsigned)hash);
    ReportCaseTimeFrom(SUITE, NAME, CHECK_EXACT, REPORT_FROM_SPEC, parity, detail,
                       NsToUs(med_wall));
}

static void ProbeSingleSpeAndDma16k(void) {
    static const char *const NAME = "1x SPE 16 KiB and 64 KiB MFC DMA and SIMD SAXPY vs PPU VMX";
    if (!BeginCase(NAME, true)) {
        return;
    }
    if (!SpuStartGroup()) {
        ReportSkip(SUITE, NAME, REPORT_REASON_UNAVAILABLE,
                   "sys_spu thread group could not be started");
        return;
    }
    uint32_t *const src = (uint32_t *)(g_cellcost.arena + ARENA_W2_SRC);
    uint32_t *const dst_spu = (uint32_t *)(g_cellcost.arena + ARENA_W2_SPU);
    uint32_t *const dst_ppu = (uint32_t *)(g_cellcost.arena + ARENA_W2_PPU);
    SeedF32Dyadic(src, COST_W2_FLOATS);
    memset(dst_spu, 0, SPU_COST_TILE_BYTES);
    memset(dst_ppu, 0, SPU_COST_TILE_BYTES);

    g_cellcost.jobs[0] = (SpuCostJob){
        .src_ea = (uint64_t)(uintptr_t)src,
        .dst_ea = (uint64_t)(uintptr_t)dst_spu,
        .tile_start = 0u,
        .tile_count = 1u,
    };

    /* 16 KiB single-MFC DMA round-trip (warmup + 5x runs) */
    bool ok = SpuDispatch(1u, SPU_COST_CMD_DMA_16K, nullptr, nullptr);
    double dma16_wall[COST_RUNS] = { 0 };
    double dma16_dec[COST_RUNS] = { 0 };
    for (uint32_t r = 0u; r < COST_RUNS && ok; ++r) {
        uint64_t wt = 0u;
        uint32_t dt = 0u;
        if (!SpuDispatch(1u, SPU_COST_CMD_DMA_16K, &wt, &dt)) {
            ok = false;
            break;
        }
        dma16_wall[r] = TicksToNs((double)wt);
        dma16_dec[r] = TicksToNs((double)dt);
    }
    const bool dma16_ok = ok && CompareU32(src, dst_spu, SPU_COST_DMA_16K_BYTES / 4u);

    /* 64 KiB 1x SPE SIMD SAXPY vs PPU VMX (warmup + 5x interleaved runs) */
    PpuVmxSaxpy((const float *)src, (float *)dst_ppu, COST_W2_FLOATS);
    if (ok) {
        ok = SpuDispatch(1u, SPU_COST_CMD_SIMD_64K, nullptr, nullptr);
    }
    double spu64_wall[COST_RUNS] = { 0 };
    double spu64_dec[COST_RUNS] = { 0 };
    double ppu64_ns[COST_RUNS] = { 0 };
    for (uint32_t r = 0u; r < COST_RUNS && ok; ++r) {
        memset(dst_spu, 0, SPU_COST_TILE_BYTES);
        uint64_t wt = 0u;
        uint32_t dt = 0u;
        if (!SpuDispatch(1u, SPU_COST_CMD_SIMD_64K, &wt, &dt)) {
            ok = false;
            break;
        }
        spu64_wall[r] = TicksToNs((double)wt);
        spu64_dec[r] = TicksToNs((double)dt);

        memset(dst_ppu, 0, SPU_COST_TILE_BYTES);
        __asm__ volatile("sync" ::: "memory");
        const uint64_t t0 = NowTicks();
        PpuVmxSaxpy((const float *)src, (float *)dst_ppu, COST_W2_FLOATS);
        const uint64_t t1 = NowTicks();
        ppu64_ns[r] = TicksToNs((double)(t1 - t0));
    }

    const double med_dma16_wall = Median5(dma16_wall);
    const double med_dma16_dec = Median5(dma16_dec);
    const double med_spu64_wall = Median5(spu64_wall);
    const double med_spu64_dec = Median5(spu64_dec);
    const double med_ppu64 = Median5(ppu64_ns);
    const uint32_t hash = Fnv1aU32(dst_spu, COST_W2_FLOATS);
    const bool parity = ok && dma16_ok && CompareU32(dst_spu, dst_ppu, COST_W2_FLOATS) &&
                        hash == COST_W2_EXPECT_FNV;
    const double dma16_mbps =
        med_dma16_dec > 0.0 ? (2.0 * (double)SPU_COST_DMA_16K_BYTES) / (med_dma16_dec * 1e-3) : 0.0;
    const double spu64_mbps =
        med_spu64_wall > 0.0 ? (2.0 * (double)SPU_COST_TILE_BYTES) / (med_spu64_wall * 1e-3) : 0.0;
    const double ppu64_mbps =
        med_ppu64 > 0.0 ? (2.0 * (double)SPU_COST_TILE_BYTES) / (med_ppu64 * 1e-3) : 0.0;

    RecordMetric("spu", "spu_mfc_dma_16k_wall", "ns", SPU_COST_DMA_16K_BYTES, dma16_wall,
                 med_dma16_wall, 0.0, false, 0u, dma16_ok);
    RecordMetric("spu", "spu_mfc_dma_16k_dec", "ns", SPU_COST_DMA_16K_BYTES, dma16_dec,
                 med_dma16_dec, dma16_mbps, false, 0u, dma16_ok);
    RecordMetric("spu", "spu_1spe_simd_64k_wall", "ns", SPU_COST_TILE_BYTES, spu64_wall,
                 med_spu64_wall, spu64_mbps, true, hash, parity);
    RecordMetric("spu", "spu_1spe_simd_64k_dec", "ns", SPU_COST_TILE_BYTES, spu64_dec,
                 med_spu64_dec, 0.0, true, hash, parity);
    RecordMetric("ppu", "ppu_vmx_simd_64k", "ns", SPU_COST_TILE_BYTES, ppu64_ns, med_ppu64,
                 ppu64_mbps, true, hash, parity);

    if (parity) {
        AddRate("(:spu :stream :xdr-1spe)", CostMbpsToFsPerByte(spu64_mbps));
    }
    char detail[256];
    snprintf(detail, sizeof(detail),
             "16K DMA=%.2f ns (%.0f MB/s); 64K 1xSPE=%.2f ns (%.0f MB/s) vs PPU VMX=%.2f ns",
             med_dma16_dec, dma16_mbps, med_spu64_wall, spu64_mbps, med_ppu64);
    ReportCaseTimeFrom(SUITE, NAME, CHECK_EXACT, REPORT_FROM_SPEC, parity, detail,
                       NsToUs(med_spu64_wall));
}

static void ProbeSixSpeStreaming2M(void) {
    static const char *const NAME = "6x SPE 2 MiB double-buffered XDR streaming vs PPU VMX";
    if (!BeginCase(NAME, true)) {
        return;
    }
    if (!SpuStartGroup()) {
        ReportSkip(SUITE, NAME, REPORT_REASON_UNAVAILABLE,
                   "sys_spu thread group could not be started");
        return;
    }
    uint32_t *const src = (uint32_t *)(g_cellcost.arena + ARENA_W3_SRC);
    uint32_t *const dst_spu = (uint32_t *)(g_cellcost.arena + ARENA_W3_SPU);
    uint32_t *const dst_ppu = (uint32_t *)(g_cellcost.arena + ARENA_W3_PPU);
    SeedF32Dyadic(src, COST_W3_FLOATS);
    memset(dst_spu, 0, COST_W3_BYTES);
    memset(dst_ppu, 0, COST_W3_BYTES);

    /* Partition 32 x 64 KiB tiles across 6 SPEs: SPEs 0..1 get 6 tiles, SPEs 2..5 get 5 tiles. */
    uint32_t cursor = 0u;
    for (uint32_t s = 0u; s < SPU_THREADS; ++s) {
        const uint32_t cnt = s < (SPU_COST_STREAM_TILES % SPU_THREADS)
                                 ? (SPU_COST_STREAM_TILES / SPU_THREADS + 1u)
                                 : (SPU_COST_STREAM_TILES / SPU_THREADS);
        g_cellcost.jobs[s] = (SpuCostJob){
            .src_ea = (uint64_t)(uintptr_t)src,
            .dst_ea = (uint64_t)(uintptr_t)dst_spu,
            .tile_start = cursor,
            .tile_count = cnt,
        };
        cursor += cnt;
    }

    /* Warmup */
    PpuVmxSaxpy((const float *)src, (float *)dst_ppu, COST_W3_FLOATS);
    bool ok = SpuDispatch(SPU_THREADS, SPU_COST_CMD_STREAM_2M, nullptr, nullptr);

    double spu2m_wall[COST_RUNS] = { 0 };
    double spu2m_dec[COST_RUNS] = { 0 };
    double ppu2m_ns[COST_RUNS] = { 0 };
    for (uint32_t r = 0u; r < COST_RUNS && ok; ++r) {
        memset(dst_spu, 0, COST_W3_BYTES);
        uint64_t wt = 0u;
        uint32_t dt = 0u;
        if (!SpuDispatch(SPU_THREADS, SPU_COST_CMD_STREAM_2M, &wt, &dt)) {
            ok = false;
            break;
        }
        spu2m_wall[r] = TicksToNs((double)wt);
        spu2m_dec[r] = TicksToNs((double)dt);

        memset(dst_ppu, 0, COST_W3_BYTES);
        __asm__ volatile("sync" ::: "memory");
        const uint64_t t0 = NowTicks();
        PpuVmxSaxpy((const float *)src, (float *)dst_ppu, COST_W3_FLOATS);
        const uint64_t t1 = NowTicks();
        ppu2m_ns[r] = TicksToNs((double)(t1 - t0));
    }

    const double med_spu_wall = Median5(spu2m_wall);
    const double med_spu_dec = Median5(spu2m_dec);
    const double med_ppu = Median5(ppu2m_ns);
    const uint32_t hash = Fnv1aU32(dst_spu, COST_W3_FLOATS);
    const bool parity = ok && CompareU32(dst_spu, dst_ppu, COST_W3_FLOATS) &&
                        hash == COST_W3_EXPECT_FNV;
    const double spu_mbps =
        med_spu_wall > 0.0 ? (2.0 * (double)COST_W3_BYTES) / (med_spu_wall * 1e-3) : 0.0;
    const double ppu_mbps = med_ppu > 0.0 ? (2.0 * (double)COST_W3_BYTES) / (med_ppu * 1e-3) : 0.0;

    RecordMetric("spu", "spu_6spe_stream_2m_wall", "ns", COST_W3_BYTES, spu2m_wall, med_spu_wall,
                 spu_mbps, true, hash, parity);
    RecordMetric("spu", "spu_6spe_stream_2m_dec", "ns", COST_W3_BYTES, spu2m_dec, med_spu_dec, 0.0,
                 true, hash, parity);
    RecordMetric("ppu", "ppu_vmx_stream_2m", "ns", COST_W3_BYTES, ppu2m_ns, med_ppu, ppu_mbps, true,
                 hash, parity);

    if (parity) {
        AddProp("cell-spu", ":xdr-effective-mbps", RoundPosU64(spu_mbps));
        AddProp("cell-ppu", ":xdr-stream-mbps", RoundPosU64(ppu_mbps));
        AddRate("(:spu :stream :xdr)", CostMbpsToFsPerByte(spu_mbps));
        AddRate("(:ppu :stream :xdr)", CostMbpsToFsPerByte(ppu_mbps));
    }
    char detail[256];
    snprintf(detail, sizeof(detail),
             "6xSPE 2 MiB=%.2f us (%.0f MB/s) vs PPU VMX=%.2f us (%.0f MB/s), fnv1a 0x%08x",
             med_spu_wall / 1000.0, spu_mbps, med_ppu / 1000.0, ppu_mbps, (unsigned)hash);
    ReportCaseTimeFrom(SUITE, NAME, CHECK_EXACT, REPORT_FROM_SPEC, parity, detail,
                       NsToUs(med_spu_wall));
}

static bool WaitRsxLabel(const volatile u32 *label_ptr, u32 expected) {
    const uint64_t deadline = NowTicks() + g_cellcost.timeout_ticks;
    while (*label_ptr != expected) {
        if (NowTicks() > deadline) {
            return false;
        }
    }
    return true;
}

/// The words that one case here writes at most: a row of points, two attributes of five words each,
/// and the state before it.
constexpr uint32_t RSX_CASE_WORDS = 240u * 2u * 5u + 600u;

/// Room for a case's words, so that no function of librsx has to ask for it: rsxContextCallback does
/// not say that the callback writes memory, and all but five of those functions, built with it, go on
/// at the old place. What they write there is over the jump to the buffer's next segment, and the RSX
/// runs past the segment's end [the disassembly of ps3dev's librsx.a, nightly of 2026-11-16].
static void RsxMakeRoom(gcmContextData *ctx) {
    if (ctx->end - ctx->current >= (ptrdiff_t)RSX_CASE_WORDS) {
        return;
    }
    /* the callback is a pointer to two words, its code and its table of contents. The frame of 512
     * bytes stands clear of what this function may keep below its own */
    const void *const entry = (const void *)ctx->callback;
    register uint64_t first __asm__("r3") = (uint64_t)(uintptr_t)ctx;
    register uint64_t second __asm__("r4") = RSX_CASE_WORDS;
    __asm__ volatile("stdu 1,-512(1)\n\t"
                     "mr 31,2\n\t"
                     "lwz 0,0(%2)\n\t"
                     "lwz 2,4(%2)\n\t"
                     "mtctr 0\n\t"
                     "bctrl\n\t"
                     "mr 2,31\n\t"
                     "addi 1,1,512"
                     : "+r"(first), "+r"(second)
                     : "b"(entry)
                     : "r0", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "r31", "lr", "ctr",
                       "xer", "cr0", "cr1", "cr5", "cr6", "cr7", "fr0", "fr1", "fr2", "fr3", "fr4",
                       "fr5", "fr6", "fr7", "fr8", "fr9", "fr10", "fr11", "fr12", "fr13",
                       "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7", "v8", "v9", "v10", "v11",
                       "v12", "v13", "v14", "v15", "v16", "v17", "v18", "v19", "memory");
}

static void ProbeRsxCopyAndGddr3Readback(void) {
    static const char *const NAME =
        "RSX NV0039 64 KiB local copy and clear vs PPU uncached GDDR3 readback";
    if (!BeginCase(NAME, false)) {
        return;
    }
    gcmContextData *const ctx = Ps3ScreenRsxContext();
    if (ctx == nullptr) {
        ReportSkip(SUITE, NAME, REPORT_REASON_UNAVAILABLE,
                   Ps3ScreenWhy()[0] != '\0' ? Ps3ScreenWhy()
                                             : "RSX context could not be initialised");
        return;
    }

    uint32_t *const rt0 = (uint32_t *)rsxMemalign(64u, 262144u);
    uint32_t *const rt_z = (uint32_t *)rsxMemalign(64u, 262144u);
    uint32_t *const rt_src = (uint32_t *)rsxMemalign(64u, SPU_COST_TILE_BYTES);
    uint32_t *const rt_dst = (uint32_t *)rsxMemalign(64u, SPU_COST_TILE_BYTES);
    uint32_t *const rt_wr = (uint32_t *)rsxMemalign(64u, SPU_COST_TILE_BYTES);
    uint32_t *const xdr_tmp = (uint32_t *)(g_cellcost.arena + ARENA_XDR_TMP);

    u32 off_rt0 = 0u;
    u32 off_rtz = 0u;
    u32 off_src = 0u;
    u32 off_dst = 0u;
    const bool alloc_ok = rt0 != nullptr && rt_z != nullptr && rt_src != nullptr &&
                          rt_dst != nullptr && rt_wr != nullptr &&
                          rsxAddressToOffset(rt0, &off_rt0) == 0 &&
                          rsxAddressToOffset(rt_z, &off_rtz) == 0 &&
                          rsxAddressToOffset(rt_src, &off_src) == 0 &&
                          rsxAddressToOffset(rt_dst, &off_dst) == 0;
    if (!alloc_ok) {
        if (rt_wr != nullptr) {
            rsxFree(rt_wr);
        }
        if (rt_dst != nullptr) {
            rsxFree(rt_dst);
        }
        if (rt_src != nullptr) {
            rsxFree(rt_src);
        }
        if (rt_z != nullptr) {
            rsxFree(rt_z);
        }
        if (rt0 != nullptr) {
            rsxFree(rt0);
        }
        ReportSkip(SUITE, NAME, REPORT_REASON_UNAVAILABLE,
                   "RSX VRAM buffers could not be allocated");
        return;
    }

    /* Write VRAM through volatile pointers so -O2 never lowers loops to memset/dcbz on uncached GDDR3. */
    volatile uint32_t *const vram_src_w = (volatile uint32_t *)rt_src;
    volatile uint32_t *const vram_dst_w = (volatile uint32_t *)rt_dst;
    volatile uint32_t *const vram_wr_w = (volatile uint32_t *)rt_wr;
    for (uint32_t i = 0u; i < COST_W2_FLOATS; ++i) {
        vram_src_w[i] = 0xAA000000u + i;
        vram_dst_w[i] = 0u;
        vram_wr_w[i] = 0u;
    }
    __asm__ volatile("sync" ::: "memory");

    gcmSurface surf = { 0 };
    surf.colorFormat = GCM_SURFACE_A8R8G8B8;
    surf.colorTarget = GCM_SURFACE_TARGET_0;
    for (uint32_t m = 0u; m < 4u; ++m) {
        surf.colorLocation[m] = GCM_LOCATION_RSX;
        surf.colorOffset[m] = off_rt0;
        surf.colorPitch[m] = 64u;
    }
    surf.colorPitch[0] = 256u * 4u;
    surf.depthFormat = GCM_SURFACE_ZETA_Z24S8;
    surf.depthLocation = GCM_LOCATION_RSX;
    surf.depthOffset = off_rtz;
    surf.depthPitch = 256u * 4u;
    surf.type = GCM_SURFACE_TYPE_LINEAR;
    surf.antiAlias = GCM_SURFACE_CENTER_1;
    surf.width = 256u;
    surf.height = 256u;

    volatile u32 *const label_ptr = gcmGetLabelAddress(COST_RSX_LABEL_IDX);
    *label_ptr = 0u;
    __asm__ volatile("sync" ::: "memory");

    /* Warmup: RSX clear + NV0039 64 KiB local-to-local copy + backend semaphore */
    RsxMakeRoom(ctx);
    rsxSetSurface(ctx, &surf);
    rsxSetScissor(ctx, 0u, 0u, 256u, 256u);
    rsxSetColorMask(ctx,
                    GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
    rsxSetColorMaskMrt(ctx, 0u);
    rsxSetClearColor(ctx, 0xFF224466u);
    rsxClearSurface(ctx, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A);
    rsxSetTransferDataMode(ctx, GCM_TRANSFER_LOCAL_TO_LOCAL);
    rsxSetTransferDataFormat(ctx, 4096, 4096, 4096u, 16u, 1u, 1u);
    rsxSetTransferDataOffset(ctx, off_dst, off_src);
    const u32 warm_val = ++g_cellcost.rsx_label_val;
    rsxSetWriteBackendLabel(ctx, COST_RSX_LABEL_IDX, warm_val);
    rsxFlushBuffer(ctx);
    bool rsx_ok = WaitRsxLabel(label_ptr, warm_val);

    double copy_ns[COST_RUNS] = { 0 };
    double clear_copy_ns[COST_RUNS] = { 0 };
    double rb_ns[COST_RUNS] = { 0 };
    double wr_ns[COST_RUNS] = { 0 };

    for (uint32_t r = 0u; r < COST_RUNS && rsx_ok; ++r) {
        /* 1. NV0039 64 KiB local-to-local copy + backend label */
        RsxMakeRoom(ctx);
        const u32 v1 = ++g_cellcost.rsx_label_val;
        const uint64_t c0 = NowTicks();
        rsxSetTransferDataMode(ctx, GCM_TRANSFER_LOCAL_TO_LOCAL);
        rsxSetTransferDataFormat(ctx, 4096, 4096, 4096u, 16u, 1u, 1u);
        rsxSetTransferDataOffset(ctx, off_dst, off_src);
        rsxSetWriteBackendLabel(ctx, COST_RSX_LABEL_IDX, v1);
        rsxFlushBuffer(ctx);
        rsx_ok = WaitRsxLabel(label_ptr, v1);
        const uint64_t c1 = NowTicks();
        if (!rsx_ok) {
            break;
        }
        copy_ns[r] = TicksToNs((double)(c1 - c0));

        /* 2. RSX 256x256 clear + NV0039 64 KiB local-to-local copy + backend label */
        const u32 v2 = ++g_cellcost.rsx_label_val;
        const uint64_t f0 = NowTicks();
        rsxSetSurface(ctx, &surf);
        rsxSetClearColor(ctx, 0xFF224466u);
        rsxClearSurface(ctx, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A);
        rsxSetTransferDataMode(ctx, GCM_TRANSFER_LOCAL_TO_LOCAL);
        rsxSetTransferDataFormat(ctx, 4096, 4096, 4096u, 16u, 1u, 1u);
        rsxSetTransferDataOffset(ctx, off_dst, off_src);
        rsxSetWriteBackendLabel(ctx, COST_RSX_LABEL_IDX, v2);
        rsxFlushBuffer(ctx);
        rsx_ok = WaitRsxLabel(label_ptr, v2);
        const uint64_t f1 = NowTicks();
        if (!rsx_ok) {
            break;
        }
        clear_copy_ns[r] = TicksToNs((double)(f1 - f0));

        /* 3. Direct uncached PPU 64 KiB GDDR3 readback + 64 KiB GDDR3 writeback (no memcpy/dcbz!) */
        const volatile uint32_t *const vram_src = (const volatile uint32_t *)rt_src;
        volatile uint32_t *const vram_wr = (volatile uint32_t *)rt_wr;
        const uint64_t rb0 = NowTicks();
        for (uint32_t i = 0u; i < COST_W2_FLOATS; ++i) {
            xdr_tmp[i] = vram_src[i];
        }
        const uint64_t rb1 = NowTicks();
        for (uint32_t i = 0u; i < COST_W2_FLOATS; ++i) {
            vram_wr[i] = xdr_tmp[i];
        }
        __asm__ volatile("sync" ::: "memory");
        const uint64_t wr1 = NowTicks();
        rb_ns[r] = TicksToNs((double)(rb1 - rb0));
        wr_ns[r] = TicksToNs((double)(wr1 - rb1));
    }

    /* Verify bit-exact NV0039 copy and PPU GDDR3 readback against expected pattern */
    bool parity = rsx_ok;
    const volatile uint32_t *const dst_v = (const volatile uint32_t *)rt_dst;
    uint32_t copy_hash = 0u;
    if (rsx_ok) {
        for (uint32_t i = 0u; i < COST_W2_FLOATS; ++i) {
            const uint32_t expect = 0xAA000000u + i;
            if (xdr_tmp[i] != expect) {
                parity = false;
                break;
            }
        }
        /* Sample first, middle, and last words directly from NV0039 destination in GDDR3 */
        if (dst_v[0] != 0xAA000000u || dst_v[COST_W2_FLOATS / 2u] != (0xAA000000u + COST_W2_FLOATS / 2u) ||
            dst_v[COST_W2_FLOATS - 1u] != (0xAA000000u + COST_W2_FLOATS - 1u)) {
            parity = false;
        }
        copy_hash = Fnv1aU32(xdr_tmp, COST_W2_FLOATS);
    }

    rsxFree(rt_wr);
    rsxFree(rt_dst);
    rsxFree(rt_src);
    rsxFree(rt_z);
    rsxFree(rt0);

    const double med_copy = Median5(copy_ns);
    const double med_clear_copy = Median5(clear_copy_ns);
    const double med_rb = Median5(rb_ns);
    const double med_wr = Median5(wr_ns);
    const double copy_mbps =
        med_copy > 0.0 ? (double)SPU_COST_TILE_BYTES / (med_copy * 1e-3) : 0.0;
    const double rb_mbps = med_rb > 0.0 ? (double)SPU_COST_TILE_BYTES / (med_rb * 1e-3) : 0.0;
    const double wr_mbps = med_wr > 0.0 ? (double)SPU_COST_TILE_BYTES / (med_wr * 1e-3) : 0.0;

    g_cellcost.profile.gpu_ok = parity;
    RecordMetric("rsx", "rsx_nv0039_copy_64k", "ns", SPU_COST_TILE_BYTES, copy_ns, med_copy,
                 copy_mbps, true, copy_hash, parity);
    RecordMetric("rsx", "rsx_clear_nv0039_64k", "ns", SPU_COST_TILE_BYTES, clear_copy_ns,
                 med_clear_copy, 0.0, true, copy_hash, parity);
    RecordMetric("ppu", "ppu_gddr3_readback_64k", "ns", SPU_COST_TILE_BYTES, rb_ns, med_rb,
                 rb_mbps, true, copy_hash, parity);
    RecordMetric("ppu", "ppu_gddr3_write_64k", "ns", SPU_COST_TILE_BYTES, wr_ns, med_wr, wr_mbps,
                 false, 0u, parity);

    if (parity) {
        AddProp("cell-ppu", ":gddr3-read-mbps", RoundPosU64(rb_mbps));
        AddProp("cell-ppu", ":gddr3-write-mbps", RoundPosU64(wr_mbps));
        AddProp("rsx-nv47", ":ppu-gddr3-read-mbps", RoundPosU64(rb_mbps));
        AddProp("rsx-nv47", ":ppu-gddr3-write-mbps", RoundPosU64(wr_mbps));
        AddProp("rsx-nv47", ":dma-setup-ns", RoundPosU64(med_copy));
        AddProp("rsx-nv47", ":fifo-submit-ns", RoundPosU64(med_copy));
        AddRate("(:ppu :read :gddr3)", CostMbpsToFsPerByte(rb_mbps));
        AddRate("(:ppu :write :gddr3)", CostMbpsToFsPerByte(wr_mbps));
        AddRate("(:rsx :copy :gddr3)", CostMbpsToFsPerByte(copy_mbps));
    }
    char detail[256];
    snprintf(detail, sizeof(detail),
             "NV0039 64K=%.2f us (%.0f MB/s), clear+copy=%.2f us; PPU GDDR3 rb=%.2f us (%.2f MB/s), "
             "wr=%.2f us (%.0f MB/s)%s",
             med_copy / 1000.0, copy_mbps, med_clear_copy / 1000.0, med_rb / 1000.0, rb_mbps,
             med_wr / 1000.0, wr_mbps, rsx_ok ? "" : "; RSX label wait timed out");
    ReportCaseTimeFrom(SUITE, NAME, CHECK_EXACT, REPORT_FROM_SPEC, parity, detail,
                       NsToUs(med_copy));
}

/* ---- fragment programs by their length ----
 *
 * How many instructions a fragment program may have, and what each costs. R0 starts as the pixel's
 * place (WPOS: x and y at the pixel's middle, w one) and every further instruction adds the place
 * once more, so a pixel holds as many times its place as instructions ran, and its fourth number is
 * that count: a chip that stops early says where. Each sum is a whole number of halves below 2^20,
 * exact in a float. A program with texture reads spends two instructions on each, the read and the
 * sum of what it gave, a texel of ones and noughts.
 *
 * The instruction's fields are [Mesa 24.0.0] src/gallium/drivers/nouveau/nv30/nvfx_shader.h's
 * (NVFX_FP_OP_*, NVFX_FP_REG_*), and that driver gives a fragment program 4096 instructions
 * (nv30_screen.c, PIPE_SHADER_CAP_MAX_INSTRUCTIONS): no length here is above it. */
constexpr uint32_t LONG_WIDTH = 240u;
constexpr uint32_t LONG_HEIGHT = 160u;
constexpr uint32_t LONG_TEXTURE_WIDTH = 256u;
constexpr uint32_t LONG_SLOTS_MAX = 4000u;
constexpr uint32_t LONG_TARGET_BYTES = LONG_WIDTH * LONG_HEIGHT * 16u;
constexpr uint32_t LONG_TEXTURE_BYTES = LONG_TEXTURE_WIDTH * LONG_HEIGHT * 4u;

/// The one vertex instruction, the last too: the position handed on (MOV o[HPOS], v[0]).
static const uint32_t LONG_VERTEX_UCODE[4] = { 0x401F9C6Cu, 0x0040000Du, 0x8106C083u, 0x6041FF81u };

typedef struct {
    uint32_t slots;
    uint32_t reads;
    uint32_t location;
    const char *metric;
    const char *name;
} LongProgram;

static const LongProgram LONG_PROGRAMS[] = {
    { 1u, 0u, GCM_LOCATION_RSX, "rsx_fp_1", "RSX fragment program of 1 instruction" },
    { 680u, 0u, GCM_LOCATION_RSX, "rsx_fp_680", "RSX fragment program of 680 instructions" },
    { 680u, 17u, GCM_LOCATION_RSX, "rsx_fp_680_tex17_local",
      "RSX fragment program of 680 instructions, 17 of them reads of its own memory" },
    { 680u, 17u, GCM_LOCATION_CELL, "rsx_fp_680_tex17_main",
      "RSX fragment program of 680 instructions, 17 of them reads of main memory" },
    { 1100u, 0u, GCM_LOCATION_RSX, "rsx_fp_1100", "RSX fragment program of 1100 instructions" },
    { 2100u, 0u, GCM_LOCATION_RSX, "rsx_fp_2100", "RSX fragment program of 2100 instructions" },
    { 4000u, 0u, GCM_LOCATION_RSX, "rsx_fp_4000", "RSX fragment program of 4000 instructions" },
};

typedef struct {
    float *target;
    float *drawn; /* the target as the RSX copied it to main memory */
    uint32_t *depth;
    uint32_t *program;
    uint32_t *texture[2]; /* by GCM_LOCATION_* */
    u32 target_offset;
    u32 drawn_offset;
    u32 depth_offset;
    u32 program_offset;
    u32 texture_offset[2];
} LongMemory;

/// Texel @p x, @p y: each byte all ones or nought, by one bit of a small mix of the two.
static uint32_t LongTexel(uint32_t x, uint32_t y) {
    const uint32_t mix = x * 7u + y * 13u + (x >> 3u) * y;
    return ((mix & 1u) != 0u ? 0xFF000000u : 0u) | ((mix & 2u) != 0u ? 0x00FF0000u : 0u) |
           ((mix & 4u) != 0u ? 0x0000FF00u : 0u) | ((mix & 8u) != 0u ? 0x000000FFu : 0u);
}

/// One instruction into the program at @p slot: the RSX reads each word with its halves the other
/// way round.
static void LongPut(volatile uint32_t *program, uint32_t slot, const uint32_t words[4]) {
    for (uint32_t i = 0u; i < 4u; ++i) {
        program[slot * 4u + i] = (words[i] << 16u) | (words[i] >> 16u);
    }
}

static void LongWriteProgram(volatile uint32_t *program, const LongProgram *p) {
    constexpr uint32_t END = 1u;
    constexpr uint32_t TO_R1 = 1u << 1u;
    constexpr uint32_t ALL = 15u << 9u;      /* writes x, y, z and w */
    constexpr uint32_t MOV = 0x01u << 24u;
    constexpr uint32_t ADD = 0x03u << 24u;
    constexpr uint32_t TEX = 0x17u << 24u;   /* of unit 0 */
    constexpr uint32_t ALWAYS = (7u << 18u) | (0xE4u << 21u);
    constexpr uint32_t R0 = 0xE4u << 9u;     /* a source: x, y, z, w of a register */
    constexpr uint32_t R1 = R0 | (1u << 2u);
    constexpr uint32_t PLACE = R0 | 1u;      /* of the input the instruction names: 0, WPOS */
    static const uint32_t FIRST[4] = { MOV | ALL, ALWAYS | PLACE, R0, R0 };
    static const uint32_t PLACE_MORE[4] = { ADD | ALL, ALWAYS | R0, PLACE, R0 };
    static const uint32_t READ[4] = { TEX | ALL | TO_R1, ALWAYS | PLACE, R0, R0 };
    static const uint32_t READ_MORE[4] = { ADD | ALL, ALWAYS | R0, R1, R0 };
    const uint32_t each = p->reads != 0u ? p->slots / p->reads : 0u;
    for (uint32_t i = 0u; i < p->slots; ++i) {
        const uint32_t in_turn = each != 0u && i / each < p->reads ? i % each : 0u;
        const uint32_t *const from = i == 0u          ? FIRST
                                     : in_turn == 1u ? READ
                                     : in_turn == 2u ? READ_MORE
                                                     : PLACE_MORE;
        uint32_t words[4] = { from[0], from[1], from[2], from[3] };
        if (i + 1u == p->slots) {
            words[0] |= END;
        }
        LongPut(program, i, words);
    }
    __asm__ volatile("sync" ::: "memory");
}

/// The state of every draw here: a target of four floats, one triangle over all of it.
static void LongState(gcmContextData *ctx, const LongMemory *m) {
    RsxMakeRoom(ctx);
    gcmSurface surf = { 0 };
    surf.colorFormat = GCM_SURFACE_F_W32Z32Y32X32;
    surf.colorTarget = GCM_SURFACE_TARGET_0;
    for (uint32_t i = 0u; i < 4u; ++i) {
        surf.colorLocation[i] = GCM_LOCATION_RSX;
        surf.colorOffset[i] = m->target_offset;
        surf.colorPitch[i] = 64u;
    }
    surf.colorPitch[0] = LONG_WIDTH * 16u;
    surf.depthFormat = GCM_SURFACE_ZETA_Z24S8;
    surf.depthLocation = GCM_LOCATION_RSX;
    surf.depthOffset = m->depth_offset;
    surf.depthPitch = LONG_WIDTH * 4u;
    surf.type = GCM_SURFACE_TYPE_LINEAR;
    surf.antiAlias = GCM_SURFACE_CENTER_1;
    surf.width = LONG_WIDTH;
    surf.height = LONG_HEIGHT;
    rsxSetSurface(ctx, &surf);

    const float scale[4] = { LONG_WIDTH * 0.5f, LONG_HEIGHT * -0.5f, 0.5f, 0.0f };
    const float offset[4] = { LONG_WIDTH * 0.5f, LONG_HEIGHT * 0.5f, 0.5f, 0.0f };
    rsxSetViewport(ctx, 0u, 0u, LONG_WIDTH, LONG_HEIGHT, 0.0f, 1.0f, scale, offset);
    for (uint8_t i = 0u; i < 8u; ++i) {
        rsxSetViewportClip(ctx, i, LONG_WIDTH, LONG_HEIGHT);
    }
    rsxSetScissor(ctx, 0u, 0u, LONG_WIDTH, LONG_HEIGHT);
    rsxSetColorMask(ctx,
                    GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
    rsxSetColorMaskMrt(ctx, 0u);
    rsxSetDepthTestEnable(ctx, GCM_FALSE);
    rsxSetDepthWriteEnable(ctx, GCM_FALSE);
    rsxSetBlendEnable(ctx, GCM_FALSE);
    rsxSetAlphaTestEnable(ctx, GCM_FALSE);
    rsxSetLogicOpEnable(ctx, GCM_FALSE);
    rsxSetCullFaceEnable(ctx, GCM_FALSE);
    rsxSetDitherEnable(ctx, GCM_FALSE);
    rsxSetUserClipPlaneControl(ctx, 0u, 0u, 0u, 0u, 0u, 0u);
    rsxSetZMinMaxControl(ctx, 0u, 1u, 0u);

    const rsxVertexProgram vertex = { .num_regs = 1u, .num_attr = 1u, .num_insn = 1u, .input_mask = 1u };
    rsxLoadVertexProgramBlock(ctx, &vertex, LONG_VERTEX_UCODE);
}

/// The one triangle over all of the target.
static void LongCover(gcmContextData *ctx) {
    static const float CORNERS[3][4] = {
        { -1.0f, 1.0f, 0.0f, 1.0f }, { 3.0f, 1.0f, 0.0f, 1.0f }, { -1.0f, -3.0f, 0.0f, 1.0f }
    };
    rsxDrawVertexBegin(ctx, GCM_TYPE_TRIANGLES);
    for (uint32_t i = 0u; i < 3u; ++i) {
        rsxDrawVertex4f(ctx, 0u, CORNERS[i]);
    }
    rsxDrawVertexEnd(ctx);
}

static void LongDraw(gcmContextData *ctx, const LongMemory *m, const LongProgram *p) {
    if (p->reads != 0u) {
        gcmTexture texture = { 0 };
        texture.format = GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN | GCM_TEXTURE_FORMAT_UNRM;
        texture.mipmap = 1u;
        texture.dimension = GCM_TEXTURE_DIMS_2D;
        texture.cubemap = GCM_FALSE;
        texture.remap = (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_B_SHIFT) |
                        (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_G_SHIFT) |
                        (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_R_SHIFT) |
                        (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_A_SHIFT) |
                        (GCM_TEXTURE_REMAP_COLOR_B << GCM_TEXTURE_REMAP_COLOR_B_SHIFT) |
                        (GCM_TEXTURE_REMAP_COLOR_G << GCM_TEXTURE_REMAP_COLOR_G_SHIFT) |
                        (GCM_TEXTURE_REMAP_COLOR_R << GCM_TEXTURE_REMAP_COLOR_R_SHIFT) |
                        (GCM_TEXTURE_REMAP_COLOR_A << GCM_TEXTURE_REMAP_COLOR_A_SHIFT);
        texture.width = LONG_TEXTURE_WIDTH;
        texture.height = LONG_HEIGHT;
        texture.depth = 1u;
        texture.location = (u8)p->location;
        texture.pitch = LONG_TEXTURE_WIDTH * 4u;
        texture.offset = m->texture_offset[p->location];
        rsxInvalidateTextureCache(ctx, GCM_INVALIDATE_TEXTURE);
        rsxLoadTexture(ctx, 0u, &texture);
        rsxTextureControl(ctx, 0u, GCM_TRUE, 0u, 0u, GCM_TEXTURE_MAX_ANISO_1);
        rsxTextureFilter(ctx, 0u, 0u, GCM_TEXTURE_NEAREST, GCM_TEXTURE_NEAREST,
                         GCM_TEXTURE_CONVOLUTION_QUINCUNX);
        rsxTextureWrapMode(ctx, 0u, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE,
                           GCM_TEXTURE_CLAMP_TO_EDGE, 0u, GCM_TEXTURE_ZFUNC_LESS, 0u);
    } else {
        rsxTextureControl(ctx, 0u, GCM_FALSE, 0u, 0u, GCM_TEXTURE_MAX_ANISO_1);
    }
    /* The colour is R0 whole, not its half (bit 6) */
    const rsxFragmentProgram fragment = { .num_regs = 2u, .fp_control = 1u << 6u };
    rsxLoadFragmentProgramLocation(ctx, &fragment, m->program_offset, GCM_LOCATION_RSX);
    LongCover(ctx);
}

/// How many pixels are not what @p p gives, and the first of them into @p detail. The rows may run
/// from the top or from the bottom, which the first pixel says and all the others have to follow.
static uint32_t LongJudge(const LongMemory *m, const LongProgram *p, char *detail, size_t room) {
    const volatile float *const drawn = m->drawn;
    const float times = (float)(p->slots - 2u * p->reads);
    const bool from_top = drawn[1] < times;
    uint32_t wrong = 0u;
    for (uint32_t y = 0u; y < LONG_HEIGHT; ++y) {
        const uint32_t row = from_top ? y : LONG_HEIGHT - 1u - y;
        for (uint32_t x = 0u; x < LONG_WIDTH; ++x) {
            const uint32_t texel = p->reads != 0u ? LongTexel(x, row) : 0u;
            const float reads = (float)p->reads;
            const float expect[3] = {
                times * ((float)x + 0.5f) + ((texel & 0x00FF0000u) != 0u ? reads : 0.0f),
                times * ((float)row + 0.5f) + ((texel & 0x0000FF00u) != 0u ? reads : 0.0f),
                times + ((texel & 0xFF000000u) != 0u ? reads : 0.0f),
            };
            const volatile float *const at = &drawn[(y * LONG_WIDTH + x) * 4u];
            const float had[3] = { at[0], at[1], at[3] };
            if (had[0] == expect[0] && had[1] == expect[1] && had[2] == expect[2]) {
                continue;
            }
            if (wrong++ == 0u) {
                snprintf(detail, room,
                         "pixel %u,%u is %.1f %.1f %.1f, not %.1f %.1f %.1f (the third counts "
                         "the instructions that ran)",
                         (unsigned)x, (unsigned)y, (double)had[0], (double)had[1], (double)had[2],
                         (double)expect[0], (double)expect[1], (double)expect[2]);
            }
        }
    }
    return wrong;
}

/// The target and its copy filled with what no program here gives.
static void LongFill(const LongMemory *m) {
    volatile uint32_t *const target = (volatile uint32_t *)m->target;
    volatile uint32_t *const drawn = (volatile uint32_t *)m->drawn;
    for (uint32_t i = 0u; i < LONG_TARGET_BYTES / 4u; ++i) {
        target[i] = 0xDEADBEEFu;
        drawn[i] = 0xFEEDBEEFu;
    }
    __asm__ volatile("sync" ::: "memory");
}

/// The target copied to main memory by the RSX; false when it did not come to the label behind.
static bool LongFetch(gcmContextData *ctx, const LongMemory *m) {
    rsxSetTransferDataMode(ctx, GCM_TRANSFER_LOCAL_TO_MAIN);
    rsxSetTransferDataFormat(ctx, LONG_WIDTH * 16, LONG_WIDTH * 16, LONG_WIDTH * 16u, LONG_HEIGHT,
                             1u, 1u);
    rsxSetTransferDataOffset(ctx, m->drawn_offset, m->target_offset);
    const u32 value = ++g_cellcost.rsx_label_val;
    rsxSetWriteBackendLabel(ctx, COST_RSX_LABEL_IDX, value);
    rsxFlushBuffer(ctx);
    return WaitRsxLabel(gcmGetLabelAddress(COST_RSX_LABEL_IDX), value);
}

/// One program: drawn COST_RUNS times over a target filled anew, then copied to main memory by the
/// RSX, outside the time, and judged there. False when the RSX did not come to a label, after which
/// nothing more is given to it.
static bool ProbeRsxProgram(gcmContextData *ctx, const LongMemory *m, const LongProgram *p) {
    if (!BeginCase(p->name, false)) {
        return true;
    }
    LongWriteProgram(m->program, p);
    LongFill(m);
    volatile u32 *const label = gcmGetLabelAddress(COST_RSX_LABEL_IDX);
    double ns[COST_RUNS] = { 0 };
    bool came = true;
    for (uint32_t r = 0u; r < COST_RUNS && came; ++r) {
        LongState(ctx, m);
        LongDraw(ctx, m, p);
        const u32 value = ++g_cellcost.rsx_label_val;
        rsxSetWriteBackendLabel(ctx, COST_RSX_LABEL_IDX, value);
        const uint64_t before = NowTicks();
        rsxFlushBuffer(ctx);
        came = WaitRsxLabel(label, value);
        ns[r] = TicksToNs((double)(NowTicks() - before));
    }
    came = came && LongFetch(ctx, m);
    char why[200] = "the RSX did not come to the label behind the draw";
    const uint32_t wrong = came ? LongJudge(m, p, why, sizeof(why)) : LONG_WIDTH * LONG_HEIGHT;
    const double median = Median5(ns);
    RecordMetric("rsx", p->metric, "ns", p->slots * 16u, ns, median, 0.0, false, 0u, wrong == 0u);
    ReportNote("cellcost: %s, %u x %u pixels: %s, %u pixels differ, %.1f us", p->name,
               (unsigned)LONG_WIDTH, (unsigned)LONG_HEIGHT, wrong == 0u ? "equal" : "NOT equal",
               (unsigned)wrong, median / 1000.0);
    char detail[320];
    snprintf(detail, sizeof(detail), "%u of %u pixels differ, %.1f us: %s", (unsigned)wrong,
             (unsigned)(LONG_WIDTH * LONG_HEIGHT), median / 1000.0, why);
    ReportCaseTimeFrom(SUITE, p->name, CHECK_EXACT, REPORT_FROM_SPEC, wrong == 0u, detail,
                       NsToUs(median));
    return came;
}

/* ---- a texture's byte in a fragment program ----
 *
 * What a program reads of byte n of an A8R8G8B8 texture, and whether a comparison at half
 * precision rounds what it compares: a program that keeps a small number in a texel's byte and
 * looks for it with SEQ at half precision finds it only if both sides are rounded alike. Red,
 * green and blue hold the pixel's x, alpha 255 less it, so each byte is there and no row differs
 * from another. No public source has the chip's answers, so they are written down and only their
 * steadiness is judged: every row and every channel says the same of the same byte. */
constexpr uint32_t BYTE_SLOTS = 4u;

typedef enum { BYTE_BITS, BYTE_CONSTANTS, BYTE_ITSELF } ByteAnswer;

typedef struct {
    const char *name;
    ByteAnswer answer;
    uint32_t slots;
    uint32_t words[BYTE_SLOTS][4];
} ByteProgram;

/// The bits of the float nearest to @p n / 255; of that rounded to a half's ten bits, to the
/// nearest; and cut off to them. From 1/255 on every one is a normal half.
static uint32_t ByteFull(uint32_t n) {
    const union { float f; uint32_t u; } value = { .f = (float)n / 255.0f };
    return value.u;
}

static uint32_t ByteHalf(uint32_t n) {
    const uint32_t full = ByteFull(n);
    return (full + 0x0FFFu + ((full >> 13u) & 1u)) & ~0x1FFFu;
}

static uint32_t ByteCut(uint32_t n) {
    return ByteFull(n) & ~0x1FFFu;
}

/// What the RSX gave for byte @p n: red's, and alpha's where red's x ends.
static uint32_t ByteAt(const LongMemory *m, uint32_t n) {
    const volatile uint32_t *const drawn = (const volatile uint32_t *)m->drawn;
    return n < LONG_WIDTH ? drawn[n * 4u] : drawn[(255u - n) * 4u + 3u];
}

/// How many of the picture's numbers are not what their byte has elsewhere. @p alike says that the
/// four channels ask the same.
static uint32_t ByteUnsteady(const LongMemory *m, bool alike) {
    const volatile uint32_t *const drawn = (const volatile uint32_t *)m->drawn;
    uint32_t wrong = 0u;
    for (uint32_t i = 0u; i < LONG_WIDTH * LONG_HEIGHT * 4u; ++i) {
        const uint32_t x = i / 4u % LONG_WIDTH;
        const uint32_t n = i % 4u == 3u ? 255u - x : x;
        const uint32_t want = alike ? ByteAt(m, n) : drawn[i % (LONG_WIDTH * 4u)];
        wrong += drawn[i] != want ? 1u : 0u;
    }
    return wrong;
}

/// The answer in words; a note for every 16 bytes when some are none of the three.
static void ByteSay(const LongMemory *m, const ByteProgram *p, char *said, size_t room) {
    const volatile uint32_t *const drawn = (const volatile uint32_t *)m->drawn;
    size_t used = 0u;
    said[0] = '\0';
    if (p->answer == BYTE_CONSTANTS) {
        for (uint32_t c = 0u; c < 4u; ++c) {
            used += (size_t)snprintf(said + used, room - used, "%s%u/255 is equal to",
                                     c == 0u ? "" : "; ", c == 3u ? 253u : c + 1u);
            for (uint32_t x = 0u; x < LONG_WIDTH && used + 16u < room; ++x) {
                if (drawn[x * 4u + c] != 0u) {
                    used += (size_t)snprintf(said + used, room - used, " %u",
                                             (unsigned)(c == 3u ? 255u - x : x));
                }
            }
        }
        return;
    }
    uint32_t full = 0u;
    uint32_t half = 0u;
    uint32_t cut = 0u;
    uint32_t none = 0u;
    uint32_t one = 0u;
    for (uint32_t n = 0u; n < 256u; ++n) {
        const uint32_t had = ByteAt(m, n);
        full += had == ByteFull(n) ? 1u : 0u;
        half += had == ByteHalf(n) ? 1u : 0u;
        cut += had == ByteCut(n) ? 1u : 0u;
        none += had != ByteFull(n) && had != ByteHalf(n) && had != ByteCut(n) ? 1u : 0u;
        one += had == 0x3F800000u ? 1u : 0u;
    }
    if (p->answer == BYTE_ITSELF) {
        snprintf(said, room, "%u of 256 bytes are equal to their half", (unsigned)one);
        return;
    }
    snprintf(said, room,
             "1, 2, 3 are %08x %08x %08x; of 256 bytes %u are the nearest float, %u the nearest "
             "half, %u the half below, %u none of these",
             (unsigned)ByteAt(m, 1u), (unsigned)ByteAt(m, 2u), (unsigned)ByteAt(m, 3u),
             (unsigned)full, (unsigned)half, (unsigned)cut, (unsigned)none);
    for (uint32_t n = 0u; none != 0u && n < 256u; n += 16u) {
        char row[160];
        for (uint32_t i = 0u; i < 16u; ++i) {
            snprintf(row + i * 9u, sizeof(row) - i * 9u, " %08x", (unsigned)ByteAt(m, n + i));
        }
        ReportNote("cellcost: %s: from %u on%s", p->name, (unsigned)n, row);
    }
}

/// The programs on a texture of their own, before any long one; false as ProbeRsxProgram.
static bool ProbeRsxBytes(gcmContextData *ctx, const LongMemory *shared, bool ready) {
    constexpr uint32_t END = 1u;
    constexpr uint32_t TO_R1 = 1u << 1u;
    constexpr uint32_t TO_H0 = 1u << 7u;     /* R0's first two numbers hold it */
    constexpr uint32_t ALL = 15u << 9u;
    constexpr uint32_t AT_HALF = 1u << 22u;  /* the instruction's precision */
    constexpr uint32_t MOV = 0x01u << 24u;
    constexpr uint32_t SEQ = 0x0Fu << 24u;
    constexpr uint32_t TEX = 0x17u << 24u;
    constexpr uint32_t ALWAYS = (7u << 18u) | (0xE4u << 21u);
    constexpr uint32_t R0 = 0xE4u << 9u;
    constexpr uint32_t R1 = R0 | (1u << 2u);
    constexpr uint32_t H0 = R0 | (1u << 8u);
    constexpr uint32_t PLACE = R0 | 1u;
    constexpr uint32_t NEXT = R0 | 2u;       /* the four floats behind the instruction */
    const uint32_t halves[4] = { ByteHalf(1u), ByteHalf(2u), ByteHalf(3u), ByteHalf(253u) };
#define BYTE_READ { TEX | ALL | TO_R1, ALWAYS | PLACE, R0, R0 }
#define BYTE_HALVES { halves[0], halves[1], halves[2], halves[3] }
    const ByteProgram programs[] = {
        { "RSX texture byte read whole", BYTE_BITS, 1u,
          { { TEX | ALL | END, ALWAYS | PLACE, R0, R0 } } },
        { "RSX texture byte read as a half", BYTE_BITS, 2u,
          { { TEX | ALL | TO_H0 | AT_HALF, ALWAYS | PLACE, R0, R0 },
            { MOV | ALL | END, ALWAYS | H0, R0, R0 } } },
        { "RSX texture byte read whole, moved at half precision", BYTE_BITS, 2u,
          { BYTE_READ, { MOV | ALL | AT_HALF | END, ALWAYS | R1, R0, R0 } } },
        { "RSX texture byte compared at half precision with halves", BYTE_CONSTANTS, 3u,
          { BYTE_READ, { SEQ | ALL | AT_HALF | END, ALWAYS | R1, NEXT, R0 }, BYTE_HALVES } },
        { "RSX texture byte compared at full precision with halves", BYTE_CONSTANTS, 3u,
          { BYTE_READ, { SEQ | ALL | END, ALWAYS | R1, NEXT, R0 }, BYTE_HALVES } },
        { "RSX texture byte compared at half precision with its half", BYTE_ITSELF, 3u,
          { BYTE_READ, { MOV | ALL | TO_H0 | AT_HALF, ALWAYS | R1, R0, R0 },
            { SEQ | ALL | AT_HALF | END, ALWAYS | R1, H0, R0 } } },
        { "RSX texture byte compared at full precision with its half", BYTE_ITSELF, 3u,
          { BYTE_READ, { MOV | ALL | TO_H0 | AT_HALF, ALWAYS | R1, R0, R0 },
            { SEQ | ALL | END, ALWAYS | R1, H0, R0 } } },
    };
#undef BYTE_HALVES
#undef BYTE_READ
    LongMemory own = *shared;
    const LongMemory *const m = &own;
    uint32_t *const texture_memory =
        ready ? (uint32_t *)rsxMemalign(64u, LONG_TEXTURE_BYTES) : nullptr;
    ready = texture_memory != nullptr &&
            rsxAddressToOffset(texture_memory, &own.texture_offset[GCM_LOCATION_RSX]) == 0;
    if (ready) {
        volatile uint32_t *const texture = texture_memory;
        for (uint32_t i = 0u; i < LONG_TEXTURE_BYTES / 4u; ++i) {
            const uint32_t x = i % LONG_TEXTURE_WIDTH;
            texture[i] = ((255u - x) << 24u) | (x * 0x00010101u);
        }
        __asm__ volatile("sync" ::: "memory");
    }
    bool came = true;
    for (uint32_t i = 0u; i < sizeof(programs) / sizeof(programs[0]); ++i) {
        const ByteProgram *const p = &programs[i];
        if (!BeginCase(p->name, false)) {
            continue;
        }
        if (!ready || !came) {
            ReportSkip(SUITE, p->name, REPORT_REASON_UNAVAILABLE,
                       came ? "no RSX context, or no memory of the RSX's for the draws"
                            : "the RSX did not come back from the program before this one");
            continue;
        }
        for (uint32_t slot = 0u; slot < p->slots; ++slot) {
            LongPut(m->program, slot, p->words[slot]);
        }
        LongFill(m);
        LongState(ctx, m);
        LongDraw(ctx, m, &(LongProgram){ .slots = p->slots, .reads = 1u, .location = GCM_LOCATION_RSX });
        came = LongFetch(ctx, m);
        char said[320] = "the RSX did not come to the label behind the draw";
        uint32_t wrong = LONG_WIDTH * LONG_HEIGHT * 4u;
        if (came) {
            wrong = ByteUnsteady(m, p->answer != BYTE_CONSTANTS);
            ByteSay(m, p, said, sizeof(said));
        }
        ReportNote("cellcost: %s: %s", p->name, said);
        char detail[400];
        snprintf(detail, sizeof(detail), "%u numbers not as their byte's others: %s",
                 (unsigned)wrong, said);
        ReportCaseFrom(SUITE, p->name, CHECK_EXACT, REPORT_FROM_SPEC, wrong == 0u, detail);
    }
    if (texture_memory != nullptr && came) {
        rsxFree(texture_memory);
    }
    return came;
}

/* ---- every other texture format in a fragment program ----
 *
 * The same question for the other formats and for what a texture unit does behind the read: signed
 * and biased channels, sRGB, a blend of two texels, the border, a vertex program's read. The
 * channels run through their codes along the row (a spread of them from 16 bits on). Each number
 * is held against the float nearest to what the code means, the half nearest to it and the half
 * below; the ones that are none of these are written down as they came, bit by bit. As above only
 * the steadiness is judged. */
constexpr uint32_t TEXEL_ROWS = 4u;
constexpr uint32_t TEXEL_BYTES = LONG_TEXTURE_WIDTH * 16u * TEXEL_ROWS;
constexpr uint32_t TEXEL_BORDER = 0x59030201u;

typedef enum {
    TEXEL_UNORM, TEXEL_SIGNED, TEXEL_CLAMPED, TEXEL_BIASED, TEXEL_TWICE, TEXEL_SRGB, TEXEL_FLOAT,
    TEXEL_RAW, TEXEL_BLOCK, TEXEL_EDGE
} TexelRead;

typedef enum { TEXEL_PLAIN, TEXEL_BLENDED, TEXEL_OF_VERTEX } TexelWay;

typedef struct {
    const char *name;
    TexelRead read;
    uint8_t format;   /* GCM_TEXTURE_FORMAT_* */
    uint8_t bytes;    /* of a texel; of a block of 4 x 4 */
    uint8_t bits[4];  /* red's, green's, blue's and alpha's; 0: a constant */
    uint8_t shift[4]; /* in the texel, big-endian */
    TexelWay way;
    uint8_t compare;  /* GCM_TEXTURE_ZFUNC_*, for a depth format against 0.5 */
    uint8_t order;    /* the remap's: 1 for XXXY */
} TexelCase;

/// The code of channel @p c at column @p x: an odd step visits every code of a narrow channel.
static uint32_t TexelCode(const TexelCase *p, uint32_t x, uint32_t c) {
    const uint32_t bits = p->bits[c];
    if (bits <= 8u) {
        /* neighbours far apart where two are blended */
        return (x * (p->way == TEXEL_BLENDED ? 37u : 1u) + c * 77u) & ((1u << bits) - 1u);
    }
    const uint32_t mixed = (x + c * 77u) * 0x9E3779B1u;
    if (bits == 32u) {
        return (mixed & 0x807FFFFFu) | ((112u + (x & 31u)) << 23u);
    }
    const uint32_t code = mixed >> (32u - bits);
    return p->read == TEXEL_FLOAT ? code & 0xBFFFu : code; /* no infinity, no NaN */
}

/// Column @p x's texel into @p to, its last byte the lowest.
static void TexelPut(const TexelCase *p, uint32_t x, volatile uint8_t *to) {
    for (uint32_t c = 0u; c < 4u; ++c) {
        if (p->bits[c] == 0u) {
            continue;
        }
        const uint32_t at = p->bytes * 8u - p->shift[c]; /* bits from the texel's first byte */
        uint32_t code = TexelCode(p, x, c);
        for (uint32_t b = 0u; b < p->bits[c]; ++b, code >>= 1u) {
            const uint32_t bit = at - 1u - b;
            to[bit / 8u] |= (uint8_t)((code & 1u) << (7u - bit % 8u));
        }
    }
}

/// Block @p k: two colours with the first above the second, and each row the four that they give;
/// the alphas (@p bytes 16) four bits each, or eight steps between two.
static void TexelPutBlock(const TexelCase *p, uint32_t k, volatile uint8_t *to) {
    volatile uint8_t *const colour = to + p->bytes - 8u;
    const uint32_t first = ((16u + (k & 15u)) << 11u) | ((k * 11u & 63u) << 5u) | (k * 13u & 31u);
    const uint32_t second = ((15u - (k * 5u & 15u)) << 11u) | (((k * 23u + 40u) & 63u) << 5u) |
                            ((k * 7u + 9u) & 31u);
    colour[0] = (uint8_t)first;
    colour[1] = (uint8_t)(first >> 8u);
    colour[2] = (uint8_t)second;
    colour[3] = (uint8_t)(second >> 8u);
    for (uint32_t y = 0u; y < 4u; ++y) {
        colour[4u + y] = 0xE4u;
    }
    if (p->format == GCM_TEXTURE_FORMAT_DXT23) {
        for (uint32_t i = 0u; i < 8u; ++i) {
            const uint32_t x = k * 4u + i % 2u * 2u;
            to[i] = (uint8_t)((x & 15u) | (((x + 1u) & 15u) << 4u));
        }
    } else if (p->format == GCM_TEXTURE_FORMAT_DXT45) {
        uint64_t codes = 0u;
        for (uint32_t i = 0u; i < 16u; ++i) {
            codes |= (uint64_t)((k * 4u + i % 4u) & 7u) << (i * 3u);
        }
        to[0] = (uint8_t)(128u + k * 2u);
        to[1] = (uint8_t)(127u - k);
        for (uint32_t i = 0u; i < 6u; ++i) {
            to[2u + i] = (uint8_t)(codes >> (i * 8u));
        }
    }
}

/// What channel @p c's code at column @p x means; NaN where no one reading is held against it.
static double TexelMeans(const TexelCase *p, uint32_t x, uint32_t c) {
    const uint32_t bits = p->bits[c];
    const uint32_t code = TexelCode(p, x, c);
    if (bits == 0u || p->way == TEXEL_BLENDED || p->read == TEXEL_RAW || p->read == TEXEL_BLOCK ||
        p->read == TEXEL_EDGE) {
        return NAN;
    }
    if (bits == 32u) {
        const union { uint32_t u; float f; } value = { .u = code };
        return (double)value.f;
    }
    if (p->read == TEXEL_FLOAT) {
        const uint32_t exponent = (code >> 10u) & 31u;
        const double size = exponent == 0u
                                ? ldexp((double)(code & 1023u), -24)
                                : ldexp((double)(1024u + (code & 1023u)), (int)exponent - 25);
        return (code & 0x8000u) != 0u ? -size : size;
    }
    const double most = (double)((1u << bits) - 1u);
    const double whole = (double)code / most;
    switch (p->read) {
    case TEXEL_SIGNED:
    case TEXEL_CLAMPED: {
        const double top = (double)((1u << (bits - 1u)) - 1u);
        const double value = (double)code > top ? (double)code - most - 1.0 : (double)code;
        const double low = p->read == TEXEL_CLAMPED ? 0.0 : -1.0;
        return value / top < low ? low : value / top;
    }
    case TEXEL_BIASED:
    case TEXEL_TWICE:
        return whole * 2.0 - 1.0;
    case TEXEL_SRGB:
        return c == 3u            ? whole
               : whole <= 0.04045 ? whole / 12.92
                                  : pow((whole + 0.055) / 1.055, 2.4);
    default:
        return whole;
    }
}

/// The bits of the half nearest to @p value (ties to the even one), or of the one below it in size.
static uint32_t TexelHalf(double value, bool below) {
    int exponent = 0;
    (void)frexp(value, &exponent);
    const int step = (exponent < -13 ? -13 : exponent) - 11;
    const double steps = ldexp(value, -step);
    const union { float f; uint32_t u; } half = {
        .f = (float)ldexp(below ? trunc(steps) : rint(steps), step)
    };
    return half.u;
}

/// The answer in words, a channel after the other, and the numbers that are none of the three.
static void TexelSay(const LongMemory *m, const TexelCase *p, char *said, size_t room) {
    static const char CHANNELS[4] = { 'r', 'g', 'b', 'a' };
    const volatile uint32_t *const drawn = (const volatile uint32_t *)m->drawn;
    size_t used = 0u;
    said[0] = '\0';
    for (uint32_t c = 0u; c < 4u && used < room; ++c) {
        uint32_t full = 0u;
        uint32_t half = 0u;
        uint32_t cut = 0u;
        uint32_t none = 0u;
        uint32_t halves = 0u;
        for (uint32_t x = 0u; x < LONG_WIDTH; ++x) {
            const uint32_t had = drawn[x * 4u + c];
            const double means = TexelMeans(p, x, c);
            const union { float f; uint32_t u; } value = { .f = (float)means };
            const bool known = means == means;
            const bool is_full = known && had == value.u;
            const bool is_half = known && had == TexelHalf(means, false);
            const bool is_cut = known && had == TexelHalf(means, true);
            full += is_full ? 1u : 0u;
            half += is_half ? 1u : 0u;
            cut += is_cut ? 1u : 0u;
            none += is_full || is_half || is_cut ? 0u : 1u;
            halves += (had & 0x1FFFu) == 0u ? 1u : 0u;
        }
        used += (size_t)snprintf(said + used, room - used,
                                 "%s%c %u nearest float, %u nearest half, %u half below, %u none, "
                                 "%u with a half's digits",
                                 c == 0u ? "" : "; ", CHANNELS[c], (unsigned)full, (unsigned)half,
                                 (unsigned)cut, (unsigned)none, (unsigned)halves);
        bool one = true;
        for (uint32_t x = 1u; x < LONG_WIDTH; ++x) {
            one = one && drawn[x * 4u + c] == drawn[c];
        }
        if (one) {
            ReportNote("cellcost: %s: %c is %08x everywhere", p->name, CHANNELS[c],
                       (unsigned)drawn[c]);
        }
        for (uint32_t x = 0u; none != 0u && !one && x < LONG_WIDTH; x += 16u) {
            char row[160];
            for (uint32_t i = 0u; i < 16u; ++i) {
                snprintf(row + i * 9u, sizeof(row) - i * 9u, " %08x",
                         (unsigned)drawn[(x + i) * 4u + c]);
            }
            ReportNote("cellcost: %s: %c from %u on%s", p->name, CHANNELS[c], (unsigned)x, row);
        }
    }
}

static const TexelCase TEXEL_CASES[] = {
    { "RSX texel B8", TEXEL_UNORM, GCM_TEXTURE_FORMAT_B8, 1u, { 0u, 0u, 8u, 0u }, .shift = { 0u } },
    { "RSX texel A1R5G5B5", TEXEL_UNORM, GCM_TEXTURE_FORMAT_A1R5G5B5, 2u, { 5u, 5u, 5u, 1u },
      .shift = { 10u, 5u, 0u, 15u } },
    { "RSX texel A4R4G4B4", TEXEL_UNORM, GCM_TEXTURE_FORMAT_A4R4G4B4, 2u, { 4u, 4u, 4u, 4u },
      .shift = { 8u, 4u, 0u, 12u } },
    { "RSX texel R5G6B5", TEXEL_UNORM, GCM_TEXTURE_FORMAT_R5G6B5, 2u, { 5u, 6u, 5u, 0u },
      .shift = { 11u, 5u, 0u, 0u } },
    { "RSX texel A8R8G8B8", TEXEL_UNORM, GCM_TEXTURE_FORMAT_A8R8G8B8, 4u, { 8u, 8u, 8u, 8u },
      .shift = { 16u, 8u, 0u, 24u } },
    { "RSX texel G8B8", TEXEL_UNORM, GCM_TEXTURE_FORMAT_G8B8, 2u, { 0u, 8u, 8u, 0u }, .shift = { 0u, 8u, 0u } },
    { "RSX texel R6G5B5", TEXEL_UNORM, GCM_TEXTURE_FORMAT_R6G5B5, 2u, { 6u, 5u, 5u, 0u },
      .shift = { 10u, 5u, 0u, 0u } },
    { "RSX texel R5G5B5A1", TEXEL_UNORM, GCM_TEXTURE_FORMAT_R5G6B5A1, 2u, { 5u, 5u, 5u, 1u },
      .shift = { 11u, 6u, 1u, 0u } },
    { "RSX texel D1R5G5B5", TEXEL_UNORM, GCM_TEXTURE_FORMAT_D1R5G5B5, 2u, { 5u, 5u, 5u, 0u },
      .shift = { 10u, 5u, 0u, 0u } },
    { "RSX texel D8R8G8B8", TEXEL_UNORM, GCM_TEXTURE_FORMAT_D8R8G8B8, 4u, { 8u, 8u, 8u, 0u },
      .shift = { 16u, 8u, 0u, 0u } },
    { "RSX texel X16", TEXEL_UNORM, GCM_TEXTURE_FORMAT_X16, 2u, { 0u, 16u, 0u, 0u }, .shift = { 0u } },
    { "RSX texel Y16_X16", TEXEL_UNORM, GCM_TEXTURE_FORMAT_Y16_X16, 4u, { 0u, 16u, 16u, 0u },
      .shift = { 0u, 0u, 16u, 0u } },
    { "RSX texel HILO8", TEXEL_UNORM, GCM_TEXTURE_FORMAT_COMPRESSED_HILO8, 2u, { 0u, 8u, 8u, 0u },
      .shift = { 0u, 0u, 8u, 0u } },
    { "RSX texel HILO_S8", TEXEL_SIGNED, GCM_TEXTURE_FORMAT_COMPRESSED_HILO8_S8, 2u,
      { 0u, 8u, 8u, 0u }, .shift = { 0u, 0u, 8u, 0u } },
    { "RSX texel W16_Z16_Y16_X16_FLOAT", TEXEL_FLOAT, GCM_TEXTURE_FORMAT_W16_Z16_Y16_X16_FLOAT, 8u,
      { 16u, 16u, 16u, 16u }, .shift = { 48u, 32u, 16u, 0u } },
    { "RSX texel Y16_X16_FLOAT", TEXEL_FLOAT, GCM_TEXTURE_FORMAT_Y16_X16_FLOAT, 4u,
      { 0u, 16u, 16u, 0u }, .shift = { 0u, 16u, 0u, 0u } },
    { "RSX texel W32_Z32_Y32_X32_FLOAT", TEXEL_FLOAT, GCM_TEXTURE_FORMAT_W32_Z32_Y32_X32_FLOAT, 16u,
      { 32u, 32u, 32u, 32u }, .shift = { 96u, 64u, 32u, 0u } },
    { "RSX texel X32_FLOAT", TEXEL_FLOAT, GCM_TEXTURE_FORMAT_X32_FLOAT, 4u, { 32u, 0u, 0u, 0u },
      .shift = { 0u } },
    { "RSX texel DEPTH24_D8", TEXEL_UNORM, GCM_TEXTURE_FORMAT_DEPTH24_D8, 4u, { 24u, 0u, 0u, 0u },
      .shift = { 8u, 0u, 0u, 0u } },
    { "RSX texel DEPTH24_D8_FLOAT", TEXEL_RAW, GCM_TEXTURE_FORMAT_DEPTH24_D8_FLOAT, 4u,
      { 24u, 0u, 0u, 0u }, .shift = { 8u, 0u, 0u, 0u } },
    { "RSX texel DEPTH16", TEXEL_UNORM, GCM_TEXTURE_FORMAT_DEPTH16, 2u, { 16u, 0u, 0u, 0u }, .shift = { 0u } },
    { "RSX texel DEPTH16_FLOAT", TEXEL_RAW, GCM_TEXTURE_FORMAT_DEPTH16_FLOAT, 2u,
      { 16u, 0u, 0u, 0u }, .shift = { 0u } },
    { "RSX texel DXT1", TEXEL_BLOCK, GCM_TEXTURE_FORMAT_DXT1, 8u, { 5u, 6u, 5u, 0u }, .shift = { 0u } },
    { "RSX texel DXT23", TEXEL_BLOCK, GCM_TEXTURE_FORMAT_DXT23, 16u, { 5u, 6u, 5u, 4u }, .shift = { 0u } },
    { "RSX texel DXT45", TEXEL_BLOCK, GCM_TEXTURE_FORMAT_DXT45, 16u, { 5u, 6u, 5u, 8u }, .shift = { 0u } },
    { "RSX texel A8R8G8B8, signed", TEXEL_SIGNED, GCM_TEXTURE_FORMAT_A8R8G8B8, 4u,
      { 8u, 8u, 8u, 8u }, .shift = { 16u, 8u, 0u, 24u } },
    { "RSX texel A8R8G8B8, biased", TEXEL_BIASED, GCM_TEXTURE_FORMAT_A8R8G8B8, 4u,
      { 8u, 8u, 8u, 8u }, .shift = { 16u, 8u, 0u, 24u } },
    { "RSX texel A8R8G8B8, biased by the instruction", TEXEL_TWICE, GCM_TEXTURE_FORMAT_A8R8G8B8, 4u,
      { 8u, 8u, 8u, 8u }, .shift = { 16u, 8u, 0u, 24u } },
    { "RSX texel A8R8G8B8, sRGB", TEXEL_SRGB, GCM_TEXTURE_FORMAT_A8R8G8B8, 4u, { 8u, 8u, 8u, 8u },
      .shift = { 16u, 8u, 0u, 24u } },
    { "RSX texel A8R8G8B8, the border", TEXEL_EDGE, GCM_TEXTURE_FORMAT_A8R8G8B8, 4u,
      { 8u, 8u, 8u, 8u }, .shift = { 16u, 8u, 0u, 24u } },
    { "RSX texel Y16_X16, order XXXY", TEXEL_UNORM, GCM_TEXTURE_FORMAT_Y16_X16, 4u,
      { 0u, 16u, 16u, 0u }, .shift = { 0u, 0u, 16u, 0u }, .order = 1u },
    { "RSX texel DEPTH24_D8, less", TEXEL_RAW, GCM_TEXTURE_FORMAT_DEPTH24_D8, 4u,
      { 24u, 0u, 0u, 0u }, .shift = { 8u }, .compare = GCM_TEXTURE_ZFUNC_LESS },
    { "RSX texel DEPTH24_D8, greater or equal", TEXEL_RAW, GCM_TEXTURE_FORMAT_DEPTH24_D8, 4u,
      { 24u, 0u, 0u, 0u }, .shift = { 8u }, .compare = GCM_TEXTURE_ZFUNC_GEQUAL },
    { "RSX texel DEPTH24_D8, always", TEXEL_RAW, GCM_TEXTURE_FORMAT_DEPTH24_D8, 4u,
      { 24u, 0u, 0u, 0u }, .shift = { 8u }, .compare = GCM_TEXTURE_ZFUNC_ALWAYS },
    { "RSX texel DEPTH16, less", TEXEL_RAW, GCM_TEXTURE_FORMAT_DEPTH16, 2u, { 16u, 0u, 0u, 0u },
      .shift = { 0u }, .compare = GCM_TEXTURE_ZFUNC_LESS },
    { "RSX texel A8R8G8B8, signed and clamped", TEXEL_CLAMPED, GCM_TEXTURE_FORMAT_A8R8G8B8, 4u,
      { 8u, 8u, 8u, 8u }, .shift = { 16u, 8u, 0u, 24u } },
    { "RSX texel R5G6B5, signed", TEXEL_SIGNED, GCM_TEXTURE_FORMAT_R5G6B5, 2u, { 5u, 6u, 5u, 0u },
      .shift = { 11u, 5u, 0u, 0u } },
    { "RSX texel R5G6B5, biased", TEXEL_BIASED, GCM_TEXTURE_FORMAT_R5G6B5, 2u, { 5u, 6u, 5u, 0u },
      .shift = { 11u, 5u, 0u, 0u } },
    { "RSX texel Y16_X16, signed", TEXEL_SIGNED, GCM_TEXTURE_FORMAT_Y16_X16, 4u,
      { 0u, 16u, 16u, 0u }, .shift = { 0u, 0u, 16u, 0u } },
    { "RSX texel Y16_X16, biased", TEXEL_BIASED, GCM_TEXTURE_FORMAT_Y16_X16, 4u,
      { 0u, 16u, 16u, 0u }, .shift = { 0u, 0u, 16u, 0u } },
    { "RSX texel A8R8G8B8, two blended", TEXEL_UNORM, GCM_TEXTURE_FORMAT_A8R8G8B8, 4u,
      { 8u, 8u, 8u, 8u }, .shift = { 16u, 8u, 0u, 24u }, .way = TEXEL_BLENDED },
    { "RSX texel A8R8G8B8, signed, two blended", TEXEL_SIGNED, GCM_TEXTURE_FORMAT_A8R8G8B8, 4u,
      { 8u, 8u, 8u, 8u }, .shift = { 16u, 8u, 0u, 24u }, .way = TEXEL_BLENDED },
    { "RSX texel A8R8G8B8, sRGB, two blended", TEXEL_SRGB, GCM_TEXTURE_FORMAT_A8R8G8B8, 4u,
      { 8u, 8u, 8u, 8u }, .shift = { 16u, 8u, 0u, 24u }, .way = TEXEL_BLENDED },
    { "RSX texel R5G6B5, two blended", TEXEL_UNORM, GCM_TEXTURE_FORMAT_R5G6B5, 2u,
      { 5u, 6u, 5u, 0u }, .shift = { 11u, 5u, 0u, 0u }, .way = TEXEL_BLENDED },
    { "RSX texel DXT1, two blended", TEXEL_BLOCK, GCM_TEXTURE_FORMAT_DXT1, 8u, { 5u, 6u, 5u, 0u },
      .shift = { 0u }, .way = TEXEL_BLENDED },
    { "RSX texel Y16_X16, two blended", TEXEL_UNORM, GCM_TEXTURE_FORMAT_Y16_X16, 4u,
      { 0u, 16u, 16u, 0u }, .shift = { 0u, 0u, 16u, 0u }, .way = TEXEL_BLENDED },
    { "RSX texel W16_Z16_Y16_X16_FLOAT, two blended", TEXEL_FLOAT,
      GCM_TEXTURE_FORMAT_W16_Z16_Y16_X16_FLOAT, 8u, { 16u, 16u, 16u, 16u },
      .shift = { 48u, 32u, 16u, 0u }, .way = TEXEL_BLENDED },
};

/// A vertex program's reads, the last of all and only of the two float formats: a first try with
/// A8R8G8B8 and whole coordinates stopped the chip and left the screen black until a restart, so
/// neither of the two is asked here.
static const TexelCase TEXEL_VERTEX_CASES[] = {
    { "RSX texel W32_Z32_Y32_X32_FLOAT, a vertex program's", TEXEL_FLOAT,
      GCM_TEXTURE_FORMAT_W32_Z32_Y32_X32_FLOAT, 16u, { 32u, 32u, 32u, 32u },
      .shift = { 96u, 64u, 32u, 0u }, .way = TEXEL_OF_VERTEX },
    { "RSX texel X32_FLOAT, a vertex program's", TEXEL_FLOAT, GCM_TEXTURE_FORMAT_X32_FLOAT, 4u,
      { 32u, 0u, 0u, 0u }, .shift = { 0u }, .way = TEXEL_OF_VERTEX },
};

/// The texture on unit 0, a fragment program's or (@p vertex) a vertex program's.
static void TexelBind(gcmContextData *ctx, const TexelCase *p, u32 offset, bool vertex) {
    gcmTexture texture = { 0 };
    texture.format = (u8)(p->format | GCM_TEXTURE_FORMAT_LIN |
                          (p->way == TEXEL_OF_VERTEX ? 0u : GCM_TEXTURE_FORMAT_UNRM));
    texture.mipmap = 1u;
    texture.dimension = GCM_TEXTURE_DIMS_2D;
    texture.cubemap = GCM_FALSE;
    texture.remap = 0xAAE4u | (uint32_t)p->order << 16u; /* each channel from its own place */
    texture.width = LONG_TEXTURE_WIDTH;
    texture.height = TEXEL_ROWS;
    texture.depth = 1u;
    texture.location = GCM_LOCATION_RSX;
    texture.pitch = LONG_TEXTURE_WIDTH / (p->read == TEXEL_BLOCK ? 4u : 1u) * p->bytes;
    texture.offset = offset;
    if (vertex) {
        texture.format |= 0x80u; /* rsxLoadTexture adds it, rsxLoadVertexTexture does not */
        rsxTextureControl(ctx, 0u, GCM_FALSE, 0u, 0u, GCM_TEXTURE_MAX_ANISO_1);
        rsxInvalidateTextureCache(ctx, GCM_INVALIDATE_VERTEX_TEXTURE);
        rsxLoadVertexTexture(ctx, 0u, &texture);
        /* nor does it say that the texture has no border: the format is the third of its seven words */
        ((volatile u32 *)ctx->current)[-5] |= 1u << 3u;
        rsxVertexTextureControl(ctx, 0u, GCM_TRUE, 0u, 0u);
        rsxVertexTextureFilter(ctx, 0u, 0u);
        rsxVertexTextureWrapMode(ctx, 0u, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE);
        return;
    }
    const u8 filter = p->way == TEXEL_BLENDED ? GCM_TEXTURE_LINEAR : GCM_TEXTURE_NEAREST;
    const u8 wrap = p->read == TEXEL_EDGE ? GCM_TEXTURE_BORDER : GCM_TEXTURE_CLAMP_TO_EDGE;
    rsxInvalidateTextureCache(ctx, GCM_INVALIDATE_TEXTURE);
    rsxLoadTexture(ctx, 0u, &texture);
    rsxTextureControl(ctx, 0u, GCM_TRUE, 0u, 0u, GCM_TEXTURE_MAX_ANISO_1);
    rsxTextureFilter(ctx, 0u, 0u, filter, filter, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
    const bool clamped = p->read == TEXEL_CLAMPED;
    if ((p->read == TEXEL_SIGNED || clamped) && p->format != GCM_TEXTURE_FORMAT_COMPRESSED_HILO8_S8) {
        ((volatile u32 *)ctx->current)[-1] |= 15u << 28u; /* the filter's word: all four signed */
    }
    rsxTextureWrapMode(ctx, 0u, wrap, wrap, wrap,
                       p->read == TEXEL_BIASED ? GCM_TEXTURE_UNSIGNED_REMAP_BIASED
                                               : GCM_TEXTURE_UNSIGNED_REMAP_NORMAL,
                       p->compare,
                       p->read == TEXEL_SRGB
                           ? GCM_TEXTURE_GAMMA_R | GCM_TEXTURE_GAMMA_G | GCM_TEXTURE_GAMMA_B
                           : 0u);
    if (clamped) {
        ((volatile u32 *)ctx->current)[-1] |= 3u << 24u; /* the address word: what is signed is clamped */
    }
    rsxTextureBorderColor(ctx, 0u, TEXEL_BORDER);
}

/// One picture: @p vertex draws a row of points, each with the texel its own vertex read.
static bool TexelDraw(gcmContextData *ctx, const LongMemory *m, const TexelCase *p, bool vertex) {
    constexpr uint32_t END = 1u;
    constexpr uint32_t TO_R1 = 1u << 1u;
    constexpr uint32_t ALL = 15u << 9u;
    constexpr uint32_t TWICE = 1u << 21u;     /* the read times two, less one */
    constexpr uint32_t FROM_TEX0 = 4u << 13u; /* the input that PLACE names */
    constexpr uint32_t MOV = 0x01u << 24u;
    constexpr uint32_t MUL = 0x02u << 24u;
    constexpr uint32_t ADD = 0x03u << 24u;
    constexpr uint32_t TEX = 0x17u << 24u;
    constexpr uint32_t ALWAYS = (7u << 18u) | (0xE4u << 21u);
    constexpr uint32_t R0 = 0xE4u << 9u;
    constexpr uint32_t R1 = R0 | (1u << 2u);
    constexpr uint32_t PLACE = R0 | 1u;
    constexpr uint32_t NEXT = R0 | 2u;
    constexpr uint32_t EIGHTH = 0x3E000000u;
    constexpr uint32_t ONE = 0x3F800000u;
    constexpr uint32_t FAR = 0x44800000u; /* 1024 */
    static const uint32_t READ[4] = { TEX | ALL | END, ALWAYS | PLACE, R0, R0 };
    static const uint32_t READ_TWICE[4] = { TEX | ALL | TWICE | END, ALWAYS | PLACE, R0, R0 };
    static const uint32_t HANDED_ON[4] = { MOV | ALL | FROM_TEX0 | END, ALWAYS | PLACE, R0, R0 };
    static const uint32_t MOVED[2][2][4] = {
        { { MUL | ALL | TO_R1, ALWAYS | PLACE, NEXT, R0 }, { EIGHTH, ONE, ONE, ONE } },
        { { ADD | ALL | TO_R1, ALWAYS | PLACE, NEXT, R0 }, { FAR, FAR, 0u, 0u } },
    };
    static const uint32_t READ_MOVED[4] = { TEX | ALL | END, ALWAYS | R1, R0, R0 };
    /* MOV o[HPOS], v[0]; TXL o[TEX0], v[1], the level in w */
    static const uint32_t VERTEX_UCODE[8] = {
        0x401F9C6Cu, 0x0040000Du, 0x8106C083u, 0x6041FF80u,
        0x401F9C6Cu, 0x0640010Du, 0x8106C083u, 0x6041FF9Du,
    };
    const bool moved = p->way == TEXEL_BLENDED || p->read == TEXEL_EDGE;
    if (moved) {
        const uint32_t how = p->read == TEXEL_EDGE ? 1u : 0u;
        LongPut(m->program, 0u, MOVED[how][0]);
        LongPut(m->program, 1u, MOVED[how][1]);
        LongPut(m->program, 2u, READ_MOVED);
    } else {
        LongPut(m->program, 0u, vertex ? HANDED_ON : p->read == TEXEL_TWICE ? READ_TWICE : READ);
    }
    LongFill(m);
    LongState(ctx, m);
    TexelBind(ctx, p, m->texture_offset[GCM_LOCATION_RSX], vertex);
    const rsxFragmentProgram fragment = {
        .num_regs = 2u, .fp_control = 1u << 6u, .texcoords = vertex ? 1u : 0u
    };
    rsxLoadFragmentProgramLocation(ctx, &fragment, m->program_offset, GCM_LOCATION_RSX);
    if (vertex) {
        const rsxVertexProgram reads = {
            .num_regs = 1u, .num_attr = 2u, .num_insn = 2u, .input_mask = 3u, .output_mask = 1u << 14u
        };
        rsxLoadVertexProgramBlock(ctx, &reads, VERTEX_UCODE);
        rsxSetPointSize(ctx, 1.0f);
        rsxDrawVertexBegin(ctx, GCM_TYPE_POINTS);
        for (uint32_t x = 0u; x < LONG_WIDTH; ++x) {
            const float column = (float)x + 0.5f;
            const float from[4] = { column / LONG_TEXTURE_WIDTH, 0.5f / TEXEL_ROWS, 0.0f, 0.0f };
            const float to[4] = { column / (LONG_WIDTH * 0.5f) - 1.0f,
                                  1.0f - 0.5f / (LONG_HEIGHT * 0.5f), 0.0f, 1.0f };
            rsxDrawVertex4f(ctx, 1u, from);
            rsxDrawVertex4f(ctx, 0u, to);
        }
        rsxDrawVertexEnd(ctx);
        rsxVertexTextureControl(ctx, 0u, GCM_FALSE, 0u, 0u);
    } else {
        LongCover(ctx);
    }
    return LongFetch(ctx, m);
}

/// As ProbeRsxBytes, over @p cases.
static bool ProbeRsxTexels(gcmContextData *ctx, const LongMemory *shared, bool ready,
                           const TexelCase *cases, uint32_t count) {
    LongMemory own = *shared;
    const LongMemory *const m = &own;
    uint8_t *const memory = ready ? (uint8_t *)rsxMemalign(128u, TEXEL_BYTES) : nullptr;
    ready = memory != nullptr &&
            rsxAddressToOffset(memory, &own.texture_offset[GCM_LOCATION_RSX]) == 0;
    bool came = true;
    for (uint32_t i = 0u; i < count; ++i) {
        const TexelCase *const p = &cases[i];
        if (!BeginCase(p->name, false)) {
            continue;
        }
        if (!ready || !came) {
            ReportSkip(SUITE, p->name, REPORT_REASON_UNAVAILABLE,
                       came ? "no RSX context, or no memory of the RSX's for the draws"
                            : "the RSX did not come back from the program before this one");
            continue;
        }
        const uint32_t each = p->read == TEXEL_BLOCK ? 4u : 1u;
        const uint32_t row = LONG_TEXTURE_WIDTH / each * p->bytes;
        for (uint32_t at = 0u; at < TEXEL_BYTES; ++at) {
            ((volatile uint8_t *)memory)[at] = 0u;
        }
        for (uint32_t y = 0u; y < TEXEL_ROWS / each; ++y) {
            for (uint32_t x = 0u; x < LONG_TEXTURE_WIDTH / each; ++x) {
                volatile uint8_t *const to = memory + y * row + x * p->bytes;
                if (p->read == TEXEL_BLOCK) {
                    TexelPutBlock(p, x, to);
                } else {
                    TexelPut(p, x, to);
                }
            }
        }
        __asm__ volatile("sync" ::: "memory");
        const bool vertex = p->way == TEXEL_OF_VERTEX;
        came = TexelDraw(ctx, m, p, vertex);
        char said[480] = "the RSX did not come to the label behind the draw";
        uint32_t wrong = LONG_WIDTH * LONG_HEIGHT * 4u;
        if (came) {
            const volatile uint32_t *const drawn = (const volatile uint32_t *)m->drawn;
            wrong = 0u;
            for (uint32_t at = 0u; at < LONG_WIDTH * (vertex ? 1u : LONG_HEIGHT) * 4u; ++at) {
                wrong += drawn[at] != drawn[at % (LONG_WIDTH * 4u)] || drawn[at] == 0xDEADBEEFu ? 1u : 0u;
            }
            TexelSay(m, p, said, sizeof(said));
        }
        ReportNote("cellcost: %s: %s", p->name, said);
        char detail[560];
        snprintf(detail, sizeof(detail), "%u numbers not as the first row's: %s", (unsigned)wrong,
                 said);
        ReportCaseFrom(SUITE, p->name, CHECK_EXACT, REPORT_FROM_SPEC, wrong == 0u, detail);
    }
    if (memory != nullptr && came) {
        rsxFree(memory);
    }
    return came;
}

static void ProbeRsxProgramLengths(void) {
    constexpr uint32_t COUNT = sizeof(LONG_PROGRAMS) / sizeof(LONG_PROGRAMS[0]);
    gcmContextData *const ctx = g_cellcost.timing ? Ps3ScreenRsxContext() : nullptr;
    LongMemory m = { 0 };
    if (ctx != nullptr) {
        m.target = (float *)rsxMemalign(64u, LONG_TARGET_BYTES);
        m.depth = (uint32_t *)rsxMemalign(64u, LONG_WIDTH * LONG_HEIGHT * 4u);
        m.program = (uint32_t *)rsxMemalign(64u, LONG_SLOTS_MAX * 16u);
        m.texture[GCM_LOCATION_RSX] = (uint32_t *)rsxMemalign(64u, LONG_TEXTURE_BYTES);
        m.texture[GCM_LOCATION_CELL] =
            (uint32_t *)Ps3ScreenRsxMain(LONG_TEXTURE_BYTES + LONG_TARGET_BYTES);
        if (m.texture[GCM_LOCATION_CELL] != nullptr) {
            m.drawn = (float *)(m.texture[GCM_LOCATION_CELL] + LONG_TEXTURE_BYTES / 4u);
        }
    }
    const bool ready = m.target != nullptr && m.depth != nullptr && m.program != nullptr &&
                       m.texture[0] != nullptr && m.texture[1] != nullptr &&
                       rsxAddressToOffset(m.target, &m.target_offset) == 0 &&
                       rsxAddressToOffset(m.drawn, &m.drawn_offset) == 0 &&
                       rsxAddressToOffset(m.depth, &m.depth_offset) == 0 &&
                       rsxAddressToOffset(m.program, &m.program_offset) == 0 &&
                       rsxAddressToOffset(m.texture[0], &m.texture_offset[0]) == 0 &&
                       rsxAddressToOffset(m.texture[1], &m.texture_offset[1]) == 0;
    bool came = ProbeRsxBytes(ctx, &m, ready);
    came = ProbeRsxTexels(ctx, &m, ready && came, TEXEL_CASES,
                          sizeof(TEXEL_CASES) / sizeof(TEXEL_CASES[0])) && came;
    if (ready && came) {
        for (uint32_t y = 0u; y < LONG_HEIGHT; ++y) {
            for (uint32_t x = 0u; x < LONG_TEXTURE_WIDTH; ++x) {
                const uint32_t at = y * LONG_TEXTURE_WIDTH + x;
                ((volatile uint32_t *)m.texture[0])[at] = LongTexel(x, y);
                ((volatile uint32_t *)m.texture[1])[at] = LongTexel(x, y);
            }
        }
        __asm__ volatile("sync" ::: "memory");
    }
    for (uint32_t i = 0u; i < COUNT; ++i) {
        if (ready && came) {
            came = ProbeRsxProgram(ctx, &m, &LONG_PROGRAMS[i]);
        } else if (BeginCase(LONG_PROGRAMS[i].name, false)) {
            ReportSkip(SUITE, LONG_PROGRAMS[i].name, REPORT_REASON_UNAVAILABLE,
                       came ? "no RSX context, or no memory of the RSX's for the draws"
                            : "the RSX did not come back from the program before this one");
        }
    }
    came = ProbeRsxTexels(ctx, &m, ready && came, TEXEL_VERTEX_CASES,
                          sizeof(TEXEL_VERTEX_CASES) / sizeof(TEXEL_VERTEX_CASES[0])) && came;
    /* A chip that never came back may still write there: its memory stays its own */
    if (came) {
        rsxFree(m.texture[GCM_LOCATION_RSX]);
        rsxFree(m.program);
        rsxFree(m.depth);
        rsxFree(m.target);
    }
}

static void ExportFiles(void) {
    if (!g_cellcost.timing || g_cellcost.run_dir[0] == '\0' ||
        g_cellcost.profile.metric_count == 0u) {
        return;
    }
    char json_path[RUNNER_PATH_MAX + 32u];
    char lisp_path[RUNNER_PATH_MAX + 48u];
    const int jn =
        snprintf(json_path, sizeof(json_path), "%s/cost_profile.json", g_cellcost.run_dir);
    const int ln =
        snprintf(lisp_path, sizeof(lisp_path), "%s/xspe-cost-ps3-cell.lisp", g_cellcost.run_dir);
    const bool j_ok =
        jn > 0 && (size_t)jn < sizeof(json_path) && CostExportWriteJson(json_path, &g_cellcost.profile);
    const bool l_ok =
        ln > 0 && (size_t)ln < sizeof(lisp_path) && CostExportWriteLisp(lisp_path, &g_cellcost.profile);
    ReportNote("cellcost: exported drop-in calibration files in run folder "
               "(cost_profile.json=%s, xspe-cost-ps3-cell.lisp=%s)",
               j_ok ? "ok" : "failed", l_ok ? "ok" : "failed");
}

void RunPs3CellCost(void) {
    g_cellcost.tb_hz = sysGetTimebaseFrequency();
    if (g_cellcost.tb_hz == 0u) {
        g_cellcost.tb_hz = 79800000u;
    }
    g_cellcost.timeout_ticks = g_cellcost.tb_hz * COST_TIMEOUT_SEC;
    g_cellcost.profile = (CostProfile){
        .target = COST_TARGET_CELL,
        .slug = "ps3-cell",
        .hardware_model = "Cell Broadband Engine (PPE + 6x SPE + RSX)",
        .driver = "lv2",
        .amberlith_version = AMBERLITH_VERSION,
        .timebase_hz = g_cellcost.tb_hz,
        .cpu_cores = 2u,
        .spu_cores = SPU_THREADS,
        .gpu_ok = false,
    };

    if (g_cellcost.timing) {
        g_cellcost.arena = (uint8_t *)memalign(65536u, ARENA_BYTES);
        if (g_cellcost.arena == nullptr) {
            ReportNote("cellcost: memalign(%zu) failed; skipping hardware cost probes", ARENA_BYTES);
            return;
        }
    }

    ProbePpuTinyScalar();
    ProbeSpuMailboxAndTinyDma();
    ProbeSingleSpeAndDma16k();
    ProbeSixSpeStreaming2M();
    SpuStopGroup();
    ProbeRsxCopyAndGddr3Readback();
    ProbeRsxProgramLengths();
    ExportFiles();

    free(g_cellcost.arena);
    g_cellcost.arena = nullptr;
}
