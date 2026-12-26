package io.github.suzukamura.audiodedrm;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.media.MediaScannerConnection;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.MediaStore;
import android.provider.Settings;
import android.webkit.MimeTypeMap;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

/** Publish decrypted files into Download/addrm. */
public final class MediaStoreHelper {
    private static final String TARGET_SUBDIR = "addrm";

    private MediaStoreHelper() {
    }

    public static boolean ensurePermission(Context context) {
        if (Build.VERSION.SDK_INT >= 29) {
            return true; // MediaStore needs no broad storage permission.
        }
        if (context.checkSelfPermission(android.Manifest.permission.WRITE_EXTERNAL_STORAGE)
                == PackageManager.PERMISSION_GRANTED) {
            return true;
        }
        if (context instanceof Activity) {
            ((Activity) context).requestPermissions(
                    new String[]{android.Manifest.permission.WRITE_EXTERNAL_STORAGE}, 1001);
        } else {
            Intent intent = new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                    Uri.parse("package:" + context.getPackageName()));
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            context.startActivity(intent);
        }
        return false;
    }

    public static String publishFile(Context context, String sourcePath, String displayName) {
        try {
            String mime = mimeType(displayName);
            if (Build.VERSION.SDK_INT >= 29) {
                return publishWithMediaStore(context, sourcePath, displayName, mime);
            }
            return publishLegacy(context, sourcePath, displayName, mime);
        } catch (Exception exception) {
            return null;
        }
    }

    private static String publishWithMediaStore(Context context, String sourcePath,
                                                String displayName, String mime) throws Exception {
        ContentResolver resolver = context.getContentResolver();
        ContentValues values = new ContentValues();
        values.put(MediaStore.MediaColumns.DISPLAY_NAME, displayName);
        values.put(MediaStore.MediaColumns.MIME_TYPE, mime);
        values.put(MediaStore.MediaColumns.RELATIVE_PATH,
                Environment.DIRECTORY_DOWNLOADS + "/" + TARGET_SUBDIR);
        values.put(MediaStore.MediaColumns.IS_PENDING, 1);

        Uri uri = resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values);
        if (uri == null) {
            return null;
        }
        try {
            try (InputStream input = new FileInputStream(sourcePath);
                 OutputStream output = resolver.openOutputStream(uri)) {
                if (output == null) {
                    throw new IllegalStateException("openOutputStream returned null");
                }
                copy(input, output);
            }
            ContentValues done = new ContentValues();
            done.put(MediaStore.MediaColumns.IS_PENDING, 0);
            resolver.update(uri, done, null, null);
            return uri.toString();
        } catch (Exception exception) {
            try {
                resolver.delete(uri, null, null);
            } catch (Exception ignored) {
                // Best effort cleanup.
            }
            throw exception;
        }
    }

    private static String publishLegacy(Context context, String sourcePath,
                                        String displayName, String mime) throws Exception {
        if (context.checkSelfPermission(android.Manifest.permission.WRITE_EXTERNAL_STORAGE)
                != PackageManager.PERMISSION_GRANTED) {
            return null;
        }
        File directory = new File(
                Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS),
                TARGET_SUBDIR);
        if (!directory.exists() && !directory.mkdirs()) {
            return null;
        }
        File destination = uniqueFile(directory, displayName);
        try (InputStream input = new FileInputStream(sourcePath);
             OutputStream output = new FileOutputStream(destination)) {
            copy(input, output);
        }
        MediaScannerConnection.scanFile(context,
                new String[]{destination.getAbsolutePath()}, new String[]{mime}, null);
        return destination.getAbsolutePath();
    }

    private static File uniqueFile(File directory, String name) {
        String safe = new File(name).getName();
        if (safe.isEmpty() || safe.equals(".") || safe.equals("..")) {
            safe = "audio";
        }
        File candidate = new File(directory, safe);
        if (!candidate.exists()) {
            return candidate;
        }
        int dot = safe.lastIndexOf('.');
        String stem = dot > 0 ? safe.substring(0, dot) : safe;
        String extension = dot > 0 ? safe.substring(dot) : "";
        for (int i = 2; ; ++i) {
            candidate = new File(directory, stem + "-" + i + extension);
            if (!candidate.exists()) {
                return candidate;
            }
        }
    }

    private static String mimeType(String name) {
        int dot = name.lastIndexOf('.');
        if (dot >= 0) {
            String extension = name.substring(dot + 1).toLowerCase();
            String mime = MimeTypeMap.getSingleton().getMimeTypeFromExtension(extension);
            if (mime != null) {
                return mime;
            }
        }
        return "application/octet-stream";
    }

    private static void copy(InputStream input, OutputStream output) throws Exception {
        byte[] buffer = new byte[64 * 1024];
        int read;
        while ((read = input.read(buffer)) != -1) {
            output.write(buffer, 0, read);
        }
        output.flush();
    }
}
