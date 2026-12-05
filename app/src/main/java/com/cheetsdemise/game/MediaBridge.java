package com.cheetsdemise.game;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.database.Cursor;
import android.net.Uri;
import android.os.Environment;
import android.os.ParcelFileDescriptor;
import android.os.StatFs;
import android.provider.MediaStore;

import java.io.OutputStream;
import java.util.HashMap;

/**
 * Writes photos and videos to shared storage through MediaStore, so they show up in the Quest's
 * Files app / gallery under Pictures/Cheets Demise and Movies/Cheets Demise.
 * Results are "OK:<path shown to the player>" or "ERR:<plain-English message>".
 */
public final class MediaBridge {
    static final String FOLDER = "Cheets Demise";
    private static final HashMap<String, Uri> pendingVideos = new HashMap<>();

    private static String friendly(Exception e, String what) {
        String m = String.valueOf(e.getMessage());
        if (m.contains("ENOSPC") || m.toLowerCase().contains("no space")) return "ERR:Storage is full. Free up space on your headset; your earlier photos and clips are safe.";
        return "ERR:Could not save the " + what + " (" + m + ")";
    }

    private static String displayName(ContentResolver cr, Uri uri, String fallback) {
        try (Cursor c = cr.query(uri, new String[]{MediaStore.MediaColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) return c.getString(0);
        } catch (Exception ignored) { }
        return fallback;
    }

    public static String savePhoto(Activity a, String name, byte[] jpeg) {
        ContentResolver cr = a.getContentResolver();
        ContentValues v = new ContentValues();
        v.put(MediaStore.MediaColumns.DISPLAY_NAME, name + ".jpg");
        v.put(MediaStore.MediaColumns.MIME_TYPE, "image/jpeg");
        v.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_PICTURES + "/" + FOLDER);
        v.put(MediaStore.MediaColumns.IS_PENDING, 1);
        Uri uri = null;
        try {
            uri = cr.insert(MediaStore.Images.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY), v);
            if (uri == null) return "ERR:Could not create the photo file.";
            try (OutputStream os = cr.openOutputStream(uri)) {
                if (os == null) throw new java.io.IOException("no output stream");
                os.write(jpeg);
                os.flush();
            }
            ContentValues done = new ContentValues();
            done.put(MediaStore.MediaColumns.IS_PENDING, 0);
            cr.update(uri, done, null, null);
            return "OK:" + Environment.DIRECTORY_PICTURES + "/" + FOLDER + "/" + displayName(cr, uri, name + ".jpg");
        } catch (Exception e) {
            if (uri != null) try { cr.delete(uri, null, null); } catch (Exception ignored) { }
            return friendly(e, "photo");
        }
    }

    /** Creates a pending video entry and returns a writable file descriptor for the native muxer (or -1). */
    public static int openVideo(Activity a, String name) {
        ContentResolver cr = a.getContentResolver();
        ContentValues v = new ContentValues();
        v.put(MediaStore.MediaColumns.DISPLAY_NAME, name + ".mp4");
        v.put(MediaStore.MediaColumns.MIME_TYPE, "video/mp4");
        v.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_MOVIES + "/" + FOLDER);
        v.put(MediaStore.MediaColumns.IS_PENDING, 1);
        try {
            Uri uri = cr.insert(MediaStore.Video.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY), v);
            if (uri == null) return -1;
            ParcelFileDescriptor pfd = cr.openFileDescriptor(uri, "rw");
            if (pfd == null) { cr.delete(uri, null, null); return -1; }
            synchronized (pendingVideos) { pendingVideos.put(name, uri); }
            return pfd.detachFd();   // native side owns and closes it
        } catch (Exception e) {
            return -1;
        }
    }

    /** Publishes (keep=true) or removes the pending video. */
    public static String finishVideo(Activity a, String name, boolean keep) {
        Uri uri; synchronized (pendingVideos) { uri = pendingVideos.remove(name); }
        if (uri == null) return "ERR:The clip could not be saved.";
        ContentResolver cr = a.getContentResolver();
        try {
            if (!keep) { cr.delete(uri, null, null); return "ERR:The clip could not be saved."; }
            ContentValues done = new ContentValues();
            done.put(MediaStore.MediaColumns.IS_PENDING, 0);
            cr.update(uri, done, null, null);
            return "OK:" + Environment.DIRECTORY_MOVIES + "/" + FOLDER + "/" + displayName(cr, uri, name + ".mp4");
        } catch (Exception e) {
            return friendly(e, "clip");
        }
    }

    public static long freeBytes() {
        try { return new StatFs(Environment.getExternalStorageDirectory().getPath()).getAvailableBytes(); }
        catch (Exception e) { return -1; }
    }
}
