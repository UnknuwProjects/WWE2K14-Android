// wwe2k14 Android port (Session 71, ANDROID_PLAN F7; Jarrod 2026-10-28: "App folder + export/import"): the save folder
// to and from a .zip. Plain Java (java.util.zip), so tools/android/touch_preview/SaveZipTest.java checks it on the PC.
// The folder's cache\ (pipeline caches, rebuilt by the game) is left out of exports; cache_partition\ (match replays)
// stays in. An import goes into a fresh folder first and replaces the save only when the whole .zip unpacked; the old
// save is set aside as <save>.before_import under the one backup rule (src/launcher_mobile/save_backups.h): each kind
// keeps the newest two (<name> and <name>_old), the oldest of the same kind is removed only while a new backup of that
// kind is made, and every step is journaled in save_backups.txt beside the save. Nothing is pruned at start-up, so a
// backup from an older version stays until its own kind rotates.
package com.unknuw.wwe2k14.unofficial;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

public final class SaveZip {
    private SaveZip() {}

    /** The string for the player's language (UserFolder.pick's shape, kept local: this class stays plain Java with no Android types). */
    private static String pick(boolean indonesian, String en, String id) { return indonesian ? id : en; }

    /** Writes `dir` (without cache/) as a .zip; returns the number of files (English errors). */
    public static int export(File dir, OutputStream out) throws IOException {
        return export(dir, out, false);
    }

    /** As export, with the player's language for the error shown. */
    public static int export(File dir, OutputStream out, boolean indonesian) throws IOException {
        int[] count = {0};
        try (ZipOutputStream z = new ZipOutputStream(out)) {
            add(z, dir, "", count);
        }
        return count[0];
    }

    private static void add(ZipOutputStream z, File f, String rel, int[] count) throws IOException {
        if (f.isDirectory()) {
            if (rel.equals("cache/")) return;
            File[] kids = f.listFiles();
            if (kids == null) return;
            for (File k : kids) add(z, k, rel + k.getName() + (k.isDirectory() ? "/" : ""), count);
            return;
        }
        z.putNextEntry(new ZipEntry(rel));
        try (InputStream in = new FileInputStream(f)) {
            copy(in, z);
        }
        z.closeEntry();
        count[0]++;
    }

    /** Replaces `dir` with the .zip's contents; returns the number of files. Throws (leaving `dir` alone) when the
     *  .zip is unreadable, empty or names a path outside the folder (English errors). */
    public static int importTo(InputStream in, File dir) throws IOException {
        return importTo(in, dir, false);
    }

    /** As importTo, with the player's language for the error shown. */
    public static int importTo(InputStream in, File dir, boolean indonesian) throws IOException {
        File parent = dir.getCanonicalFile().getParentFile();
        File tmp = new File(parent, dir.getName() + ".import_tmp");
        deleteTree(tmp);
        if (!tmp.mkdirs()) throw new IOException(pick(indonesian, "cannot make ", "tidak bisa membuat ") + tmp);
        String root = tmp.getCanonicalPath() + File.separator;
        int count = 0;
        try (ZipInputStream z = new ZipInputStream(in)) {
            for (ZipEntry e; (e = z.getNextEntry()) != null; ) {
                File out = new File(tmp, e.getName()).getCanonicalFile();
                if (!out.getPath().startsWith(root)) throw new IOException(pick(indonesian, "bad path in the .zip: ", "jalur yang salah di dalam .zip: ") + e.getName());
                if (e.isDirectory()) { out.mkdirs(); continue; }
                out.getParentFile().mkdirs();
                try (OutputStream o = new FileOutputStream(out)) {
                    copy(z, o);
                }
                count++;
            }
        } catch (IOException ex) {
            deleteTree(tmp);
            throw ex;
        }
        if (count == 0) {
            deleteTree(tmp);
            throw new IOException(pick(indonesian, "the .zip holds no files", ".zip ini tidak berisi file"));
        }
        File backup = new File(parent, dir.getName() + ".before_import");
        File older = new File(parent, dir.getName() + ".before_import_old");
        if (backup.exists()) {
            if (older.exists()) {
                deleteTree(older);
                if (!older.exists()) journal(parent, "removed oldest", older.getName());
            }
            if (!backup.renameTo(older)) { deleteTree(tmp); throw new IOException(pick(indonesian, "cannot move the old save aside", "tidak bisa memindahkan data simpanan lama ke samping")); }
            journal(parent, "kept as older", older.getName());
        }
        if (dir.exists() && !dir.renameTo(backup)) { deleteTree(tmp); throw new IOException(pick(indonesian, "cannot move the old save aside", "tidak bisa memindahkan data simpanan lama ke samping")); }
        if (!tmp.renameTo(dir)) {
            backup.renameTo(dir);
            throw new IOException(pick(indonesian, "cannot put the imported save in place", "tidak bisa menaruh data simpanan hasil impor pada tempatnya"));
        }
        if (backup.exists()) journal(parent, "kept", backup.getName());
        // The game's caches stay with the game, not the save: bring the current ones back when the import had none
        // (the same carry-over a snapshot restore does).
        for (String keep : new String[] {"cache", "cache_partition"}) {
            File oldCache = new File(backup, keep), newCache = new File(dir, keep);
            if (oldCache.isDirectory() && !newCache.exists()) oldCache.renameTo(newCache);
        }
        return count;
    }

    /** One save_backups.txt line beside the save, the journal save_backups.h describes. Best effort. */
    private static void journal(File parent, String action, String name) {
        try (OutputStream o = new FileOutputStream(new File(parent, "save_backups.txt"), true)) {
            String stamp = new java.text.SimpleDateFormat("yyyy-MM-dd HH:mm", java.util.Locale.ROOT)
                    .format(new java.util.Date());
            o.write((stamp + " " + action + " " + name + "\n").getBytes(java.nio.charset.StandardCharsets.UTF_8));
        } catch (IOException ignored) {
            // A journal that cannot be written never blocks the backup it describes.
        }
    }

    static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] buf = new byte[1 << 16];
        for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
    }

    static void deleteTree(File f) {
        if (!f.exists()) return;
        File[] kids = f.isDirectory() ? f.listFiles() : null;
        if (kids != null) for (File k : kids) deleteTree(k);
        f.delete();
    }
}
