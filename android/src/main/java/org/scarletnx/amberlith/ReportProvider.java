// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
package org.scarletnx.amberlith;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;

/**
 * Minimal read-only ContentProvider that shares Amberlith's report.jsonl files through Intent.ACTION_SEND without
 * requiring AndroidX FileProvider. Strictly restricted to files under the app's external amberlith/runs/ directory.
 */
public final class ReportProvider extends ContentProvider {
    static final String AUTHORITY = "org.scarletnx.amberlith.reportprovider";

    static Uri uriFor(File runsDir, File reportFile, String displayName) {
        try {
            String base = runsDir.getCanonicalPath();
            String target = reportFile.getCanonicalPath();
            if (!target.startsWith(base + File.separator)) return null;
            String rel = target.substring(base.length() + 1);
            return new Uri.Builder()
                .scheme("content")
                .authority(AUTHORITY)
                .appendEncodedPath(Uri.encode(rel, "/"))
                .appendQueryParameter("name", displayName)
                .build();
        } catch (IOException e) {
            return null;
        }
    }

    private File resolve(Uri uri) throws FileNotFoundException {
        Context ctx = getContext();
        if (ctx == null || uri == null) throw new FileNotFoundException("no context");
        File ext = ctx.getExternalFilesDir(null);
        if (ext == null) throw new FileNotFoundException("no external files dir");
        File runsDir = new File(new File(ext, "amberlith"), "runs");
        String path = uri.getPath();
        if (path == null || path.length() <= 1) throw new FileNotFoundException("empty path");
        String rel = path.startsWith("/") ? path.substring(1) : path;
        File target = new File(runsDir, rel);
        try {
            String baseCanon = runsDir.getCanonicalPath();
            String targetCanon = target.getCanonicalPath();
            if (!targetCanon.startsWith(baseCanon + File.separator) || !target.isFile()) {
                throw new FileNotFoundException("refused path: " + rel);
            }
            return target;
        } catch (IOException e) {
            throw new FileNotFoundException(e.getMessage());
        }
    }

    @Override public boolean onCreate() {
        return true;
    }

    @Override public Cursor query(Uri uri, String[] projection, String selection, String[] selectionArgs, String sortOrder) {
        try {
            File f = resolve(uri);
            String name = uri.getQueryParameter("name");
            if (name == null || name.isEmpty()) name = f.getName();
            String[] cols = projection != null ? projection
                : new String[] {OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE};
            MatrixCursor cursor = new MatrixCursor(cols, 1);
            Object[] row = new Object[cols.length];
            for (int i = 0; i < cols.length; ++i) {
                if (OpenableColumns.DISPLAY_NAME.equals(cols[i])) row[i] = name;
                else if (OpenableColumns.SIZE.equals(cols[i])) row[i] = f.length();
            }
            cursor.addRow(row);
            return cursor;
        } catch (FileNotFoundException e) {
            return null;
        }
    }

    @Override public String getType(Uri uri) {
        return "text/plain";
    }

    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (mode != null && !mode.equals("r")) {
            throw new FileNotFoundException("read-only provider");
        }
        return ParcelFileDescriptor.open(resolve(uri), ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override public Uri insert(Uri uri, ContentValues values) {
        throw new UnsupportedOperationException("read-only");
    }

    @Override public int delete(Uri uri, String selection, String[] selectionArgs) {
        throw new UnsupportedOperationException("read-only");
    }

    @Override public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) {
        throw new UnsupportedOperationException("read-only");
    }
}
