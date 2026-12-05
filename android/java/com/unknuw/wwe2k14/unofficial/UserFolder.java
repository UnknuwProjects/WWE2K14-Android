// wwe2k14 Android port (storage move; the S113 ANDSTORE folder the player could choose is folded into one home):
// THE one place that decides where the player's own files live. One root, on the phone's own storage:
//   - Environment.getExternalStorageDirectory()/WWE 2K14 (0/WWE2K14) by default, or a folder the player picked (rootFor),
//     which is still honored as an override. The working folder and the player-data folder are the same resolved root
//     (UserFolder.homeDir): the old split between the app's own folder and a shared folder is gone.
//   - under that root: .launcher/ (the choice, the move journal, the migration journal and marker), logs/, update/, saves/
//     (the game saves; --user_data_root) with saves/cache/ (the shader and pipeline caches; --cache_root; never moved),
//     mods/, dlc/, game/ (default.xex, pac/, movies/, sound/), screenshots/, logos/, trons/ (+ trons_pending.txt),
//     touch_layout.txt, launcher_settings.json, args.txt, viewer_args.txt, the viewer launch token, precompile_return.txt,
//     driver_trial, driver_ask, rung.txt, save_snapshots/, cases/.
// The drivers folder is NOT here: player-imported drivers stay in getFilesDir()/drivers/ (internal storage), because external
// storage is mounted noexec and a .so there cannot load. Nothing in this file puts a driver pack under the new root.
// The native code opens files by path, so a folder on shared storage needs "All files access" (MANAGE_EXTERNAL_STORAGE,
// Android 11+; WRITE_EXTERNAL_STORAGE on Android 9 / 10).
// Readers: LauncherActivity.jUserFolder (the phone launcher, mobile_main.cpp SaveDir / ModsDir / DlcDir / UsbGameDir) and
// GameActivity (addGameArgs: the game's --user_data_root, --cache_root and --wwe2k14_photo_dir).
// The choice: user_folder.txt in .launcher/ inside the DEFAULT root (a fixed path, always findable; one line: "default" or the
// picked folder's path). A move that has not finished: user_folder_move.txt beside it (its target, the items it took on, then
// the originals to delete once the choice is written), finished by the next launcher start (LauncherActivity.onCreate) if the
// app was killed. Phones on the old layout are moved over once by migrateIfNeeded (see there): the legacy app folder and the
// old Download/WWE 2K14, newer wins per file, nothing deleted until its destination copy is verified.
package com.unknuw.wwe2k14.unofficial;

import android.Manifest;
import android.content.Context;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.provider.DocumentsContract;
import android.util.Log;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

final class UserFolder {
    private static final String TAG = "wwe2k14";
    static final String DEFAULT = "default";
    private static final String CHOICE_FILE = "user_folder.txt", MOVE_FILE = "user_folder_move.txt",
            MIGRATION_FILE = "migration.txt", MIGRATED = "migrated", STAGING = ".moving";
    private static final int MIGRATION_VERSION = 2;
    // (S113 review, main session decision 6) A shared files folder is always one of ours: named WWE 2K14, with this marker in it.
    private static final String ROOT_NAME = "WWE 2K14", MARKER = ".wwe2k14-root";
    private static final String STATE_DIR = ".launcher";
    // The journal's lines after its first (the target): an item this move took on, an original to delete once the choice is written.
    private static final String ITEM = "item ", DELETE = "delete ";
    // Each of the player's items: the same name on both sides of a move now (the old app-folder names live in OLD_ITEMS, for the
    // migration only). "logos" stays one of the items (S113 ANDLOGO: 2K14_LOGO<N>.<ext>, each imported logo's picked file).
    private static final String[][] ITEMS = {
        {"saves", "saves"},
        {"mods", "mods"},
        {"dlc", "dlc"},
        {"game", "game"},
        {"screenshots", "screenshots"},
        {"logos", "logos"},
    };
    // The same items as they were named in the app's own folder before the storage move: the save in .local/share/wwe2k14 (the SDK's
    // default user folder) and the photos in "WWE 2K14" (photo mode's default). Only the migration reads these names.
    private static final String[][] OLD_ITEMS = {
        {".local/share/wwe2k14", "saves"},
        {"mods", "mods"},
        {"dlc", "dlc"},
        {"game", "game"},
        {"WWE 2K14", "screenshots"},
        {"logos", "logos"},
    };
    private static final int SAVES = 0, PHOTOS = 4;
    // The shader / pipeline caches: the SDK keeps them in <save folder>/cache; they live in <root>/saves/cache now (addGameArgs passes
    // --cache_root there), so a move never carries them and the shader precompile's stamp stays true.
    private static final String CACHE = "cache";
    // A merge's outcome: done, or put off until the next start (a source that cannot be read, a copy that did not verify, or not
    // enough free storage for the copy).
    private static final int MERGE_OK = 0, MERGE_DEFER = 1, MERGE_NOSPACE = 2;

    interface Progress { void at(long done, long total); }

    static final class Result {
        final boolean ok;
        final String message;
        Result(boolean ok, String message) { this.ok = ok; this.message = message; }
    }

    // The launcher's language (mobile_settings.h kLanguages): INDONESIAN is 16, and the native launcher saves
    // launcher_settings.json the moment the player picks it (mobile_main.cpp), so reading the same file here
    // always sees the current choice. No new channel: Java reads the file the native side already owns.
    static final int LANGUAGE_INDONESIAN = 16;

    /** True when the player picked INDONESIAN in the launcher; false (English) when the file is missing or unreadable. */
    static boolean isIndonesian(Context c) {
        try {
            File f = new File(homeDir(c), "launcher_settings.json");
            if (!f.isFile()) return false;
            String s = new String(java.nio.file.Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
            int k = s.indexOf("\"language\"");
            if (k < 0) return false;
            int colon = s.indexOf(':', k + 10);
            if (colon < 0) return false;
            int i = colon + 1;
            while (i < s.length() && (s.charAt(i) == ' ' || s.charAt(i) == '\t' || s.charAt(i) == '\n' || s.charAt(i) == '\r')) i++;
            int j = i;
            while (j < s.length() && Character.isDigit(s.charAt(j))) j++;
            if (j == i) return false;
            return Integer.parseInt(s.substring(i, j)) == LANGUAGE_INDONESIAN;
        } catch (Exception e) {
            return false;
        }
    }

    /** The string for the player's language: the Indonesian one when the launcher's language is INDONESIAN, else the English original. */
    static String pick(boolean indonesian, String en, String id) { return indonesian ? id : en; }

    private UserFolder() {}

    /** The folder offered first: WWE 2K14 on the phone's own storage (0/WWE2K14). */
    static File defaultDir() {
        return new File(Environment.getExternalStorageDirectory(), ROOT_NAME);
    }

    /** The old default (Download/WWE 2K14): a migration source only, never the home anymore. */
    private static File oldDownloadDir() {
        return new File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS), ROOT_NAME);
    }

    /** The state folder: .launcher/ inside the default root, so the choice is always findable however the home moved. */
    static File stateDir() {
        return new File(defaultDir(), STATE_DIR);
    }

    /** The app's own folder before the storage move: only the migration reads it (the old choice, journal and files). */
    private static File legacyAppDir(Context c) {
        File f = c.getExternalFilesDir(null);
        return f != null ? f : c.getFilesDir();
    }

    /**
     * (S113 review, main session decision 6) The files folder for a folder the player picked: never the picked folder itself (its own
     * game / mods / saves / dlc / screenshots folders, Pictures' or DCIM's Screenshots among them, would be merged into and carried away
     * by a later move back to the default) but a WWE 2K14 folder made inside it, as the default is; the picked folder itself only
     * when it already is a files folder of ours (it holds the marker).
     */
    static File rootFor(File picked) {
        if (picked == null) return null;
        return new File(picked, MARKER).isFile() ? picked : new File(picked, ROOT_NAME);
    }

    /**
     * True when the folder holds game files at its top level: the disc image, the executable, or the data folder.
     * A files home never is one - it holds the player's saves, mods and DLC, with the game files under game/.
     */
    private static boolean isGameFolder(File f) {
        if (f == null || !f.isDirectory()) return false;
        if (new File(f, "default.xex").isFile() || new File(f, "pac").isDirectory()) return true;
        File[] kids = f.listFiles();
        if (kids == null) return false;
        for (File kid : kids) {
            String n = kid.getName().toLowerCase(java.util.Locale.ROOT);
            if (kid.isFile() && (n.endsWith(".iso") || n.endsWith(".xex"))) return true;
        }
        return false;
    }

    /** A game file at a merge source's top level: the disc image, the executable, or the data folder. Never moved. */
    private static boolean isGameFile(File kid) {
        if (kid.isDirectory()) return kid.getName().equals("pac");
        String n = kid.getName().toLowerCase(java.util.Locale.ROOT);
        return n.equals("default.xex") || n.endsWith(".iso") || n.endsWith(".xex");
    }

    /** null = never chosen; "default"; or a picked folder's path. Read from the state folder (migrateIfNeeded re-homes the old one). */
    static String choice(Context c) { return readLine(new File(stateDir(), CHOICE_FILE)); }

    /** The target of a move that has not finished ("default" = back to the default folder), or null. */
    static String moving(Context c) { return readLine(new File(stateDir(), MOVE_FILE)); }

    /** May the app open files by path in shared storage? */
    static boolean allowed(Context c) {
        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager();
        return c.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    private static boolean isShared(String choice) { return choice != null && !choice.equals(DEFAULT); }

    /** The one root: the default folder, or the folder the player picked. Runs the storage migration first. */
    static File homeDir(Context c) {
        migrateIfNeeded(c);
        String ch = choice(c);
        return isShared(ch) ? new File(ch) : defaultDir();
    }

    /** The folder that holds mods/, dlc/ and game/. */
    static File root(Context c) { return homeDir(c); }

    private static File item(File root, boolean shared, int k) { return new File(root, ITEMS[k][shared ? 1 : 0]); }

    static File saves(Context c) { return new File(homeDir(c), ITEMS[SAVES][1]); }
    static File photos(Context c) { return new File(homeDir(c), ITEMS[PHOTOS][1]); }
    static File cache(Context c) { return new File(saves(c), CACHE); }

    /** "unasked", "default", "shared" (a picked folder), "moving" (a move has not finished) or "lost" (the picked folder or All files access is gone). */
    static String state(Context c) {
        migrateIfNeeded(c);
        if (moving(c) != null) return "moving";
        String ch = choice(c);
        if (ch == null) return "unasked";
        if (!isShared(ch)) return DEFAULT;
        File r = new File(ch);
        return allowed(c) && r.isDirectory() && r.canWrite() ? "shared" : "lost";
    }

    /**
     * Every game run (GameActivity): the game's save folder, its caches and photo mode's folder. A run that names its own save
     * (the launcher's diagnostics: a save of their own) keeps the SDK's defaults beside it, as before.
     */
    static void addGameArgs(Context c, List<String> list) {
        if (has(list, "--user_data_root=")) return;
        list.add("--user_data_root=" + saves(c).getAbsolutePath());
        if (!has(list, "--cache_root=")) list.add("--cache_root=" + cache(c).getAbsolutePath());
        if (!has(list, "--wwe2k14_photo_dir=")) list.add("--wwe2k14_photo_dir=" + photos(c).getAbsolutePath());
    }

    private static boolean has(List<String> list, String prefix) {
        for (String a : list) if (a.startsWith(prefix)) return true;
        return false;
    }

    /**
     * The system folder picker's answer (ACTION_OPEN_DOCUMENT_TREE) as a path: the phone's own storage ("primary:WWE2K14") or an
     * SD card ("1234-ABCD:Games"). null = a place with no path (a cloud or app provider). The files folder in it is rootFor's.
     */
    static File fromTree(Context c, Uri tree) {
        if (tree == null || !"com.android.externalstorage.documents".equals(tree.getAuthority())) return null;
        String id;
        try {
            id = DocumentsContract.getTreeDocumentId(tree);
        } catch (Exception e) {
            return null;
        }
        int colon = id == null ? -1 : id.indexOf(':');
        if (colon < 0) return null;
        String vol = id.substring(0, colon), rel = id.substring(colon + 1);
        File base = null;
        if (vol.equals("primary")) base = Environment.getExternalStorageDirectory();
        else if (vol.equals("home")) base = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOCUMENTS);
        else {
            if (Build.VERSION.SDK_INT >= 30) {
                StorageManager sm = c.getSystemService(StorageManager.class);
                if (sm != null)
                    for (StorageVolume v : sm.getStorageVolumes())
                        if (vol.equalsIgnoreCase(v.getUuid()) && v.getDirectory() != null) base = v.getDirectory();
            }
            if (base == null) base = new File("/storage/" + vol);
        }
        return rel.isEmpty() ? base : new File(base, rel);
    }

    /**
     * Moves the player's files out of the old layout (the app's own folder, and the old Download/WWE 2K14) into the one root, once.
     * Trigger: the first homeDir() call (the marker is the fast path: it exists, return at once) and an explicit call at the top of
     * each activity's onCreate. Idempotent: every later start finds the marker and does nothing, and a run cut short leaves no marker,
     * so the next start picks up where it stopped. Sources: the legacy app folder and the old Download folder when they exist.
     * A picked folder is preserved, not moved: only the working files (launcher settings, logs, and the rest of the app folder that is
     * not a player item) move then, into that folder, and the choice is re-homed to the state folder. An old "app" choice, and a choice
     * naming the old Download folder, both become "default". A root the first migration adopted that turns out to be a game folder
     * (the disc image, the executable, or the data folder at its top level) is re-homed once, to the default folder: only the app's
     * own files move, the game files stay where they are. The repair runs a single time (the marker's version says so); a game
     * folder picked after that is the player's own pick and stays.
     * Merge rule (unlike a user move, which never merges): per file, newer wins by lastModified, then size; equal size and mtime means
     * already moved. A newer destination is kept and the source copy dropped (logged); a newer source overwrites it. No source file is
     * deleted until its destination copy is verified (size and mtime match, or a newer destination was kept). Renames where the storage
     * allows, else copies (free space checked first: the copy's size plus 64 MB headroom). The shader cache never moves: after a
     * successful migration its old copy is deleted (the new root's cache is rebuilt by the shader precompile), so nothing of ours
     * stays in the old app folder. An old move journal in the app's folder is folded first: committed (its target is the choice), its
     * DELETE lines name originals to delete now; otherwise its target is one more merge source, and its ITEM lines mark the content
     * that already arrived there. A source that exists but cannot be read (no All files access for Download) is deferred, not forced:
     * what is readable still moves, no marker is written, and the next start retries it. A fresh install has no old locations, so the
     * marker is written at once and the choice stays unset ("unasked"). Returns true when the migration is done (or was already done).
     */
    static synchronized boolean migrateIfNeeded(Context c) {
        File state = stateDir();
        File marker = new File(state, MIGRATED);
        if (marker.isFile()) {
            // Already on this migration: nothing to do. A game folder picked after the repair is the player's
            // own pick, so it stays - only a root the old migration adopted gets re-homed (below).
            if (String.valueOf(MIGRATION_VERSION).equals(readLine(marker))) return true;
            String picked = readLine(new File(state, CHOICE_FILE));
            if (picked == null || !isGameFolder(new File(picked))) return true;
        }
        if (!state.isDirectory() && !state.mkdirs()) {
            Log.w(TAG, "user folder: cannot make " + state + ": the move of your files waits for the next start");
            return false;
        }
        File app = legacyAppDir(c);
        File download = oldDownloadDir();
        List<String> journal = new ArrayList<>();
        journal.add("migration " + MIGRATION_VERSION);
        // The choice, re-homed: the old "app" (and the old Download folder) is the default now; a folder the player picked is kept.
        String ch = readLine(new File(state, CHOICE_FILE));
        if (ch == null) {
            String old = readLine(new File(app, CHOICE_FILE));
            if (old != null) {
                ch = "app".equals(old) || sameFile(new File(old), download) ? DEFAULT : old;
                if (!writeLine(new File(state, CHOICE_FILE), ch)) {
                    Log.w(TAG, "user folder: cannot write the choice in " + state + ": migration waits for the next start");
                    return false;
                }
            }
        }
        File dest = isShared(ch) ? new File(ch) : defaultDir();
        if (!dest.isDirectory() && !dest.mkdirs()) {
            Log.w(TAG, "user folder: cannot make " + dest + ": migration waits for the next start");
            return false;
        }
        journal.add("choice " + (ch == null ? "unasked" : ch));
        journal.add("root " + dest.getAbsolutePath());
        // A root the first migration adopted that is a game folder, not a files home (the disc image or the
        // executable at its top level): the files move to the default folder instead, and only the app's own
        // files move - the game files stay where they are (mergeSource skips them).
        File repairSource = null;
        if (isGameFolder(dest)) {
            repairSource = dest;
            ch = DEFAULT;
            dest = defaultDir();
            if (!dest.isDirectory() && !dest.mkdirs()) {
                Log.w(TAG, "user folder: cannot make " + dest + ": migration waits for the next start");
                return false;
            }
            journal.add("the old root is a game folder: re-homed to " + dest.getAbsolutePath());
        }
        // An old move journal in the app's folder: fold it in first. Committed (its target is the choice): its originals are deleted
        // now; otherwise its target is one more merge source, and the items it lists already arrived there.
        Set<Integer> arrived = new HashSet<>();
        File extra = null;
        List<String> oldJournal = readLines(new File(app, MOVE_FILE));
        String oldChoice = readLine(new File(app, CHOICE_FILE));
        if (!oldJournal.isEmpty()) {
            String oldTarget = oldJournal.get(0);
            if (oldTarget.equals(oldChoice)) {
                int n = 0;
                for (String l : oldJournal)
                    if (l.startsWith(DELETE)) {
                        deleteTree(new File(l.substring(DELETE.length())));
                        n++;
                    }
                new File(app, MOVE_FILE).delete();
                journal.add("folded committed move journal (" + n + " original(s) deleted)");
                Log.i(TAG, "user folder: an old move's clean-up finished during migration (" + n + " original(s) deleted)");
            } else {
                extra = "app".equals(oldTarget) ? app : new File(oldTarget);
                for (String l : oldJournal)
                    if (l.startsWith(ITEM)) {
                        try {
                            arrived.add(Integer.parseInt(l.substring(ITEM.length()).trim()));
                        } catch (NumberFormatException ignored) {
                            // a hand-edited journal line: the target is still a source, the item just is not marked arrived
                        }
                    }
                journal.add("folded uncommitted move journal: " + oldTarget + " is one more source (arrived: " + arrived + ")");
            }
        }
        // The sources, each merged newer-wins: the app's folder (old names), the old Download folder, the old move's target.
        // (The merge never refuses: a newer destination is kept, so "arrived" only records which of the old target's content is ours.)
        int r = repairSource != null ? mergeSource(repairSource, dest, ITEMS, journal) : MERGE_OK;
        if (r == MERGE_OK) r = mergeSource(app, dest, OLD_ITEMS, journal);
        if (r == MERGE_OK) r = mergeSource(download, dest, ITEMS, journal);
        if (r == MERGE_OK && extra != null && !sameFile(extra, app)) r = mergeSource(extra, dest, ITEMS, journal);
        boolean deferred = r != MERGE_OK;
        if (r == MERGE_NOSPACE) {
            journal.add("deferred: not enough free storage for the copy");
            Log.w(TAG, "user folder: migration waits for the next start: not enough free storage for the copy");
        }
        if (!deferred) {
            new File(app, MOVE_FILE).delete();  // the old journal is folded; the choice lives in the state folder now
            new File(app, CHOICE_FILE).delete();
            // The old shader cache is never read again (the new root's cache is rebuilt by the shader precompile), so it is
            // deleted with the move: nothing of ours stays in the old app folder.
            File oldSave = new File(app, OLD_ITEMS[SAVES][0]);
            deleteTree(new File(oldSave, CACHE));
            deleteEmptyDirs(oldSave);
            // The root is a files folder of ours now: the marker says so (rootFor, and a later pick of this folder).
            try (OutputStream o = new FileOutputStream(new File(dest, MARKER))) {
                o.write("WWE 2K14 files folder (the app's saves, mods, DLC, game folder, screenshots)\n"
                        .getBytes(StandardCharsets.UTF_8));
            } catch (IOException e) {
                Log.w(TAG, "user folder: cannot write the marker in " + dest, e);
            }
            if (repairSource != null) {
                // The old root is a game folder again, not a files home: drop its marker, so picking it later
                // makes a WWE 2K14 folder inside it instead of adopting it. The choice is written last, after
                // the merges, so a state folder copied in with the old root cannot put the old choice back.
                if (!sameFile(repairSource, dest)) new File(repairSource, MARKER).delete();
                if (!writeLine(new File(state, CHOICE_FILE), DEFAULT)) {
                    Log.w(TAG, "user folder: cannot write the choice in " + state + ": migration waits for the next start");
                    return false;
                }
                journal.add("re-homed to the default folder (" + dest.getAbsolutePath() + ")");
            }
            journal.add("done");
        } else {
            journal.add("deferred: will retry at the next start");
        }
        writeLines(new File(state, MIGRATION_FILE), journal);
        if (deferred) return false;
        if (!writeLine(marker, String.valueOf(MIGRATION_VERSION))) {
            Log.w(TAG, "user folder: cannot write the marker in " + state + ": migration waits for the next start");
            return false;
        }
        Log.i(TAG, "user folder: moved into " + dest + " (choice " + (ch == null ? "unasked" : ch) + ")");
        return true;
    }

    // One merge source: the player's items under their names in that source, then every other top-level entry (the working files:
    // launcher settings, logs, and the rest) except the choice, the old journal, the marker, the game files, and stopped copies.
    // A source that is not
    // there is nothing to do; one that is there but cannot be read defers the whole migration (its files stay put for the next start).
    // The destination is never inside a source (merging would chase its own tail), and never the source itself.
    private static int mergeSource(File srcRoot, File dest, String[][] mapping, List<String> journal) {
        if (!srcRoot.exists()) return MERGE_OK;
        if (!srcRoot.isDirectory() || !srcRoot.canRead() || srcRoot.listFiles() == null) {
            Log.i(TAG, "user folder: migration waits for " + srcRoot + ": it is there but cannot be read "
                    + "(All files access may be off); it will be retried at the next start");
            journal.add("deferred source (not readable): " + srcRoot.getAbsolutePath());
            return MERGE_DEFER;
        }
        try {
            String s = srcRoot.getCanonicalPath(), d = dest.getCanonicalPath();
            if (s.equals(d) || d.startsWith(s + File.separator)) return MERGE_OK;
        } catch (IOException e) {
            return MERGE_DEFER;
        }
        Set<String> itemTop = new HashSet<>();
        for (int k = 0; k < mapping.length; k++) {
            String from = mapping[k][0];
            File src = new File(srcRoot, from);
            if (!src.exists()) continue;
            int slash = from.indexOf('/');
            itemTop.add(slash < 0 ? from : from.substring(0, slash));
            int r = mergeItem(src, new File(dest, mapping[k][1]), dest, journal, k == SAVES);
            if (r != MERGE_OK) return r;
        }
        File[] kids = srcRoot.listFiles();
        if (kids == null) return MERGE_DEFER;
        for (File kid : kids) {
            String name = kid.getName();
            if (itemTop.contains(name) || name.equals(CHOICE_FILE) || name.equals(MOVE_FILE) || name.equals(MARKER)
                    || name.endsWith(STAGING) || name.endsWith(".tmp") || isGameFile(kid)) continue;
            int r = mergeOne(kid, new File(dest, name), dest, journal);
            if (r != MERGE_OK) return r;
        }
        return MERGE_OK;
    }

    // One player item. The save keeps its cache behind: the cache is merged child by child, skipping "cache", so it never moves.
    private static int mergeItem(File src, File dst, File destRoot, List<String> journal, boolean keepCache) {
        if (keepCache && src.isDirectory()) {
            if (!dst.isDirectory() && !dst.mkdirs()) return MERGE_DEFER;
            File[] kids = src.listFiles();
            if (kids == null) return MERGE_DEFER;
            for (File kid : kids) {
                if (kid.getName().equals(CACHE)) continue;
                int r = mergeOne(kid, new File(dst, kid.getName()), destRoot, journal);
                if (r != MERGE_OK) return r;
            }
            return MERGE_OK;  // the source folder stays, holding the cache that never moved
        }
        return mergeOne(src, dst, destRoot, journal);
    }

    // Merges one file or folder into its destination, newer wins per file. Renames where the storage allows, else copies (free space
    // checked first: the copy plus 64 MB headroom). A source file is deleted only once its destination copy is verified (size and
    // mtime match, or a newer destination was kept); a copy that does not verify defers the migration, the source untouched.
    private static int mergeOne(File src, File dst, File destRoot, List<String> journal) {
        if (src.isDirectory()) {
            if (!dst.exists()) {
                if (src.renameTo(dst)) return MERGE_OK;
                long need = sizeOf(src);
                if (destRoot.getUsableSpace() < need + (64L << 20)) return MERGE_NOSPACE;
                if (!copyVerified(src, dst, need)) return MERGE_DEFER;
                deleteTree(src);
                return MERGE_OK;
            }
            if (!dst.isDirectory()) {
                Log.w(TAG, "user folder: migration waits: " + src + " is a folder but " + dst + " is a file");
                return MERGE_DEFER;
            }
            File[] kids = src.listFiles();
            if (kids == null) return MERGE_DEFER;
            for (File kid : kids) {
                int r = mergeOne(kid, new File(dst, kid.getName()), destRoot, journal);
                if (r != MERGE_OK) return r;
            }
            deleteEmptyDirs(src);
            return MERGE_OK;
        }
        if (dst.exists() && !dst.isFile()) {
            Log.w(TAG, "user folder: migration waits: " + src + " is a file but " + dst + " is a folder");
            return MERGE_DEFER;
        }
        if (!dst.exists()) {
            if (src.renameTo(dst)) return MERGE_OK;
            if (destRoot.getUsableSpace() < src.length() + (64L << 20)) return MERGE_NOSPACE;
            if (!copyVerified(src, dst, src.length())) return MERGE_DEFER;
            src.delete();
            return MERGE_OK;
        }
        if (src.length() == dst.length() && src.lastModified() == dst.lastModified()) return dropSource(src, dst, "already moved");
        if (src.lastModified() > dst.lastModified()
                || (src.lastModified() == dst.lastModified() && src.length() > dst.length())) {
            if (!copyVerified(src, dst, src.length())) return MERGE_DEFER;
            src.delete();
            return MERGE_OK;
        }
        return dropSource(src, dst, "the destination is newer");
    }

    // The destination already holds this file (or a newer one): the source copy is dropped, said in the log.
    private static int dropSource(File src, File dst, String why) {
        Log.i(TAG, "user folder: migration kept " + dst + " (" + why + "); dropped the source copy " + src);
        src.delete();
        return MERGE_OK;
    }

    // Copies a file or folder beside its destination, then renames it over, and checks the copy holds what the source holds (size and
    // mtime, per file). The source is untouched either way; false means the copy did not verify (or could not be made).
    private static boolean copyVerified(File src, File dst, long need) {
        File part = staging(dst);
        deleteTree(part);
        try {
            copyTree(src, part, new byte[1 << 20], new long[] {0}, need, null, false);  // a migration failure is only logged, never shown
            Files.move(part.toPath(), dst.toPath(), StandardCopyOption.REPLACE_EXISTING);
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "user folder: migration could not copy " + src + " to " + dst, e);
            deleteTree(part);
            return false;
        }
        if (!verifyTree(src, dst)) {
            Log.w(TAG, "user folder: migration copy did not verify: " + src + " -> " + dst);
            return false;
        }
        return true;
    }

    // Do the two trees hold the same files (size and mtime per file)? A folder's own mtime is not compared (a copy remakes it).
    private static boolean verifyTree(File src, File dst) {
        if (src.isDirectory()) {
            if (!dst.isDirectory()) return false;
            File[] kids = src.listFiles();
            if (kids == null) return false;
            for (File kid : kids) if (!verifyTree(kid, new File(dst, kid.getName()))) return false;
            return true;
        }
        return dst.isFile() && dst.length() == src.length() && dst.lastModified() == src.lastModified();
    }

    private static boolean sameFile(File a, File b) {
        try {
            return a.getCanonicalPath().equals(b.getCanonicalPath());
        } catch (IOException e) {
            return a.getAbsolutePath().equals(b.getAbsolutePath());
        }
    }

    /**
     * Moves the player's items to `target` (null = back to the default folder) and makes it the choice. Never a merge (S113 review,
     * main session decision 7): an item with content in both places stops the move before anything changes, naming every such item; an
     * item ours lacks is used as the target has it; an item only ours has moves. Renames where the storage allows, else copies (free space
     * checked first). The journal holds the target, the items taken on, and (written just before the choice) the originals to delete; the
     * choice written is the move's one commit point: before it every way out puts back what was moved, after it the originals are deleted,
     * by this run or by the next start (decision 8). resume = finishing a move an app kill interrupted (LauncherActivity.onCreate).
     */
    static synchronized Result move(Context c, File target, boolean resume, Progress progress) {
        migrateIfNeeded(c);
        boolean indonesian = isIndonesian(c);  // the language for every message below (read once per move)
        File state = stateDir();
        File journal = new File(state, MOVE_FILE);
        String to = target == null ? DEFAULT : target.getAbsolutePath();
        List<String> lines = readLines(journal);
        if (resume) {
            // (review) A resume finishes a move whose journal is still there. Two resumes can be queued on this lock (an activity rebuilt
            // in the same process while a move runs): the second finds the journal gone and must not run that move again.
            if (lines.isEmpty()) return new Result(false, "");
            // (decision 8) The choice is already the target: the move happened; what is left is deleting the originals it lists.
            if (lines.get(0).equals(choice(c))) return cleanUp(journal, lines, indonesian);
        } else if (!writeLines(journal, Collections.singletonList(to))) {
            return new Result(false, pick(indonesian, "The WWE 2K14 folder is not writable: nothing was moved.", "Folder WWE 2K14 tidak bisa ditulis: tidak ada yang dipindahkan."));
        }
        Result r;
        try {
            r = moveImpl(c, state, journal, target, resume ? lines : null, progress, indonesian);
        } catch (Throwable t) {  // (never an uncaught exception on the move thread)
            Log.w(TAG, "user folder: move failed", t);
            r = new Result(false, pick(indonesian, "The move stopped (", "Pemindahan berhenti (") + t + pick(indonesian, "). Nothing was changed.", "). Tidak ada yang diubah."));
        }
        if (!r.ok) journal.delete();
        return r;
    }

    // The journal's last stage at a start: the choice is written, the originals it lists are deleted now.
    private static Result cleanUp(File journal, List<String> lines, boolean indonesian) {
        int n = 0;
        for (String l : lines)
            if (l.startsWith(DELETE)) {
                deleteTree(new File(l.substring(DELETE.length())));
                n++;
            }
        journal.delete();
        Log.i(TAG, "user folder: the move's clean-up finished at this start (" + n + " original(s) deleted)");
        return new Result(true, n > 0 ? pick(indonesian, "Finished cleaning up the old folder after the move of your files (", "Selesai membersihkan folder lama setelah pemindahan file kamu (") + n + pick(indonesian, " left-over item(s) removed).", " item tersisa dihapus).")
                                      : "");
    }

    private static Result moveImpl(Context c, File state, File journal, File target, List<String> resumed, Progress progress,
            boolean indonesian) throws IOException {
        String from = choice(c), to = target == null ? DEFAULT : target.getAbsolutePath();
        boolean fromShared = isShared(from), toShared = target != null;
        File fromRoot = fromShared ? new File(from) : defaultDir(), toRoot = toShared ? target : defaultDir();
        if (!allowed(c)) return new Result(false, pick(indonesian, "All files access is off: your files stay where they are.", "Akses semua file nonaktif: file kamu tetap di tempatnya."));
        if (!toRoot.isDirectory() && !toRoot.mkdirs()) return new Result(false, pick(indonesian, "Could not make the folder ", "Tidak bisa membuat folder ") + toRoot + ".");
        File probe = new File(toRoot, ".wwe2k14_probe");
        try (OutputStream o = new FileOutputStream(probe)) {
            o.write('1');
        } catch (IOException e) {
            return new Result(false, pick(indonesian, "The app cannot write in ", "Aplikasi tidak bisa menulis di ") + toRoot + " (" + e.getMessage() + pick(indonesian, "). Choose another folder.", "). Pilih folder lain."));
        }
        probe.delete();
        String a = fromRoot.getCanonicalPath(), b = toRoot.getCanonicalPath();
        if (a.equals(b)) {
            commit(target, indonesian);
            journal.delete();
            return new Result(true, pick(indonesian, "Your files are in ", "File kamu ada di ") + toRoot + ".");
        }
        if (b.startsWith(a + File.separator) || a.startsWith(b + File.separator))
            return new Result(false, pick(indonesian, "Choose a folder outside the one your files are in now: nothing was changed.", "Pilih folder di luar folder tempat file kamu sekarang: tidak ada yang diubah."));
        boolean unreachable = fromShared && !fromRoot.isDirectory();

        // The items this move took on before an app kill (the journal's "item" lines): their content in the target is ours, arrived.
        Set<Integer> ours = new HashSet<>();
        if (resumed != null)
            for (String l : resumed)
                if (l.startsWith(ITEM)) ours.add(Integer.parseInt(l.substring(ITEM.length()).trim()));

        List<File[]> ops = new ArrayList<>();
        List<File> arrived = new ArrayList<>();  // (resume) a copy that had arrived whole: its original is deleted after the choice
        List<String> both = new ArrayList<>(), used = new ArrayList<>();
        List<Integer> items = new ArrayList<>();
        for (int k = 0; k < ITEMS.length; k++) {
            File src = item(fromRoot, fromShared, k), dst = item(toRoot, toShared, k);
            boolean keepCache = k == SAVES;  // the caches stay where they are, in the old root's saves/cache
            boolean srcHas = present(src, keepCache), dstHas = present(dst, k == SAVES);
            if (!srcHas) {  // nothing of ours: the target's, if any, is used as it is (or, resuming, is ours that arrived)
                if (dstHas && !ours.contains(k)) used.add(ITEMS[k][1]);
                continue;
            }
            boolean resuming = ours.contains(k);
            if (dstHas && !resuming) {
                both.add(ITEMS[k][1]);
                continue;
            }
            items.add(k);
            if (!dst.exists() && !keepCache) {
                ops.add(new File[] {src, dst});
                continue;
            }
            File[] kids = src.isDirectory() ? src.listFiles() : null;
            if (kids == null) {
                both.add(ITEMS[k][1]);
                continue;
            }
            for (File kid : kids) {
                String name = kid.getName();
                if ((keepCache && name.equals(CACHE)) || name.endsWith(STAGING)) continue;
                File d = new File(dst, name);
                if (!d.exists()) ops.add(new File[] {kid, d});
                else if (resuming) arrived.add(kid);
                else if (!both.contains(ITEMS[k][1])) both.add(ITEMS[k][1]);
            }
        }
        if (!both.isEmpty())
            return new Result(false, pick(indonesian, "Both places hold ", "Kedua tempat berisi ") + String.join(", ", both) + " (" + fromRoot + pick(indonesian, " and ", " dan ") + toRoot + pick(indonesian, "): move or rename ", "): pindahkan atau ganti nama ")
                    + (both.size() == 1 ? pick(indonesian, "one of them", "salah satunya") : pick(indonesian, "one of each", "salah satu dari masing-masing")) + pick(indonesian, " first, or choose another folder. Nothing was changed.", " dulu, atau pilih folder lain. Tidak ada yang diubah."));
        List<String> plan = new ArrayList<>();
        plan.add(to);
        for (int k : items) plan.add(ITEM + k);
        if (!writeLines(journal, plan)) return new Result(false, pick(indonesian, "The WWE 2K14 folder is not writable: nothing was moved.", "Folder WWE 2K14 tidak bisa ditulis: tidak ada yang dipindahkan."));

        // Renames first (the same storage: instant); what cannot be renamed is copied. Until the choice is written every way out (a
        // failure, an exception, the choice itself not written) puts back the renames and deletes the copies (the finally below): the
        // old place stays whole and stays the choice.
        List<File[]> renamed = new ArrayList<>(), copy = new ArrayList<>();
        List<File> copied = new ArrayList<>();
        File part = null;  // the copy being made
        long need = 0;
        boolean committed = false;
        try {
            for (File[] op : ops) {
                File parent = op[1].getParentFile();
                if (parent != null && !parent.isDirectory()) parent.mkdirs();
                deleteTree(staging(op[1]));  // a copy an interrupted move left
                if (op[0].renameTo(op[1])) renamed.add(op);
                else copy.add(op);
            }
            for (File[] op : copy) need += sizeOf(op[0]);
            long free = toRoot.getUsableSpace();
            if (need > 0 && free < need + (64L << 20))
                return new Result(false, pick(indonesian, "Not enough free storage to move your files: they need ", "Ruang kosong tidak cukup untuk memindahkan file kamu: butuh ") + (need >> 20) + pick(indonesian, " MB and ", " MB dan ") + toRoot
                        + pick(indonesian, " has ", " punya ") + (free >> 20) + pick(indonesian, " MB free. Nothing was changed.", " MB kosong. Tidak ada yang diubah."));
            long[] done = {0};
            byte[] buf = new byte[1 << 20];
            for (File[] op : copy) {
                part = staging(op[1]);
                copyTree(op[0], part, buf, done, need, progress, indonesian);
                if (!part.renameTo(op[1])) throw new IOException(pick(indonesian, "could not finish ", "tidak bisa menyelesaikan ") + op[1]);
                part = null;
                copied.add(op[1]);
            }
            // (decision 8) the originals to delete go into the journal before the choice: a kill after the choice leaves them to the next start
            List<String> last = new ArrayList<>(plan);
            for (File[] op : copy) last.add(DELETE + op[0].getAbsolutePath());
            for (File f : arrived) last.add(DELETE + f.getAbsolutePath());
            if (!writeLines(journal, last)) throw new IOException(pick(indonesian, "could not write the journal in ", "tidak bisa menulis jurnal di ") + state);
            commit(target, indonesian);
            committed = true;
        } catch (IOException e) {
            Log.w(TAG, "user folder: move failed", e);
            return new Result(false, pick(indonesian, "Your files could not be moved (", "File kamu tidak bisa dipindahkan (") + e.getMessage() + pick(indonesian, "). Nothing was changed.", "). Tidak ada yang diubah."));
        } finally {
            if (!committed) {
                if (part != null) deleteTree(part);
                for (File f : copied) deleteTree(f);
                undo(renamed);
            }
        }
        for (File[] op : copy) deleteTree(op[0]);  // the originals of the copies (the new place is already the choice)
        for (File f : arrived) deleteTree(f);
        for (int k = 0; k < ITEMS.length; k++) {
            File src = item(fromRoot, fromShared, k);
            if (k != SAVES) deleteEmptyDirs(src);  // (the old save folder keeps its cache)
        }
        journal.delete();
        Log.i(TAG, "user folder: now " + toRoot + ": " + ops.size() + " moved (" + copy.size()
                + " copied, " + (need >> 20) + " MB), " + arrived.size() + " arrived before, " + used.size() + " used as found");
        StringBuilder msg = new StringBuilder(pick(indonesian, "Your files are now in ", "File kamu sekarang ada di ") + toRoot + ".");
        if (unreachable) msg.append(pick(indonesian, " Nothing came from ", " Tidak ada yang berasal dari ")).append(fromRoot).append(pick(indonesian, ": it could not be reached, so whatever is there stays there.", ": folder itu tidak bisa dijangkau, jadi apa pun yang ada di sana tetap di sana."));
        if (!used.isEmpty()) msg.append(pick(indonesian, " Already there and used as they are: ", " Sudah ada di sana dan dipakai apa adanya: ")).append(String.join(", ", used)).append(".");
        return new Result(true, msg.toString());
    }

    // The choice written (the move's commit point); a root gets the marker that makes it a files folder of ours first.
    private static void commit(File target, boolean indonesian) throws IOException {
        File root = target == null ? defaultDir() : target;
        try (OutputStream o = new FileOutputStream(new File(root, MARKER))) {
            o.write("WWE 2K14 files folder (the app's saves, mods, DLC, game folder, screenshots)\n".getBytes(StandardCharsets.UTF_8));
        }
        if (!writeLine(new File(stateDir(), CHOICE_FILE), target == null ? DEFAULT : target.getAbsolutePath()))
            throw new IOException(pick(indonesian, "could not write the choice in ", "tidak bisa menulis pilihan di ") + stateDir());
    }

    // An item with something in it (a cache of the save and a stopped copy do not count).
    private static boolean present(File f, boolean ignoreCache) {
        if (f.isFile()) return true;
        File[] kids = f.listFiles();
        if (kids == null) return false;
        for (File k : kids) if (!(ignoreCache && k.getName().equals(CACHE)) && !k.getName().endsWith(STAGING)) return true;
        return false;
    }

    private static File staging(File dst) { return new File(dst.getParentFile(), dst.getName() + STAGING); }

    private static void undo(List<File[]> renamed) {
        for (int i = renamed.size() - 1; i >= 0; --i) {
            File[] op = renamed.get(i);
            if (!op[1].renameTo(op[0])) Log.w(TAG, "user folder: could not put back " + op[1] + " -> " + op[0]);
        }
    }

    private static long sizeOf(File f) {
        if (!f.isDirectory()) return f.length();
        long n = 0;
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) n += sizeOf(k);
        return n;
    }

    private static void copyTree(File src, File dst, byte[] buf, long[] done, long total, Progress progress,
            boolean indonesian) throws IOException {
        if (src.isDirectory()) {
            if (!dst.isDirectory() && !dst.mkdirs()) throw new IOException(pick(indonesian, "cannot make ", "tidak bisa membuat ") + dst);
            File[] kids = src.listFiles();
            if (kids == null) throw new IOException(pick(indonesian, "cannot list ", "tidak bisa membaca daftar ") + src);
            for (File k : kids) copyTree(k, new File(dst, k.getName()), buf, done, total, progress, indonesian);
            return;
        }
        try (InputStream in = new FileInputStream(src); OutputStream out = new FileOutputStream(dst)) {
            for (int n; (n = in.read(buf)) > 0; ) {
                out.write(buf, 0, n);
                done[0] += n;
                if (progress != null) progress.at(done[0], total);
            }
        }
        dst.setLastModified(src.lastModified());
    }

    private static void deleteTree(File f) {
        if (f.isDirectory()) {
            File[] kids = f.listFiles();
            if (kids != null) for (File k : kids) deleteTree(k);
        }
        f.delete();
    }

    private static void deleteEmptyDirs(File f) {
        if (!f.isDirectory()) return;
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) deleteEmptyDirs(k);
        kids = f.listFiles();
        if (kids != null && kids.length == 0) f.delete();
    }

    private static String readLine(File f) {
        List<String> l = readLines(f);
        return l.isEmpty() ? null : l.get(0);
    }

    // The file's non-empty lines, trimmed (none when it is missing or unreadable).
    private static List<String> readLines(File f) {
        List<String> out = new ArrayList<>();
        if (!f.isFile()) return out;
        try (BufferedReader r = new BufferedReader(new InputStreamReader(new FileInputStream(f), StandardCharsets.UTF_8))) {
            for (String s; (s = r.readLine()) != null; )
                if (!s.trim().isEmpty()) out.add(s.trim());
        } catch (IOException e) {
            Log.w(TAG, "user folder: cannot read " + f, e);
            out.clear();
        }
        return out;
    }

    private static boolean writeLine(File f, String line) { return writeLines(f, Collections.singletonList(line)); }

    // Whole lines or nothing: written beside, then renamed over the old file (Files.move: rename(2) on the phone; also replaces on the PC,
    // where File.renameTo does not, for tools/android/user_folder.ps1).
    private static boolean writeLines(File f, List<String> lines) {
        File tmp = new File(f.getPath() + ".tmp");
        try {
            try (OutputStream o = new FileOutputStream(tmp)) {
                for (String line : lines) o.write((line + "\n").getBytes(StandardCharsets.UTF_8));
            }
            Files.move(tmp.toPath(), f.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
            return true;
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "user folder: cannot write " + f, e);
            if (tmp.isFile()) tmp.delete();
            return false;
        }
    }
}
