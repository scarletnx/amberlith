// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
package org.scarletnx.amberlith;

/**
 * ARM Mali GPU bring-up probes: Android/SoC/sysfs identity, /dev/mali0 kbase version check and GET_GPUPROPS (CSF and
 * JM), Vulkan physical device capabilities (vendor 0x13B5, AHB and DRM format modifiers), and AHardwareBuffer gralloc
 * scanout/AFBC layout checks. Each native probe writes structured mali.* notes into the report and returns PASS|...,
 * SKIP|... or FAIL|... so non-Mali devices (such as Adreno phones and emulators) skip cleanly.
 */
final class MaliCases {
    private MaliCases() {}

    private static Outcome parse(String raw) {
        if (raw == null) return Outcome.fail("native probe returned null");
        if (raw.startsWith("PASS|")) return Outcome.pass();
        if (raw.startsWith("SKIP|")) return Outcome.skip(raw.substring(5));
        if (raw.startsWith("FAIL|")) return Outcome.fail(raw.substring(5));
        return Outcome.fail("unexpected native answer: " + raw);
    }

    static final class DeviceIdentity implements Case {
        @Override public Outcome run(Env env) {
            return parse(NativeLib.maliDeviceIdentity());
        }
    }

    static final class KbaseInfo implements Case {
        @Override public Outcome run(Env env) {
            return parse(NativeLib.maliKbaseInfo());
        }
    }

    static final class VulkanInfo implements Case {
        @Override public Outcome run(Env env) {
            return parse(NativeLib.maliVulkanInfo());
        }
    }

    static final class AhbGralloc implements Case {
        @Override public Outcome run(Env env) {
            return parse(NativeLib.maliAhbGralloc());
        }
    }
}
