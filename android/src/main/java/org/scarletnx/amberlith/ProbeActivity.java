// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
package org.scarletnx.amberlith;

import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.MediaStore;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Date;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.atomic.AtomicBoolean;
import org.json.JSONObject;

/**
 * The launcher activity:
 * - Automated / headless launches (with string extra "mode", or under ScarletNX's headless Android layer) run the
 *   probe once per process and finish when the run ends, preserving full compatibility with run-adb.sh and
 *   run-scarletnx.sh. Passing --es mode gpu-probe runs only the fast Adreno + Mali probes.
 * - Interactive launcher launches (no "mode" extra on a device) show a native dark UI where anyone can tap
 *   "Run GPU Probe" (Adreno + Mali in a few seconds), "Run Full Quick", view live results, copy a summary, or
 *   share/save report.jsonl without needing adb.
 */
public final class ProbeActivity extends Activity {
    private static final AtomicBoolean headlessStarted = new AtomicBoolean();
    private static final int BG_DARK = 0xFF121418;
    private static final int CARD_DARK = 0xFF1C2028;
    private static final int LOG_BG = 0xFF0C0E12;
    private static final int TEXT_PRIMARY = 0xFFECEFF4;
    private static final int TEXT_MUTED = 0xFF9AA5B4;
    private static final int ACCENT_BLUE = 0xFF2563EB;
    private static final int ACCENT_GREEN = 0xFF059669;
    private static final int ACCENT_RED = 0xFFDC2626;
    private static final int BTN_SLATE = 0xFF2D3340;
    private static final int BTN_DISABLED = 0xFF232730;

    private final AtomicBoolean running = new AtomicBoolean();
    private Env env;
    private File amberlithFolder;
    private File lastReportFile;
    private String lastSummaryText = "";
    private String quickGpuLine = "";

    private TextView gpuHeaderView;
    private TextView statusBanner;
    private TextView logView;
    private ScrollView logScroll;
    private Button btnGpuProbe;
    private Button btnFullQuick;
    private Button btnShare;
    private Button btnCopy;

    private final StringBuilder uiLog = new StringBuilder();
    private final List<String> summaryNotes = new ArrayList<>();
    private final List<String> summaryCases = new ArrayList<>();
    private int livePassed;
    private int liveFailed;
    private int liveSkipped;
    private int liveCrashed;
    private long runStartMs;
    private boolean pendingFlush;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        File files = getExternalFilesDir(null);
        String words = getIntent() != null ? getIntent().getStringExtra("mode") : null;
        File folder = files != null ? new File(files, "amberlith") : null;

        if (words != null || (folder != null && isScarletnxHeadless(folder))) {
            runHeadless(files, folder, words);
            return;
        }
        setupInteractiveUi(files, folder);
    }

    @Override protected void onDestroy() {
        Engine.setLogListener(null);
        super.onDestroy();
    }

    private static boolean isScarletnxHeadless(File folder) {
        String brand = (Build.MANUFACTURER + " " + Build.BRAND + " " + Build.FINGERPRINT).toLowerCase(Locale.ROOT);
        if (brand.contains("scarletnx")) return true;
        File mode = new File(folder, "mode");
        if (!mode.isFile()) return false;
        try {
            String text = readSmallText(mode, 4096).toLowerCase(Locale.ROOT);
            return text.contains("machine=scarletnx-android");
        } catch (IOException e) {
            return false;
        }
    }

    private static String deviceDescription() {
        return Build.MANUFACTURER + " " + Build.MODEL + ", Android " + Build.VERSION.RELEASE + " (API "
            + Build.VERSION.SDK_INT + "), ABIs " + Arrays.toString(Build.SUPPORTED_ABIS);
    }

    /* ---- Headless / automated launch (run-adb.sh, run-scarletnx.sh, adb am start --es mode) ---- */

    private void runHeadless(File files, File folder, String words) {
        FrameLayout root = new FrameLayout(this);
        TextView status = new TextView(this);
        status.setText(R.string.running);
        root.addView(status);
        setContentView(root);
        // a run per process: an activity made again (a rotation) leaves the running one alone
        if (!headlessStarted.compareAndSet(false, true)) return;
        Env runEnv = new Env(this, root);
        if (files == null || folder == null) {
            // the one folder adb and the layer both read: without it a report would go where nobody looks for it
            Log.e("amberlith", "the run did not start: getExternalFilesDir(null) is null, no external storage");
            status.setText(R.string.no_storage);
            return;
        }
        String probe = folder.getPath();
        boolean fastGpuProbe = words != null && words.trim().equalsIgnoreCase("gpu-probe");
        if (words != null && !fastGpuProbe) {
            File mode = new File(folder, "mode");
            try {
                if (!folder.isDirectory() && !folder.mkdirs()) throw new IOException("cannot make " + folder);
                try (FileOutputStream out = new FileOutputStream(mode)) {
                    out.write((words + "\n").getBytes(StandardCharsets.UTF_8));
                }
            } catch (IOException e) {
                // the words asked for are not the ones a run would read: no run rather than another one
                Log.e("amberlith", "the run did not start: the mode \"" + words + "\" was not written to " + mode + ": "
                    + Outcome.describe(e));
                status.setText(R.string.no_mode);
                return;
            }
        }
        new Thread(() -> {
            try {
                String device = deviceDescription();
                int failed = fastGpuProbe
                    ? Engine.runGpuProbe(runEnv, probe, getCacheDir().getPath(), device)
                    : Engine.run(runEnv, probe, getCacheDir().getPath(), device);
                runOnUiThread(() -> status.setText(getString(R.string.done, failed)));
            } catch (Throwable t) {
                Log.e("amberlith", "the run stopped: " + Outcome.describe(t), t);
            } finally {
                runOnUiThread(this::finish);
            }
        }, "amberlith").start();
    }

    /* ---- Interactive Android UI ---- */

    private int dp(int v) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }

    private GradientDrawable roundedBox(int color, int radiusDp) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color);
        d.setCornerRadius(dp(radiusDp));
        return d;
    }

    private Button makeButton(String label, int color) {
        Button b = new Button(this);
        b.setText(label);
        b.setAllCaps(false);
        b.setTextColor(TEXT_PRIMARY);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setBackground(roundedBox(color, 10));
        b.setPadding(dp(12), dp(10), dp(12), dp(10));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        lp.setMargins(dp(4), dp(4), dp(4), dp(4));
        b.setLayoutParams(lp);
        return b;
    }

    private void setButtonEnabled(Button b, boolean enabled, int activeColor) {
        b.setEnabled(enabled);
        b.setBackground(roundedBox(enabled ? activeColor : BTN_DISABLED, 10));
        b.setTextColor(enabled ? TEXT_PRIMARY : 0xFF6B7280);
    }

    @SuppressWarnings("deprecation")
    private void styleWindow() {
        Window w = getWindow();
        if (w != null) {
            w.setStatusBarColor(BG_DARK);
            w.setNavigationBarColor(BG_DARK);
        }
    }

    private void setupInteractiveUi(File files, File folder) {
        styleWindow();
        amberlithFolder = folder;

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(BG_DARK);

        LinearLayout container = new LinearLayout(this);
        container.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(14);
        container.setPadding(pad, pad, pad, pad);
        root.addView(container, new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        // Respect system bars (edge-to-edge on Android 15/16)
        container.setOnApplyWindowInsetsListener((v, insets) -> {
            int top = insets.getSystemWindowInsetTop();
            int bottom = insets.getSystemWindowInsetBottom();
            int left = insets.getSystemWindowInsetLeft();
            int right = insets.getSystemWindowInsetRight();
            v.setPadding(pad + left, pad + top, pad + right, pad + bottom);
            return insets;
        });

        // Header card
        LinearLayout headerCard = new LinearLayout(this);
        headerCard.setOrientation(LinearLayout.VERTICAL);
        headerCard.setBackground(roundedBox(CARD_DARK, 12));
        headerCard.setPadding(dp(14), dp(12), dp(14), dp(12));
        LinearLayout.LayoutParams cardLp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        cardLp.bottomMargin = dp(10);
        container.addView(headerCard, cardLp);

        TextView title = new TextView(this);
        title.setText("Amberlith GPU Probe");
        title.setTextColor(TEXT_PRIMARY);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        headerCard.addView(title);

        TextView deviceLine = new TextView(this);
        deviceLine.setText(Build.MANUFACTURER + " " + Build.MODEL + "  •  Android "
            + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + ")");
        deviceLine.setTextColor(TEXT_MUTED);
        deviceLine.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        deviceLine.setPadding(0, dp(3), 0, dp(2));
        headerCard.addView(deviceLine);

        gpuHeaderView = new TextView(this);
        gpuHeaderView.setText("Detecting GPU...");
        gpuHeaderView.setTextColor(0xFF93C5FD);
        gpuHeaderView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        gpuHeaderView.setTypeface(Typeface.MONOSPACE);
        gpuHeaderView.setPadding(0, dp(4), 0, 0);
        headerCard.addView(gpuHeaderView);

        // Action buttons row 1
        LinearLayout row1 = new LinearLayout(this);
        row1.setOrientation(LinearLayout.HORIZONTAL);
        btnGpuProbe = makeButton("Run GPU Probe", ACCENT_BLUE);
        btnFullQuick = makeButton("Run Full Quick", BTN_SLATE);
        row1.addView(btnGpuProbe);
        row1.addView(btnFullQuick);
        container.addView(row1);

        // Action buttons row 2
        LinearLayout row2 = new LinearLayout(this);
        row2.setOrientation(LinearLayout.HORIZONTAL);
        btnShare = makeButton("Share / Save Report", ACCENT_GREEN);
        btnCopy = makeButton("Copy Summary", BTN_SLATE);
        setButtonEnabled(btnShare, false, ACCENT_GREEN);
        setButtonEnabled(btnCopy, false, BTN_SLATE);
        row2.addView(btnShare);
        row2.addView(btnCopy);
        LinearLayout.LayoutParams row2Lp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        row2Lp.bottomMargin = dp(8);
        container.addView(row2, row2Lp);

        // Status banner
        statusBanner = new TextView(this);
        statusBanner.setBackground(roundedBox(CARD_DARK, 10));
        statusBanner.setPadding(dp(12), dp(9), dp(12), dp(9));
        statusBanner.setTextColor(TEXT_PRIMARY);
        statusBanner.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        statusBanner.setTypeface(Typeface.DEFAULT_BOLD);
        statusBanner.setGravity(Gravity.CENTER_VERTICAL);
        statusBanner.setText(files == null
            ? getString(R.string.no_storage)
            : "Ready — tap Run GPU Probe (Adreno + Mali, ~2s)");
        LinearLayout.LayoutParams bannerLp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        bannerLp.bottomMargin = dp(8);
        container.addView(statusBanner, bannerLp);

        // Live scrolling monospace log
        logScroll = new ScrollView(this);
        logScroll.setBackground(roundedBox(LOG_BG, 10));
        logScroll.setPadding(dp(10), dp(8), dp(10), dp(8));
        logView = new TextView(this);
        logView.setTextColor(0xFFD8DEE9);
        logView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        logView.setTypeface(Typeface.MONOSPACE);
        logView.setTextIsSelectable(true);
        logView.setText("Tap 'Run GPU Probe' to collect Adreno / Mali identity, Vulkan capabilities,\n"
            + "AHardwareBuffer gralloc layouts and kernel driver properties.\n\n"
            + "When finished, tap 'Share / Save Report' to export report.jsonl or\n"
            + "'Copy Summary' to paste results into Discord or GitHub.\n");
        logScroll.addView(logView, new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        LinearLayout.LayoutParams scrollLp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        container.addView(logScroll, scrollLp);

        setContentView(root);
        env = new Env(this, root);

        if (files == null || folder == null) {
            setButtonEnabled(btnGpuProbe, false, ACCENT_BLUE);
            setButtonEnabled(btnFullQuick, false, BTN_SLATE);
            return;
        }

        btnGpuProbe.setOnClickListener(v -> startInteractiveRun(true));
        btnFullQuick.setOnClickListener(v -> startInteractiveRun(false));
        btnShare.setOnClickListener(v -> shareAndSaveReport());
        btnCopy.setOnClickListener(v -> copySummaryToClipboard());

        // Check for an existing report from a previous run
        File existing = resolveLatestReport(folder);
        if (existing != null && existing.isFile()) {
            lastReportFile = existing;
            setButtonEnabled(btnShare, true, ACCENT_GREEN);
        }

        // Query quick GPU identity off the UI thread so startup stays instant
        new Thread(() -> {
            try {
                // Force libamberlith.so load via Engine class initialization
                Engine.setLogListener(null);
                String raw = NativeLib.gpuQuickInfo();
                Map<String, String> kv = parseKv(raw);
                String family = kv.getOrDefault("family", "Unknown");
                String vkName = kv.getOrDefault("vk_name", "unavailable");
                String vkApi = kv.getOrDefault("vk_api", "none");
                String soc = kv.getOrDefault("soc", "none");
                if ("none".equals(soc)) soc = kv.getOrDefault("platform", "unknown");
                String kgsl = kv.getOrDefault("kgsl", "absent");
                String mali = kv.getOrDefault("mali0", "absent");
                String devNode = !"absent".equals(kgsl) ? ("kgsl=" + kgsl)
                    : (!"absent".equals(mali) ? ("mali0=" + mali) : "no /dev/kgsl or /dev/mali0");
                String header = family + "  •  " + vkName + "\nSoC: " + soc + "  •  Vulkan " + vkApi + "  •  " + devNode;
                quickGpuLine = header.replace('\n', ' ');
                runOnUiThread(() -> gpuHeaderView.setText(header));
            } catch (Throwable t) {
                Log.w("amberlith", "gpuQuickInfo failed: " + Outcome.describe(t));
                runOnUiThread(() -> gpuHeaderView.setText("GPU probe ready (tap Run GPU Probe)"));
            }
        }, "amberlith-gpu-header").start();
    }

    private void startInteractiveRun(boolean gpuOnly) {
        if (!running.compareAndSet(false, true)) return;
        synchronized (uiLog) {
            uiLog.setLength(0);
            summaryNotes.clear();
            summaryCases.clear();
            livePassed = 0;
            liveFailed = 0;
            liveSkipped = 0;
            liveCrashed = 0;
            pendingFlush = false;
        }
        runStartMs = System.currentTimeMillis();
        setButtonEnabled(btnGpuProbe, false, ACCENT_BLUE);
        setButtonEnabled(btnFullQuick, false, BTN_SLATE);
        setButtonEnabled(btnShare, false, ACCENT_GREEN);
        setButtonEnabled(btnCopy, false, BTN_SLATE);
        statusBanner.setBackground(roundedBox(0xFF1E3A5F, 10));
        statusBanner.setText(gpuOnly
            ? "Running GPU Probe (Adreno + Mali)..."
            : "Running Full Quick suite (this takes a bit longer)...");
        logView.setText(gpuOnly
            ? "Starting fast GPU probe (adreno + mali)...\n"
            : "Starting full quick run...\n");

        new Thread(() -> {
            Engine.setLogListener(line -> handleLiveLine(line, gpuOnly));
            int failed = -1;
            Throwable error = null;
            try {
                if (!gpuOnly) {
                    if (!amberlithFolder.isDirectory() && !amberlithFolder.mkdirs()) {
                        throw new IOException("cannot make " + amberlithFolder);
                    }
                    File mode = new File(amberlithFolder, "mode");
                    try (FileOutputStream out = new FileOutputStream(mode)) {
                        out.write("quick\n".getBytes(StandardCharsets.UTF_8));
                    }
                }
                String device = deviceDescription();
                failed = gpuOnly
                    ? Engine.runGpuProbe(env, amberlithFolder.getPath(), getCacheDir().getPath(), device)
                    : Engine.run(env, amberlithFolder.getPath(), getCacheDir().getPath(), device);
            } catch (Throwable t) {
                error = t;
                Log.e("amberlith", "interactive run stopped: " + Outcome.describe(t), t);
            } finally {
                Engine.setLogListener(null);
            }
            long elapsedMs = System.currentTimeMillis() - runStartMs;
            File report = resolveLatestReport(amberlithFolder);
            String summary = buildSummaryText(gpuOnly, elapsedMs, report);
            int finalFailed = failed;
            Throwable finalError = error;
            runOnUiThread(() -> {
                running.set(false);
                lastReportFile = report;
                lastSummaryText = summary;
                flushUiLogNow();
                setButtonEnabled(btnGpuProbe, true, ACCENT_BLUE);
                setButtonEnabled(btnFullQuick, true, BTN_SLATE);
                setButtonEnabled(btnShare, report != null && report.isFile(), ACCENT_GREEN);
                setButtonEnabled(btnCopy, !summary.isEmpty(), BTN_SLATE);
                if (finalError != null || finalFailed < 0) {
                    statusBanner.setBackground(roundedBox(ACCENT_RED, 10));
                    statusBanner.setText("Probe failed: "
                        + (finalError != null ? Outcome.describe(finalError) : "engine returned -1"));
                } else {
                    int color = liveFailed > 0 || liveCrashed > 0 ? ACCENT_RED : ACCENT_GREEN;
                    statusBanner.setBackground(roundedBox(color, 10));
                    statusBanner.setText(String.format(Locale.ROOT,
                        "Done in %.1fs — %d passed, %d failed, %d skipped%s",
                        elapsedMs / 1000.0, livePassed, liveFailed, liveSkipped,
                        liveCrashed > 0 ? (", " + liveCrashed + " crashed") : ""));
                }
            });
        }, "amberlith-ui-run").start();
    }

    private void handleLiveLine(String line, boolean gpuOnly) {
        if (line == null || line.isEmpty()) return;
        String formatted = null;
        if (line.startsWith("{")) {
            try {
                JSONObject obj = new JSONObject(line);
                String type = obj.optString("type", "");
                if ("case".equals(type)) {
                    String suite = obj.optString("suite", "");
                    String name = obj.optString("name", "");
                    String res = obj.optString("result", "");
                    String detail = obj.optString("detail", "");
                    String reason = obj.optString("reason", "");
                    boolean isGpuSuite = "adreno".equals(suite) || "mali".equals(suite);
                    String tag = res.toUpperCase(Locale.ROOT);
                    String extra = "";
                    if ("skip".equals(res) && !detail.isEmpty()) {
                        extra = " (" + (reason.isEmpty() ? "" : reason + ": ") + detail + ")";
                    } else if ("fail".equals(res) && !detail.isEmpty()) {
                        extra = " (" + detail + ")";
                    }
                    String row = "[" + tag + "] " + suite + ": " + name + extra;
                    synchronized (uiLog) {
                        if ("pass".equals(res)) ++livePassed;
                        else if ("fail".equals(res)) ++liveFailed;
                        else if ("skip".equals(res)) ++liveSkipped;
                        else if ("crash".equals(res)) ++liveCrashed;
                        if (isGpuSuite || !"pass".equals(res)) {
                            summaryCases.add(row);
                        }
                    }
                    if (gpuOnly || isGpuSuite || !"pass".equals(res)) {
                        formatted = row;
                    }
                } else if ("note".equals(type)) {
                    String text = obj.optString("text", "");
                    boolean isGpuNote = text.startsWith("adreno.") || text.startsWith("mali.");
                    boolean isHeaderNote = text.startsWith("Amberlith ") || text.startsWith("device:");
                    if (isGpuNote && !text.startsWith("adreno.ahb.probe:") && !text.startsWith("mali.ahb.probe:")) {
                        synchronized (uiLog) {
                            summaryNotes.add(text);
                        }
                    }
                    if (gpuOnly || isGpuNote || isHeaderNote) {
                        formatted = "  " + text;
                    }
                } else if ("summary".equals(type)) {
                    synchronized (uiLog) {
                        livePassed = obj.optInt("passed", livePassed);
                        liveFailed = obj.optInt("failed", liveFailed);
                        liveSkipped = obj.optInt("skipped", liveSkipped);
                        liveCrashed = obj.optInt("crashed", liveCrashed);
                    }
                    formatted = String.format(Locale.ROOT,
                        "\n=== Summary: passed=%d failed=%d skipped=%d crashed=%d ===",
                        livePassed, liveFailed, liveSkipped, liveCrashed);
                }
            } catch (Throwable ignored) {
                if (gpuOnly) formatted = line;
            }
        } else if (line.startsWith("AMBERLITH DONE")) {
            formatted = line;
        }
        if (formatted == null) return;
        boolean schedule;
        synchronized (uiLog) {
            if (uiLog.length() > 64000) {
                uiLog.delete(0, uiLog.length() - 48000);
            }
            uiLog.append(formatted).append('\n');
            schedule = !pendingFlush;
            pendingFlush = true;
        }
        if (schedule) {
            runOnUiThread(this::flushUiLogNow);
        }
    }

    private void flushUiLogNow() {
        String text;
        int p, f, s;
        synchronized (uiLog) {
            pendingFlush = false;
            text = uiLog.toString();
            p = livePassed;
            f = liveFailed;
            s = liveSkipped;
        }
        logView.setText(text);
        if (running.get()) {
            statusBanner.setText(String.format(Locale.ROOT,
                "Running... (%d passed, %d failed, %d skipped)", p, f, s));
        }
        logScroll.post(() -> logScroll.fullScroll(View.FOCUS_DOWN));
    }

    private String buildSummaryText(boolean gpuOnly, long elapsedMs, File report) {
        StringBuilder sb = new StringBuilder();
        sb.append("Amberlith ").append(gpuOnly ? "GPU Probe" : "Full Quick").append(" Summary\n");
        sb.append("Device: ").append(deviceDescription()).append('\n');
        if (!quickGpuLine.isEmpty()) {
            sb.append("GPU: ").append(quickGpuLine).append('\n');
        }
        synchronized (uiLog) {
            sb.append(String.format(Locale.ROOT, "Result: passed=%d failed=%d skipped=%d crashed=%d (%.1fs)\n",
                livePassed, liveFailed, liveSkipped, liveCrashed, elapsedMs / 1000.0));
            if (!summaryCases.isEmpty()) {
                sb.append("\nCases:\n");
                for (String c : summaryCases) sb.append("  ").append(c).append('\n');
            }
            if (!summaryNotes.isEmpty()) {
                sb.append("\nGPU Details:\n");
                for (String n : summaryNotes) sb.append("  ").append(n).append('\n');
            }
        }
        if (report != null) {
            sb.append("\nReport: ").append(report.getName()).append(" (").append(report.length()).append(" bytes)\n");
        }
        return sb.toString();
    }

    private void copySummaryToClipboard() {
        if (lastSummaryText.isEmpty()) return;
        ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
        if (cm != null) {
            cm.setPrimaryClip(ClipData.newPlainText("Amberlith GPU Summary", lastSummaryText));
            Toast.makeText(this, "Summary copied to clipboard", Toast.LENGTH_SHORT).show();
        }
    }

    private void shareAndSaveReport() {
        File report = lastReportFile != null && lastReportFile.isFile()
            ? lastReportFile
            : resolveLatestReport(amberlithFolder);
        if (report == null || !report.isFile()) {
            Toast.makeText(this, "No report.jsonl found yet", Toast.LENGTH_SHORT).show();
            return;
        }
        String safeModel = Build.MODEL.replaceAll("[^A-Za-z0-9._-]+", "_");
        String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
        String displayName = "amberlith-" + safeModel + "-" + stamp + ".jsonl";

        String savedWhere = saveCopyToDownloads(report, displayName);
        if (savedWhere != null) {
            Toast.makeText(this, "Saved to " + savedWhere, Toast.LENGTH_LONG).show();
        }

        File runsDir = new File(amberlithFolder, "runs");
        Uri uri = ReportProvider.uriFor(runsDir, report, displayName);
        Intent share = new Intent(Intent.ACTION_SEND);
        if (uri != null) {
            share.setType("text/plain");
            share.putExtra(Intent.EXTRA_STREAM, uri);
            share.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            share.setClipData(ClipData.newUri(getContentResolver(), displayName, uri));
        } else {
            share.setType("text/plain");
        }
        share.putExtra(Intent.EXTRA_SUBJECT, "Amberlith GPU Probe - " + Build.MANUFACTURER + " " + Build.MODEL);
        if (!lastSummaryText.isEmpty()) {
            share.putExtra(Intent.EXTRA_TEXT, lastSummaryText);
        }
        try {
            startActivity(Intent.createChooser(share, "Share Amberlith GPU Report"));
        } catch (Throwable t) {
            Log.w("amberlith", "share intent failed: " + Outcome.describe(t));
            copySummaryToClipboard();
        }
    }

    private String saveCopyToDownloads(File report, String displayName) {
        try {
            if (Build.VERSION.SDK_INT >= 29) {
                ContentResolver cr = getContentResolver();
                ContentValues cv = new ContentValues();
                cv.put(MediaStore.Downloads.DISPLAY_NAME, displayName);
                cv.put(MediaStore.Downloads.MIME_TYPE, "text/plain");
                cv.put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/Amberlith");
                Uri item = cr.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, cv);
                if (item != null) {
                    try (FileInputStream in = new FileInputStream(report);
                         OutputStream out = cr.openOutputStream(item)) {
                        if (out != null) {
                            copyStream(in, out);
                            return "Downloads/Amberlith/" + displayName;
                        }
                    }
                }
            }
            File dl = getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS);
            if (dl != null && (dl.isDirectory() || dl.mkdirs())) {
                File dest = new File(dl, displayName);
                try (FileInputStream in = new FileInputStream(report);
                     FileOutputStream out = new FileOutputStream(dest)) {
                    copyStream(in, out);
                }
                return dest.getPath();
            }
        } catch (Throwable t) {
            Log.w("amberlith", "saving report copy failed: " + Outcome.describe(t));
        }
        return null;
    }

    private static void copyStream(FileInputStream in, OutputStream out) throws IOException {
        byte[] buf = new byte[8192];
        for (int n; (n = in.read(buf)) > 0;) out.write(buf, 0, n);
        out.flush();
    }

    private static File resolveLatestReport(File folder) {
        if (folder == null) return null;
        File lastRun = new File(folder, "last-run");
        if (!lastRun.isFile()) return null;
        try {
            String rel = readSmallText(lastRun, 512).trim();
            if (!rel.startsWith("runs/")) return null;
            File report = new File(new File(folder, rel), "report.jsonl");
            return report.isFile() ? report : null;
        } catch (IOException e) {
            return null;
        }
    }

    private static String readSmallText(File f, int maxBytes) throws IOException {
        StringBuilder sb = new StringBuilder();
        try (BufferedReader r = new BufferedReader(new InputStreamReader(new FileInputStream(f), StandardCharsets.UTF_8))) {
            char[] buf = new char[Math.min(maxBytes, 1024)];
            int total = 0;
            for (int n; (n = r.read(buf)) > 0;) {
                sb.append(buf, 0, n);
                total += n;
                if (total >= maxBytes) break;
            }
        }
        return sb.toString();
    }

    private static Map<String, String> parseKv(String raw) {
        Map<String, String> out = new LinkedHashMap<>();
        if (raw == null) return out;
        for (String part : raw.split(";")) {
            int eq = part.indexOf('=');
            if (eq > 0) {
                out.put(part.substring(0, eq).trim(), part.substring(eq + 1).trim());
            }
        }
        return out;
    }
}
