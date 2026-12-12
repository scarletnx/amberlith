// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
package org.scarletnx.amberlith;

/**
 * The native side of Android's own cases, in libamberlith.so beside the engine, which Engine loaded: each returns
 * what it measured as text, and the case compares it with what Android gives.
 */
final class NativeLib {
    private NativeLib() {}

    // the library: JNI_OnLoad's count and checks
    static native String onLoad();

    // bionic's own words and the system under it
    static native String printfWords();
    static native String strerror();
    static native String dl();
    static native String memory();
    static native String procSelf(String packageName);
    static native String signals();
    static native String property();
    static native String multibyte();

    // JNI
    static native int version();
    static native String findClass();
    static native String utf(String s);
    static native String catchJava();
    static native void throwNative();
    static native String arrays(int[] ints, byte[] bytes, java.nio.ByteBuffer direct, java.nio.ByteBuffer heap);
    static native java.nio.ByteBuffer newDirect();
    static native String calls();
    static native String registered(); // by RegisterNatives in JNI_OnLoad
    static native String byName();     // by its JNI name

    // the threads that ran native code and ended
    static native void threadEndsStart();
    static native void threadEndsFill();
    static native int threadEndsAttached(int count);
    static native void threadEndsWait();
    static native void threadEndsMark();
    static native String threadEndsLeft();

    // GLES
    static native String eglInit();
    static native String glClearRead();
    static native String glColorMask();
    static native String glTriangle();
    static native String glTexture();
    static native String glBlend();
    static native String glErrors();
    static native String gl3Framebuffer();
    static native String gl1ClearRead();
    static native String glDestroyedElsewhere();
    static native String glLeaveCurrent();
    static native String glDestroyLeft();

    // Adreno GPU bring-up
    static native String adrenoDeviceIdentity();
    static native String adrenoVulkanInfo();
    static native String adrenoAhbGralloc();
    static native String adrenoVulkanUbwc();
    static native String adrenoKgslCalls();

    // Mali GPU bring-up and quick interactive GPU header
    static native String gpuQuickInfo();
    static native String maliDeviceIdentity();
    static native String maliKbaseInfo();
    static native String maliVulkanInfo();
    static native String maliAhbGralloc();

    // bionic's resolver
    static native String resolve(String host);

    // what the JNI cases call back
    static String mix(int a, long b, float c, double d, String e, boolean f, char g, short h, byte i, double j, float k) {
        return a + " " + b + " " + c + " " + d + " " + e + " " + f + " " + g + " " + h + " " + i + " " + j + " " + k;
    }

    static float half(float x) {
        return x / 2;
    }

    static void thrower() {
        throw new IllegalArgumentException("from java");
    }
}
