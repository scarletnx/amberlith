// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
package org.scarletnx.amberlith;

/**
 * Adreno GPU bring-up probes: KGSL identity, Vulkan device capabilities, AHardwareBuffer gralloc scanout and UBWC
 * layout, Vulkan AHB import with UBWC plane inspection, and KGSL submit/fence/wait latencies. Each native probe writes
 * structured adreno.* notes into the report and returns PASS|..., SKIP|... or FAIL|... so non-Adreno devices and
 * restricted kernels skip cleanly without failing or crashing.
 */
final class AdrenoCases {
    private AdrenoCases() {}

    private static Outcome parse(String raw) {
        if (raw == null) return Outcome.fail("native probe returned null");
        if (raw.startsWith("PASS|")) return Outcome.pass();
        if (raw.startsWith("SKIP|")) return Outcome.skip(raw.substring(5));
        if (raw.startsWith("FAIL|")) return Outcome.fail(raw.substring(5));
        return Outcome.fail("unexpected native answer: " + raw);
    }

    static final class DeviceIdentity implements Case {
        @Override public Outcome run(Env env) {
            return parse(NativeLib.adrenoDeviceIdentity());
        }
    }

    static final class VulkanInfo implements Case {
        @Override public Outcome run(Env env) {
            return parse(NativeLib.adrenoVulkanInfo());
        }
    }

    static final class AhbGralloc implements Case {
        @Override public Outcome run(Env env) {
            return parse(NativeLib.adrenoAhbGralloc());
        }
    }

    static final class VulkanUbwc implements Case {
        @Override public Outcome run(Env env) {
            return parse(NativeLib.adrenoVulkanUbwc());
        }
    }

    static final class KgslCalls implements Case {
        @Override public Outcome run(Env env) {
            return parse(NativeLib.adrenoKgslCalls());
        }
    }
}
