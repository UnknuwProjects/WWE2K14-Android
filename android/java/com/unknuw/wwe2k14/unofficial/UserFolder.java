// wwe2k14 Android port (storage move; the S113 ANDSTORE folder the player could choose is folded into one home):
// THE one place that decides where the player's own files live. The data root is the game folder by default (the
// folder the disc image lives in), or a folder the player picked (rootFor), which is still honored as an override.
// The logs live under the data root, in its logs/ subfolder (logsDir), so a bug report is one folder to open and
// nothing else is mixed in with the game files. The state folder (the choice, the move journal, the migration
// journal and marker) stays in 0/WWE 2K14/.launcher, a fixed path, so it is always findable however the home moved
// — and so the migration journal stays one continuous record, not split across two files.
//   - under the root: logs/ (every log: the game log, the launcher log, the start-up record, the exit records, the
//     run history, the frame and memory tables, the viewer log, the report zips), saves/ (the game saves;
//     --user_data_root) with saves/cache/ (the shader and pipeline caches; --cache_root; never moved), mods/,
//     dlc/, game/ (default.xex, pac/, movies/, sound/), screenshots/, logos/, trons/ (+ trons_pending.txt),
//     touch_layout.txt, launcher_settings.json, args.txt, viewer_args.txt, the viewer launch token,
//     importer/ (picked/ + preview/: the Superstar Importer's copies), viewer/ (import/, removed/,
//     mod_frames/, paths/: the viewer's own folders), cinecam/ (paths/, shots/),
//     precompile_return.txt, driver_trial, driver_ask, rung.txt, save_snapshots/, cases/.
//     The SDK writes its game log beside the working folder, which is the root, so it lands in logs/ directly;
//     the launcher only sweeps up game logs left behind in the old logs home, 0/WWE2K14/logs (no space, legacy)
//     (src\launcher_mobile\logs_sweep.h).
// The drivers folder is NOT here: player-imported drivers stay in getFilesDir()/drivers/ (internal storage), because external
// storage is mounted noexec and a .so there cannot load. Nothing in this file puts a driver pack under the new root.
// The native code opens files by path, so a folder on shared storage needs "All files access" (MANAGE_EXTERNAL_STORAGE,
// Android 11+; WRITE_EXTERNAL_STORAGE on Android 9 / 10).
// One canonical root: the game folder, a picked folder, or 0/WWE 2K14 while no game folder is known. The
// no-space 0/WWE2K14 folder is legacy only (old logs, and what an old native fallback once wrote there): a
// narrow fold after the migration (foldLegacyFolders) moves its contents, and any working files left in
// 0/WWE 2K14 when the root is elsewhere, into the canonical root. It never touches the choice, so a folder
// the player picked after migration v4 stays picked; the state folder itself stays in 0/WWE 2K14/.launcher.
// Readers: LauncherActivity.jUserFolder (the phone launcher, mobile_main.cpp SaveDir / ModsDir / DlcDir / UsbGameDir) and
// GameActivity (addGameArgs: the game's --user_data_root, --cache_root and --wwe2k14_photo_dir).
// The choice: user_folder.txt in .launcher/ inside the DEFAULT root (a fixed path, always findable; one line: "default"
// (the 0/WWE 2K14 root, from before the revert), "game" (the game folder), or the picked folder's path). A move that
// has not finished: user_folder_move.txt beside it (its target, the items it took on, then the originals to delete
// once the choice is written), finished by the next launcher start (LauncherActivity.onCreate) if the app was killed.
// Phones on the old layout are moved over once by migrateIfNeeded (see there): the legacy app folder and the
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
import java.net.URLDecoder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

final class UserFolder {
    private static final String TAG = "wwe2k14";
    static final String DEFAULT = "default";
    /** The game folder as the root: the folder the disc image lives in (gameDir). The default since the storage revert. */
    static final String GAME = "game";
    private static final String CHOICE_FILE = "user_folder.txt", MOVE_FILE = "user_folder_move.txt",
            MIGRATION_FILE = "migration.txt", MIGRATED = "migrated", STAGING = ".moving",
            FOLD_FILE = "legacy_folder_fold.txt";
    private static final int MIGRATION_VERSION = 4;
    // (S113 review, main session decision 6) A shared files folder is always one of ours: named WWE 2K14, with this marker in it.
    private static final String ROOT_NAME = "WWE 2K14", MARKER = ".wwe2k14-root";
    private static final String STATE_DIR = ".launcher";
    // The legacy no-space folder on shared storage: a fold source only, never a root and never written to.
    private static final String LEGACY_NAME = "WWE2K14";
    private static boolean foldDone;  // the legacy fold ran in this process (it retries while the root is unreachable)
    // The host test runs many phones in one process; each arm is a fresh start, so the once-per-process
    // sweeps are re-armed between arms (tools/android/user_folder/UserFolderTest.java).
    static void resetSweepsForTest() { foldDone = false; tidied = false; }
    // The launcher settings file, and the keys in it that hold the player's GPU driver choice
    // (mobile_settings.h: "driver", "drivers_ok", "drivers_bad"). Two settings files meeting in a fold, a
    // migration merge or a folder move are settled newer-wins like every working file, which on its own can
    // park the only copy of the choice in a .1 file (or drop it) when the winning copy holds no driver:
    // preserveDriverChoice carries the keys into the winner first, so the choice survives the meeting.
    private static final String SETTINGS_FILE = "launcher_settings.json";
    private static final String[] DRIVER_KEYS = {"driver", "drivers_ok", "drivers_bad"};
    // The driver session markers (mobile_main.cpp DriverTrialPath / DriverAskPath): written at PLAY in the
    // root the game starts from, deleted by the game once it is running. A marker left in an old folder
    // belongs to a run from that folder; carrying it into the canonical root would read as "the last PLAY
    // never got going" and clear the player's driver choice, so no fold, merge or move carries one.
    private static boolean isDriverMarker(String name) {
        return name.equals("driver_trial") || name.equals("driver_ask");
    }
    // The journal's lines after its first (the target): an item this move took on, an original to delete once the choice is written.
    private static final String ITEM = "item ", DELETE = "delete ", WORK = "work ";
    // Each of the player's items: the same name on both sides of a move now (the old app-folder names live in OLD_ITEMS, for the
    // migration only). "logos" stays one of the items (S113 ANDLOGO: 2K14_LOGO<N>.<ext>, each imported logo's picked file).
    // A user move carries these under the never-merge rule, and every other top-level working entry besides
    // (settings, logs, trons, cases, snapshots, importer, viewer, and whatever a later feature adds): those
    // merge per file, so no working file is left behind in the old root (see moveImpl).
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

    /** The folder offered first: WWE 2K14 on the phone's own storage (0/WWE 2K14). */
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

    /**
     * The logs folder: logs/ under the data root, wherever the root is (the game folder, 0/WWE 2K14 while no
     * game folder is known yet, or a picked folder). It follows the root through homeDir, so a root that moves
     * takes its logs with it. Callers inside migrateIfNeeded must not use this: homeDir runs the migration,
     * and the migration itself works out the new logs folder from its destination instead (see there).
     */
    static File logsDir(Context c) {
        return new File(homeDir(c), "logs");
    }

    /**
     * The game folder: the folder the disc image lives in, where the data root belongs since the storage revert.
     * Found in order: the recorded game folder (game_folder.txt, written whenever the choice becomes "game" or the
     * migration resolves the folder), the migration journal's recorded game folder ("game folder <path>", then the
     * older "choice " / "root " lines that name one), then the picked game file in launcher_settings.json (game_uri).
     * Every candidate must still hold the game, or it is skipped: a folder the player emptied is not the game
     * folder. null when none of them names a game folder that is still there. Never calls homeDir: the migration
     * reads it before the root is known, and the choice "game" resolves through it.
     */
    static File gameDir(Context c) {
        File recorded = readGameFolderRecord();
        if (recorded != null) return recorded;
        // The live settings: the launcher writes game_uri into the root's launcher_settings.json whenever the
        // player picks game files, so the root's copy is the freshest record of where the game lives. The
        // 0/WWE 2K14 copy below can be stale (the launcher stopped writing there when the root moved), and the
        // journal only records the game folder as the last migration saw it. Only for a picked root: for the
        // "game" choice the record above is the authority, and for the default root the settings below are the
        // live ones already.
        String ch = choice(c);
        if (isShared(ch)) {
            File fromRoot = gameFolderFromSettings(new File(new File(ch), "launcher_settings.json"));
            if (fromRoot != null) return fromRoot;
        }
        File fromJournal = gameFolderFromJournal();
        if (fromJournal != null) return fromJournal;
        File settings = new File(defaultDir(), "launcher_settings.json");
        File fromSettings = gameFolderFromSettings(settings);
        if (fromSettings != null) return fromSettings;
        return gameFolderFromSettings(new File(legacyAppDir(c), "launcher_settings.json"));
    }

    // The recorded game folder (stateDir()/game_folder.txt), written with the choice whenever the root is the game
    // folder, deleted when it stops being one. A record that no longer holds the game is ignored, not trusted.
    private static final String GAME_FOLDER_FILE = "game_folder.txt";

    private static File readGameFolderRecord() {
        String path = readLine(new File(stateDir(), GAME_FOLDER_FILE));
        if (path == null || path.isEmpty()) return null;
        File f = new File(path);
        return isGameFolder(f) ? f : null;
    }

    private static boolean writeGameFolderRecord(File folder) {
        if (folder == null) return new File(stateDir(), GAME_FOLDER_FILE).delete() || !new File(stateDir(), GAME_FOLDER_FILE).isFile();
        return writeLine(new File(stateDir(), GAME_FOLDER_FILE), folder.getAbsolutePath());
    }

    // The journal's recorded game folder: a "game folder <path>" line first (this migration writes one whenever it
    // knows the folder), then an older "choice " / "root " line that names a game folder (the v1/v2 journals record
    // the choice and the root before any repair). A line that names nothing, or a folder that is gone, is skipped.
    private static File gameFolderFromJournal() {
        for (String line : readLines(new File(stateDir(), MIGRATION_FILE))) {
            String path = null;
            if (line.startsWith("game folder ")) path = line.substring("game folder ".length()).trim();
            else if (line.startsWith("choice ")) path = line.substring("choice ".length()).trim();
            else if (line.startsWith("root ")) path = line.substring("root ".length()).trim();
            if (path == null || path.isEmpty() || path.equals("unasked") || path.equals(DEFAULT)) continue;
            File f = new File(path);
            if (isGameFolder(f)) return f;
        }
        return null;
    }

    // The picked game file's folder, from a launcher_settings.json: its game_uri is a content:// address of the
    // external-storage documents provider (primary:<path>), whose parent is the game folder.
    private static File gameFolderFromSettings(File settings) {
        try {
            if (!settings.isFile()) return null;
            String s = new String(java.nio.file.Files.readAllBytes(settings.toPath()), StandardCharsets.UTF_8);
            int k = s.indexOf("\"game_uri\"");
            if (k < 0) return null;
            int colon = s.indexOf(':', k + 10);
            if (colon < 0) return null;
            int open = s.indexOf('"', colon);
            if (open < 0) return null;
            int close = s.indexOf('"', open + 1);
            if (close < 0) return null;
            return gameFolderFromUri(s.substring(open + 1, close));
        } catch (Exception e) {
            return null;
        }
    }

    // A content:// game file as a folder: only the external-storage documents provider carries a path
    // (primary:Download/.../file.iso, or <card>:... on an SD card); anything else has none, and the journal
    // is the record then. The folder must still hold the game, or it is not the game folder.
    private static File gameFolderFromUri(String uri) {
        try {
            int at = uri.indexOf("/document/");
            if (at < 0) return null;
            String id = URLDecoder.decode(uri.substring(at + "/document/".length()), "UTF-8");
            int colon = id.indexOf(':');
            if (colon < 0) return null;
            String rel = id.substring(colon + 1);
            int slash = rel.lastIndexOf('/');
            if (slash <= 0) return null;
            String vol = id.substring(0, colon);
            File base = vol.equals("primary") ? Environment.getExternalStorageDirectory() : new File("/storage/" + vol);
            File folder = new File(base, rel.substring(0, slash));
            return isGameFolder(folder) ? folder : null;
        } catch (Exception e) {
            return null;
        }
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
     * when it already is a files folder of ours (it holds the marker) — or when it is the game folder itself (it holds the disc image,
     * the executable, or the data folder): the game folder is the home, not a folder to nest a home inside.
     */
    static File rootFor(File picked) {
        if (picked == null) return null;
        if (new File(picked, MARKER).isFile() || isGameFolder(picked)) return picked;
        return new File(picked, ROOT_NAME);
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

    private static boolean isShared(String choice) {
        return choice != null && !choice.equals(DEFAULT) && !choice.equals(GAME);
    }

    /**
     * The one root: the game folder ("game"), the default folder 0/WWE 2K14 ("default", from before the revert, or
     * while no game folder is known yet), or the folder the player picked. Runs the storage migration first. A
     * "game" root whose game folder cannot be found any more falls back to 0/WWE 2K14 so the app still starts;
     * state() says "lost" then, and PLAY waits.
     */
    static File homeDir(Context c) {
        migrateIfNeeded(c);
        String ch = choice(c);
        if (ch == null || ch.equals(DEFAULT)) return defaultDir();
        if (ch.equals(GAME)) {
            File g = gameDir(c);
            return g != null ? g : defaultDir();
        }
        return new File(ch);
    }

    /** The folder that holds mods/, dlc/ and game/. */
    static File root(Context c) { return homeDir(c); }

    private static File item(File root, boolean shared, int k) { return new File(root, ITEMS[k][shared ? 1 : 0]); }

    static File saves(Context c) { return new File(homeDir(c), ITEMS[SAVES][1]); }
    static File photos(Context c) { return new File(homeDir(c), ITEMS[PHOTOS][1]); }
    static File cache(Context c) { return new File(saves(c), CACHE); }

    /** "unasked", "default", "shared" (a picked folder), "moving" (a move has not finished) or "lost" (the picked folder, the game folder, or All files access is gone). */
    static String state(Context c) {
        migrateIfNeeded(c);
        if (moving(c) != null) return "moving";
        String ch = choice(c);
        if (ch == null) return "unasked";
        if (ch.equals(GAME) && gameDir(c) == null) return "lost";
        if (!isShared(ch)) return DEFAULT;
        File r = new File(ch);
        return allowed(c) && r.isDirectory() && r.canWrite() ? "shared" : "lost";
    }

    /**
     * Every game run (GameActivity): the game's save folder, its caches and photo mode's folder. A run that names its own save
     * (the launcher's diagnostics: a save of their own) keeps that save and the SDK's cache defaults beside it, as before —
     * but photo mode still gets the player's screenshots folder: without the flag its fallback is the root's screenshots/
     * anyway (photo_mode.h), and naming it here keeps a diagnostic run's photos in the one place the player looks, never
     * in a folder of the run's own. A photo folder the run names itself is respected either way.
     */
    static void addGameArgs(Context c, List<String> list) {
        if (!has(list, "--user_data_root=")) {
            list.add("--user_data_root=" + saves(c).getAbsolutePath());
            if (!has(list, "--cache_root=")) list.add("--cache_root=" + cache(c).getAbsolutePath());
        }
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
     * naming the old Download folder, both become "default". The storage revert: a root in 0/WWE 2K14 (choice "default", where the v2
     * repair put it) moves back to the game folder when one is known, and the choice becomes "game"; only the app's own files move,
     * the game files stay where they are. A root that already is the game folder stays put. When no game folder is known yet the root
     * stays in 0/WWE 2K14 and the SAVES page's button finishes the move once the player has picked game files. The logs move into
     * the new root's logs/ subfolder, all of them: the old root's logs, the logs left in the old fixed logs home
     * (0/WWE 2K14/logs), the app folder's and the old Download folder's. When the root already is the game folder its
     * logs are home already and stay put.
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
        if (marker.isFile() && String.valueOf(MIGRATION_VERSION).equals(readLine(marker))) {
            foldLegacyFolders(c);  // first: legacy/default leftovers into the one root, then the name tidy there
            tidyLegacyFolders(c);
            return true;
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
        // The game folder, when this install has one: the journal's record, else the picked game file. It decides
        // where the root moves back to below, and is recorded again in this run's journal.
        File game = gameDir(c);
        File dest = isShared(ch) ? new File(ch)
                : GAME.equals(ch) ? (game != null ? game : defaultDir()) : defaultDir();
        if (!dest.isDirectory() && !dest.mkdirs()) {
            Log.w(TAG, "user folder: cannot make " + dest + ": migration waits for the next start");
            return false;
        }
        // The storage revert: a root in 0/WWE 2K14 (choice "default", where the v2 repair put it) moves back to the
        // game folder when one is known. Only the app's own files move - the game files stay where they are
        // (mergeSource skips them). A root that already is the game folder, and a picked folder, stay put. When no
        // game folder is known yet the root stays in 0/WWE 2K14 and the SAVES page's button finishes the move once
        // the player has picked game files.
        File revertSource = null;
        if (DEFAULT.equals(ch) && game != null && !sameFile(dest, game)) {
            revertSource = dest;
            ch = GAME;
            dest = game;
            if (!dest.isDirectory() && !dest.mkdirs()) {
                Log.w(TAG, "user folder: cannot make " + dest + ": migration waits for the next start");
                return false;
            }
            journal.add("the root moves back to the game folder (" + dest.getAbsolutePath() + ")");
        }
        // The storage repair (v4): a root the player picked long ago can outlive the game folder it was picked
        // for. The pick came from the download folder (Download/WWE 2K14 - apkvision.org), which held the game
        // files then; the game folder is Download/WWE 2K14 now, and the picked root is a folder of ours that
        // is not it. When the game folder is known and is not the root, the root's contents move into the game
        // folder and the choice becomes "game". Only the app's own files move — the game files stay where they
        // are (mergeSource skips them). A root that already is the game folder, a root whose game folder is not
        // known yet, and a root the game folder sits inside stay put.
        File staleRoot = null;
        if (isShared(ch) && game != null) {
            File picked = new File(ch);
            if (!sameFile(picked, game) && !isInside(game, picked)) {
                staleRoot = picked;
                ch = GAME;
                dest = game;
                journal.add("the root moves into the game folder (" + dest.getAbsolutePath() + ") from " + picked.getAbsolutePath());
            } else if (sameFile(picked, game)) {
                journal.add("the root stays: it already is the game folder");
            } else {
                journal.add("the root stays: the game folder sits inside it");
            }
        } else if (isShared(ch)) {
            journal.add("the root stays: the game folder is not known yet");
        }
        journal.add("choice " + (ch == null ? "unasked" : ch));
        journal.add("root " + dest.getAbsolutePath());
        if (game != null) journal.add("game folder " + game.getAbsolutePath());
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
        // The sources, each merged newer-wins: the old root first when reverting, then the app's folder (old names),
        // the old Download folder, the old move's target.
        // (The merge never refuses: a newer destination is kept, so "arrived" only records which of the old target's content is ours.)
        int r = revertSource != null ? mergeSource(revertSource, dest, ITEMS, journal) : MERGE_OK;
        if (r == MERGE_OK && staleRoot != null) r = mergeSource(staleRoot, dest, ITEMS, journal);
        if (r == MERGE_OK) r = mergeSource(app, dest, OLD_ITEMS, journal);
        if (r == MERGE_OK) r = mergeSource(download, dest, ITEMS, journal);
        if (r == MERGE_OK && extra != null && !sameFile(extra, app)) r = mergeSource(extra, dest, ITEMS, journal);
        // The logs move into the new root's logs/ subfolder. The old root's logs folder is the one the root had
        // before the revert above (or the root itself when it did not move); when the root already was the new
        // root the logs are home already and there is nothing to move. The fixed logs home from before the
        // revert (0/WWE 2K14/logs) is a source too, whenever the old root was not already it. The app folder and
        // the old Download folder may hold logs of their own from before the storage move; those move too.
        // (The new logs folder is worked out from dest here, not through logsDir(): that runs homeDir, which
        // runs this migration — calling it from inside would run the migration twice.)
        File newLogs = new File(dest, "logs");
        if (r == MERGE_OK) {
            File oldRoot = revertSource;
            if (oldRoot == null) oldRoot = staleRoot;
            if (oldRoot == null) oldRoot = dest;
            File oldLogs = new File(oldRoot, "logs");
            r = mergeLogsDir(oldLogs, newLogs, journal);
        }
        if (r == MERGE_OK && revertSource == null) r = mergeLogsDir(new File(defaultDir(), "logs"), newLogs, journal);
        if (r == MERGE_OK) r = mergeLogsDir(new File(app, "logs"), newLogs, journal);
        if (r == MERGE_OK) r = mergeLogsDir(new File(download, "logs"), newLogs, journal);
        if (r == MERGE_OK && extra != null) r = mergeLogsDir(new File(extra, "logs"), newLogs, journal);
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
            // The storage repair (v4): what is left of the old root once its files moved up. The shader cache
            // never moves (the new root's cache is rebuilt by the shader precompile), the newest game log has a
            // verified copy in the new logs folder (that copy is the numbering anchor now) and no game runs with
            // the old root as its working folder any more, and the marker belongs to the new root now. What is left after
            // that is only game files (which never move) and anything unexpected: the folder itself goes when
            // nothing is left in it, and stays — named in the journal — when something is.
            if (staleRoot != null) {
                deleteTree(new File(new File(staleRoot, "saves"), CACHE));
                removeAnchorCopies(new File(staleRoot, "logs"), newLogs, journal);
                new File(staleRoot, MARKER).delete();
                deleteEmptyDirs(staleRoot);
                if (!staleRoot.exists()) {
                    journal.add("the old root is gone: " + staleRoot.getAbsolutePath());
                    Log.i(TAG, "user folder: the old root is gone: " + staleRoot);
                } else {
                    File[] left = staleRoot.listFiles();
                    StringBuilder names = new StringBuilder();
                    if (left != null) for (File k : left) {
                        if (names.length() > 0) names.append(", ");
                        names.append(k.getName());
                    }
                    journal.add("the old root stays (" + names + "): " + staleRoot.getAbsolutePath());
                    Log.i(TAG, "user folder: the old root stays: " + staleRoot + " (" + names + ")");
                }
            }
            // The root is a files folder of ours now: the marker says so (rootFor, and a later pick of this folder).
            try (OutputStream o = new FileOutputStream(new File(dest, MARKER))) {
                o.write("WWE 2K14 files folder (the app's saves, mods, DLC, game folder, screenshots)\n"
                        .getBytes(StandardCharsets.UTF_8));
            } catch (IOException e) {
                Log.w(TAG, "user folder: cannot write the marker in " + dest, e);
            }
            // The choice is written last, after the merges, so a state folder copied in with the old root cannot
            // put the old choice back. The game folder is recorded with it, so the next start finds it again.
            if (ch != null) {
                if (!writeLine(new File(state, CHOICE_FILE), ch)) {
                    Log.w(TAG, "user folder: cannot write the choice in " + state + ": migration waits for the next start");
                    return false;
                }
                if (GAME.equals(ch)) writeGameFolderRecord(game);
                else writeGameFolderRecord(null);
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
        foldLegacyFolders(c);
        tidyLegacyFolders(c);
        return true;
    }

    /**
     * The narrow legacy fold, once per process after the migration: the no-space 0/WWE2K14 folder (old logs,
     * and settings/logs an old native fallback wrote there) and, when the root is elsewhere, the working
     * files left behind in 0/WWE 2K14 are folded into the one canonical root. This is deliberately not a
     * migration version bump: bumping MIGRATION_VERSION would re-run the v4 stale-root repair and move a
     * root the player picked after v4 into the game folder. The fold never reads or writes the choice, the
     * game folder record or the migration marker, and the state folder stays in 0/WWE 2K14/.launcher (a
     * stray .launcher in the legacy folder is folded into it beside the live state, never over it).
     * Nothing of the player's is deleted: entries move by rename, or by a verified copy (size and mtime)
     * before the source goes; a name collision with different contents keeps both copies, the newer one
     * under the plain name and the older beside it with a .1 (then .2) suffix; only a duplicate that is
     * identical in size and mtime is dropped. Game files (a disc image, the executable, pac/), stopped
     * .moving copies and the shader cache under saves/ never move and stay named in the journal
     * (.launcher/legacy_folder_fold.txt); a legacy folder left holding only those stays, everything else
     * leaves it empty and it goes. A root that cannot be reached (a picked folder or card that is gone)
     * defers the fold to a later call instead of recreating the root somewhere else.
     */
    private static void foldLegacyFolders(Context c) {
        if (foldDone) return;
        String ch = choice(c);
        File dest = isShared(ch) ? new File(ch)
                : GAME.equals(ch) ? (gameDir(c) != null ? gameDir(c) : defaultDir()) : defaultDir();
        if (!dest.isDirectory() || !dest.canWrite()) {
            Log.i(TAG, "user folder: the legacy fold waits for the root " + dest + " to be reachable");
            return;  // not done: a later call in this process (access granted, card back) retries it
        }
        List<String> journal = new ArrayList<>();
        journal.add("legacy folder fold into " + dest.getAbsolutePath());
        boolean retry = foldSource(new File(Environment.getExternalStorageDirectory(), LEGACY_NAME), dest, true, journal);
        if (!sameFile(defaultDir(), dest)) retry |= foldSource(defaultDir(), dest, false, journal);
        if (journal.size() > 1) writeLines(new File(stateDir(), FOLD_FILE), journal);
        if (!retry) foldDone = true;
    }

    // One fold source: every top-level entry into the canonical root, under the rules above. True = retry
    // later (the source is there but cannot be read, or a copy could not be made or verified).
    private static boolean foldSource(File srcRoot, File dest, boolean legacy, List<String> journal) {
        if (!srcRoot.exists()) return false;
        if (sameFile(srcRoot, dest) || isInside(dest, srcRoot) || isInside(srcRoot, dest)) {
            journal.add("left alone (it is, or holds, the root): " + srcRoot.getAbsolutePath());
            return false;
        }
        File[] kids = srcRoot.isDirectory() ? srcRoot.listFiles() : null;
        if (kids == null) {
            Log.i(TAG, "user folder: the legacy fold waits for " + srcRoot + ": it is there but cannot be read");
            return true;
        }
        java.util.Arrays.sort(kids, (x, y) -> x.getName().compareTo(y.getName()));
        int[] stats = new int[4];  // moved, collisions kept beside, identical duplicates dropped, left
        List<String> left = new ArrayList<>();
        boolean retry = false;
        for (File kid : kids) {
            String name = kid.getName();
            if (name.equals(STATE_DIR)) {
                if (!legacy) continue;  // the live state folder: it stays exactly where it is
                // A stray state folder in the legacy folder: its files are kept beside the live state
                // (.1 on any collision, whatever the times say), so the choice can never be overwritten.
                File state = stateDir();
                if (!state.isDirectory()) state.mkdirs();
                retry |= foldEntry(kid, state, true, false, stats, left);
                continue;
            }
            if (name.equals(MARKER)) {
                if (!legacy) continue;  // the default folder keeps its marker: picking it again finds the root
                if (new File(dest, MARKER).isFile()) {
                    if (kid.delete()) journal.add("the legacy marker went: the root already holds one");
                    else { stats[3]++; left.add(name); }
                } else {
                    retry |= !moveVerified(kid, new File(dest, MARKER), stats, left);
                }
                continue;
            }
            if (name.equals(".wwe2k14_probe")) {  // our own write probe, left by a kill: not the player's file
                if (!kid.delete()) { stats[3]++; left.add(name); }
                continue;
            }
            if (isDriverMarker(name)) {  // a stale session marker: never folded in (see isDriverMarker)
                if (kid.delete()) journal.add("stale driver marker removed, not folded: " + kid.getAbsolutePath());
                else { stats[3]++; left.add(name); retry = true; }
                continue;
            }
            if (name.endsWith(STAGING) || isGameFile(kid)) { stats[3]++; left.add(name); continue; }
            retry |= foldEntry(kid, new File(dest, name), false, name.equals(ITEMS[SAVES][1]), stats, left);
        }
        if (legacy) deleteEmptyDirs(srcRoot);  // goes only when nothing is left in it
        if (stats[0] + stats[1] + stats[2] + stats[3] > 0) {
            String line = "folded " + srcRoot.getAbsolutePath() + ": " + stats[0] + " moved, " + stats[1]
                    + " collision(s) kept beside, " + stats[2] + " identical duplicate(s) dropped, " + stats[3]
                    + " left" + (left.isEmpty() ? "" : " (" + String.join(", ", left) + ")");
            journal.add(line);
            Log.i(TAG, "user folder: " + line);
        }
        return retry;
    }

    // One entry into its canonical place, recursively for folders. canonicalWins keeps the destination
    // under the plain name whatever the times say (the live state folder); otherwise the newer file takes
    // the plain name and the older is kept beside it. skipCache leaves a saves/cache behind, as every
    // other move of the save does. True = retry later.
    private static boolean foldEntry(File src, File dst, boolean canonicalWins, boolean skipCache, int[] stats,
            List<String> left) {
        if (src.isDirectory() && (dst.isDirectory() || skipCache)) {
            // skipCache (a saves folder) merges child by child even into a fresh destination, so the
            // shader cache is never carried along by a whole-folder rename.
            if (!dst.isDirectory() && !dst.mkdirs()) { stats[3]++; left.add(src.getName()); return true; }
            File[] kids = src.listFiles();
            if (kids == null) { stats[3]++; left.add(src.getName()); return true; }
            java.util.Arrays.sort(kids, (x, y) -> x.getName().compareTo(y.getName()));
            boolean retry = false;
            for (File kid : kids) {
                if (skipCache && kid.getName().equals(CACHE)) { stats[3]++; left.add("saves/" + CACHE); continue; }
                retry |= foldEntry(kid, new File(dst, kid.getName()), canonicalWins, false, stats, left);
            }
            deleteEmptyDirs(src);
            return retry;
        }
        if (!dst.exists()) return !moveVerified(src, dst, stats, left);
        if (src.isFile() && dst.isFile()) {
            // Two settings files: whichever copy takes the plain name, the driver choice in the other
            // copy is carried into it first. If that cannot be written, both stay where they are and
            // the fold retries at the next start rather than losing the choice.
            if (dst.getName().equals(SETTINGS_FILE) && !identical(src, dst)) {
                boolean srcWins = !canonicalWins && src.lastModified() > dst.lastModified();
                if (!preserveDriverChoice(srcWins ? src : dst, srcWins ? dst : src, left)) return true;
            }
            if (identical(src, dst)) {
                if (src.delete()) stats[2]++;
                else { stats[3]++; left.add(src.getName()); return true; }
                return false;
            }
            if (!canonicalWins && src.lastModified() > dst.lastModified()) {
                // The incoming file is the live one: the destination is kept beside it, then it takes the name.
                File beside = freeSuffix(dst);
                if (!moveVerified(dst, beside, stats, left)) return true;
                stats[1]++;
                return !moveVerified(src, dst, stats, left);
            }
            File beside = suffixFor(src, dst);
            if (beside == null) {  // an identical copy already sits beside it
                if (src.delete()) stats[2]++;
                else { stats[3]++; left.add(src.getName()); return true; }
                return false;
            }
            boolean ok = moveVerified(src, beside, stats, left);
            if (ok) stats[1]++;
            return !ok;
        }
        // A folder where a file sits, or the other way round: the incoming entry goes beside it whole.
        File beside = freeSuffix(dst);
        boolean ok = moveVerified(src, beside, stats, left);
        if (ok) stats[1]++;
        return !ok;
    }

    // Moves one file or folder to a place that is free: rename where the storage allows, else a verified
    // copy (free space checked first: the copy plus 64 MB headroom) and only then the source goes.
    private static boolean moveVerified(File src, File dst, int[] stats, List<String> left) {
        File parent = dst.getParentFile();
        if (parent != null && !parent.isDirectory()) parent.mkdirs();
        if (src.renameTo(dst)) { stats[0]++; return true; }
        long need = sizeOf(src);
        File space = parent != null ? parent : dst;
        if (space.getUsableSpace() < need + (64L << 20)) {
            Log.w(TAG, "user folder: the legacy fold waits: not enough free storage to copy " + src);
            stats[3]++; left.add(src.getName());
            return false;
        }
        if (!copyVerified(src, dst, need)) { stats[3]++; left.add(src.getName()); return false; }
        deleteTree(src);
        stats[0]++;
        return true;
    }

    // The same file by the migration's rule: equal size and mtime means the same contents already moved.
    private static boolean identical(File a, File b) {
        return a.isFile() && b.isFile() && a.length() == b.length() && a.lastModified() == b.lastModified();
    }

    // The first free name beside dst (dst.1, dst.2, ...).
    private static File freeSuffix(File dst) {
        for (int i = 1; ; i++) {
            File cand = new File(dst.getParentFile(), dst.getName() + "." + i);
            if (!cand.exists()) return cand;
        }
    }

    // Where an incoming file goes beside dst, or null when an identical copy already sits there.
    private static File suffixFor(File src, File dst) {
        for (int i = 1; ; i++) {
            File cand = new File(dst.getParentFile(), dst.getName() + "." + i);
            if (!cand.exists()) return cand;
            if (identical(src, cand)) return null;
        }
    }

    // Folder names an older build made beside the one name each job has now, and the name that replaces each.
    // All of them are PC names that landed in the player's folder on the phone, where the root already is the
    // game's own folder and the namespace prefix only reads as a second folder: the importer's preview sat in
    // wwe2k14-importer/ while its picked copies sat in importer/, the viewer's camera paths sat in
    // wwe2k14/viewer/ while its other folders sat in viewer/, photo mode's Pictures fallback and CineCam's
    // Documents fallback nested a WWE 2K14/ inside the root (photos loose in it, CineCam/ under it), and the
    // tron cache sat in wwe2k14-launcher/trons while the phone launcher's sat in trons/. The settings file
    // that shared that last folder is folded separately below (tidyLegacySettings): it is a file, not a tree.
    private static final String[][] LEGACY_FOLDERS = {
        {"wwe2k14-importer", "importer"},
        {"wwe2k14/viewer", "viewer"},
        {"WWE 2K14/CineCam", "cinecam"},
        {"WWE 2K14", "screenshots"},
        {"wwe2k14-launcher/trons", "trons"},
    };
    private static boolean tidied;  // once per process: the checks below are not free on shared storage

    /**
     * Folds the legacy folder names (LEGACY_FOLDERS, and wwe2k14-launcher/settings.json) into the one name
     * each job has now, and prunes the dead mods/music/cache converted copies (pruneDeadMusicCache),
     * in the current root and in the default folder when that is not the root (a root that
     * moved before this sweep existed left them behind). Deliberately not a migration version
     * bump: bumping MIGRATION_VERSION would run the v4 storage repair again, and that repair moves a picked
     * root into the game folder, so a folder the player picked after v4 would not stay picked. This sweep
     * only ever touches the legacy names above: saves, layouts, the live settings and game files are never
     * read or moved (the one settings key carried over is ramp_camera, below). Folded contents move, never
     * delete: a name taken by different content keeps both copies (the moved one gains a .1, .2, ... suffix),
     * an identical copy is dropped, and a legacy folder goes only when it is empty afterwards. The one
     * deletion is the dead music cache's converted copies, which nothing ever read. Idempotent: with no
     * legacy folder present it does nothing, and a run cut short leaves what is left for the next start.
     * Runs once per process, from migrateIfNeeded, once the migration itself is done.
     */
    static synchronized void tidyLegacyFolders(Context c) {
        if (tidied) return;
        tidied = true;
        String ch = choice(c);
        File root = isShared(ch) ? new File(ch) : GAME.equals(ch) ? gameDir(c) : defaultDir();
        if (root == null) root = defaultDir();
        List<File> roots = new ArrayList<>();
        roots.add(root);
        if (!sameFile(root, defaultDir())) roots.add(defaultDir());
        List<String> journal = new ArrayList<>();
        for (File r : roots) {
            for (String[] pair : LEGACY_FOLDERS) {
                File legacy = new File(r, pair[0]);
                if (!legacy.isDirectory()) continue;
                // A nested WWE 2K14 that is a files home of its own (the marker, saves, settings, game
                // files) is not photo mode's fallback folder: leave the whole of it alone.
                if (pair[0].startsWith(ROOT_NAME) && looksLikeRoot(new File(r, ROOT_NAME))) {
                    if (pair[0].equals(ROOT_NAME))
                        journal.add(legacy.getAbsolutePath() + " stays (it is a files home of its own)");
                    continue;
                }
                int moved = tidyMerge(legacy, new File(r, pair[1]), r, journal);
                deleteEmptyDirs(legacy);
                File parent = legacy.getParentFile();
                if (parent != null && !sameFile(parent, r)) deleteEmptyDirs(parent);
                journal.add(legacy.getAbsolutePath()
                        + (legacy.exists() ? " stays (not empty)" : " folded into " + pair[1] + "/")
                        + ", " + moved + " file(s) moved");
            }
            tidyLegacySettings(r, journal);
            pruneDeadMusicCache(r, journal);
        }
        if (!journal.isEmpty()) {
            writeLines(new File(stateDir(), "folder_tidy.txt"), journal);
            Log.i(TAG, "user folder: legacy folders tidied: " + journal);
        }
    }

    // A folder that holds a home's own marks, not just photos and a CineCam folder.
    private static boolean looksLikeRoot(File f) {
        return new File(f, MARKER).isFile() || new File(f, "launcher_settings.json").isFile()
                || new File(f, STATE_DIR).isDirectory() || new File(f, "saves").isDirectory()
                || new File(f, "game").isDirectory() || isGameFolder(f);
    }

    // The PC launcher's settings file, wwe2k14-launcher/settings.json, as an older build wrote it in the
    // player's folder (the GRAPHICS menu's ACCEPT and the pause menu's RAMP CAMERA row; both write
    // launcher_settings.json now, gfx_menu::SettingsFile). Of its keys only ramp_camera was ever applied on
    // the phone at start (the rest were shown back by the GRAPHICS screen but never ran: the phone launcher
    // passes its own flags and --wwe2k14_use_launcher_settings=false), so only that key is carried into
    // launcher_settings.json, and only when the live file has none of its own. The legacy file itself is
    // then kept whole beside it (launcher_settings.json.1, .2, ...), never deleted and never merged over
    // live settings; with no live file yet it simply becomes launcher_settings.json. A settings.json.tmp
    // left by a cut-short write is kept the same way. The folder goes only when it is empty afterwards:
    // anything else in it (a PC launcher's backups or previews, copied over by hand) stays where it is.
    private static void tidyLegacySettings(File root, List<String> journal) {
        File dir = new File(root, "wwe2k14-launcher");
        if (!dir.isDirectory()) return;
        File legacy = new File(dir, "settings.json");
        File canonical = new File(root, "launcher_settings.json");
        if (legacy.isFile()) {
            if (canonical.isFile()) {
                Boolean ramp = jsonBool(readText(legacy), "ramp_camera");
                String live = readText(canonical);
                if (ramp != null && live != null && jsonBool(live, "ramp_camera") == null) {
                    String merged = insertBool(live, "ramp_camera", ramp);
                    if (merged == null || !writeText(canonical, merged)) {
                        journal.add(legacy.getAbsolutePath() + " stays (ramp_camera could not be carried over)");
                        return;
                    }
                    journal.add("ramp_camera=" + ramp + " carried from " + legacy.getAbsolutePath()
                            + " into launcher_settings.json");
                }
                // The driver choice the same way: a legacy copy holding one must not end up only in
                // the .1 file beside a live file that names no driver.
                if (!preserveDriverChoice(canonical, legacy, null)) {
                    journal.add(legacy.getAbsolutePath() + " stays (the driver choice could not be carried over)");
                    return;
                }
            }
            tidyMerge(legacy, canonical, root, journal);
            journal.add(legacy.getAbsolutePath()
                    + (legacy.exists() ? " stays (could not move)" : " folded into launcher_settings.json"));
        }
        File tmp = new File(dir, "settings.json.tmp");
        if (tmp.isFile()) {
            tidyMerge(tmp, new File(root, "launcher_settings.json.tmp"), root, journal);
            journal.add(tmp.getAbsolutePath()
                    + (tmp.exists() ? " stays (could not move)" : " folded into launcher_settings.json.tmp"));
        }
        deleteEmptyDirs(dir);
        if (!dir.exists()) journal.add(dir.getAbsolutePath() + " removed (empty)");
    }

    // The dead music conversion cache, mods/music/cache (no dot): an old seam (music_core.h, removed
    // in S170) would have played converted copies from there as <song file name>.wav, but nothing in
    // the app ever called it, so nothing ever read or wrote the folder. The live converted copies
    // are in mods/music/.cache (audio_import) and are never touched here, and neither are the songs
    // in mods/music itself. Only the converted-copy shape goes: a plain .wav file directly in the
    // dead folder. Anything else (another extension, a subfolder) is not ours to delete: it stays,
    // named in the journal, and the folder goes only when it is empty afterwards. Idempotent: with
    // no dead folder present it does nothing.
    private static void pruneDeadMusicCache(File root, List<String> journal) {
        File dir = new File(root, "mods/music/cache");
        if (!dir.isDirectory()) return;
        File[] kids = dir.listFiles();
        if (kids == null) {
            journal.add(dir.getAbsolutePath() + " stays (cannot be read)");
            return;
        }
        int pruned = 0;
        List<String> kept = new ArrayList<>();
        for (File kid : kids) {
            if (kid.isFile() && kid.getName().endsWith(".wav") && kid.delete()) pruned++;
            else kept.add(kid.getName());
        }
        deleteEmptyDirs(dir);
        if (pruned > 0 || !kept.isEmpty())
            journal.add(dir.getAbsolutePath() + ": " + pruned + " dead converted cop"
                    + (pruned == 1 ? "y" : "ies") + " pruned"
                    + (kept.isEmpty() ? ", folder removed"
                            : ", kept (" + String.join(", ", kept) + ")"));
    }

    private static final Pattern RAMP_CAMERA = Pattern.compile("\"ramp_camera\"\\s*:\\s*(true|false)");

    // The named true/false key in a settings file's text, or null when the file or the key is not there.
    private static Boolean jsonBool(String json, String key) {
        if (json == null) return null;
        Matcher m = ("ramp_camera".equals(key) ? RAMP_CAMERA
                : Pattern.compile("\"" + key + "\"\\s*:\\s*(true|false)")).matcher(json);
        return m.find() ? Boolean.valueOf(m.group(1)) : null;
    }

    // Adds a true/false key to a JSON object's text, leaving the rest as it was (the splice of
    // ramp_menu_core.h SetBoolKey); null when the text holds no object to add it to.
    private static String insertBool(String json, String key, boolean value) {
        int brace = json.indexOf('{');
        if (brace < 0) return null;
        int next = brace + 1;
        while (next < json.length() && " \t\r\n".indexOf(json.charAt(next)) >= 0) next++;
        boolean empty = next >= json.length() || json.charAt(next) == '}';
        return json.substring(0, brace + 1) + "\n  \"" + key + "\": " + value + (empty ? "" : ",")
                + json.substring(brace + 1);
    }

    // The named string key in a settings file's text, or null when the file or the key is not there.
    // Driver ids hold no escapes (a bundled file name, or "user:" and a folder name), so the raw value
    // is the value; anything escaped is left exactly as read and only ever written back unchanged.
    private static String jsonString(String json, String key) {
        if (json == null) return null;
        Matcher m = Pattern.compile("\"" + key + "\"\\s*:\\s*\"([^\"]*)\"").matcher(json);
        return m.find() ? m.group(1) : null;
    }

    // Sets (or adds) a string key in a JSON object's text, leaving the rest as it was; null when the
    // text holds no object to add it to.
    private static String setString(String json, String key, String value) {
        Matcher m = Pattern.compile("(\"" + key + "\"\\s*:\\s*)\"[^\"]*\"").matcher(json);
        if (m.find()) return json.substring(0, m.start()) + m.group(1) + "\"" + value + "\"" + json.substring(m.end());
        int brace = json.indexOf('{');
        if (brace < 0) return null;
        int next = brace + 1;
        while (next < json.length() && " \t\r\n".indexOf(json.charAt(next)) >= 0) next++;
        boolean empty = next >= json.length() || json.charAt(next) == '}';
        return json.substring(0, brace + 1) + "\n  \"" + key + "\": \"" + value + "\"" + (empty ? "" : ",")
                + json.substring(brace + 1);
    }

    // The winner's text with any driver key it lacks (or holds empty) taken from the loser's text.
    // A winner that already names a driver keeps its own: the newer copy's choice is the player's last.
    private static String carryDriverKeys(String winner, String loser) {
        if (winner == null || loser == null) return winner;
        String out = winner;
        for (String key : DRIVER_KEYS) {
            String have = jsonString(out, key), held = jsonString(loser, key);
            if ((have == null || have.isEmpty()) && held != null && !held.isEmpty()) {
                String merged = setString(out, key, held);
                if (merged == null) return winner;
                out = merged;
            }
        }
        return out;
    }

    // Carries the driver choice from `loser` into `winner` (both settings files) before the two are
    // settled newer-wins, so the copy that takes the plain name is the one the launcher reads the
    // choice from. The winner's mtime is put back afterwards: the carry must not make a stale copy
    // the newer one. False (and the name in `left`) when the carry could not be written: the caller
    // then leaves both files where they are instead of losing the choice.
    private static boolean preserveDriverChoice(File winner, File loser, List<String> left) {
        String winText = readText(winner), loseText = readText(loser);
        if (winText == null || loseText == null) return true;  // unreadable: the settle below reports it
        String merged = carryDriverKeys(winText, loseText);
        if (merged.equals(winText)) return true;
        long mtime = winner.lastModified();
        if (!writeText(winner, merged)) {
            if (left != null) left.add(winner.getName());
            Log.w(TAG, "user folder: could not carry the driver choice into " + winner + "; both settings files stay");
            return false;
        }
        winner.setLastModified(mtime);
        Log.i(TAG, "user folder: driver choice carried into " + winner + " from " + loser);
        return true;
    }

    private static String readText(File f) {
        try {
            return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
        } catch (IOException | RuntimeException e) {
            return null;
        }
    }

    // Whole text or nothing: written beside, then renamed over the old file (writeLines' rule).
    private static boolean writeText(File f, String text) {
        File tmp = new File(f.getPath() + ".tmp");
        try {
            Files.write(tmp.toPath(), text.getBytes(StandardCharsets.UTF_8));
            Files.move(tmp.toPath(), f.toPath(), StandardCopyOption.REPLACE_EXISTING,
                    StandardCopyOption.ATOMIC_MOVE);
            return true;
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "user folder: cannot write " + f, e);
            if (tmp.isFile()) tmp.delete();
            return false;
        }
    }

    // Moves one legacy tree into its canonical folder, keeping both copies of a name taken by different
    // content. Returns the files moved; a file that cannot move stays where it is for the next start.
    private static int tidyMerge(File src, File dst, File destRoot, List<String> journal) {
        if (src.isDirectory()) {
            if (!dst.isDirectory() && !dst.mkdirs()) return 0;
            File[] kids = src.listFiles();
            if (kids == null) return 0;
            int n = 0;
            for (File kid : kids) n += tidyMerge(kid, new File(dst, kid.getName()), destRoot, journal);
            return n;
        }
        File target = dst;
        if (target.exists()) {
            if (target.isFile() && target.length() == src.length() && target.lastModified() == src.lastModified()) {
                src.delete();  // the same copy is already there (size and mtime, the migration's own rule)
                return 0;
            }
            for (int i = 1; target.exists(); i++) target = new File(dst.getPath() + "." + i);
            journal.add("kept both copies of " + dst.getName() + ": the legacy one is " + target.getName());
        }
        if (src.renameTo(target)) return 1;
        if (destRoot.getUsableSpace() < src.length() + (64L << 20)) return 0;
        if (!copyVerified(src, target, src.length())) return 0;
        src.delete();
        return 1;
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
            // The state folder and the logs folder never move with a root: the state lives in 0/WWE 2K14/.launcher
            // (stateDir), and the logs move on their own into the new root's logs/ (mergeLogsDir, below). Moving
            // either here would leave a stale copy of the state, or logs, under the new root.
            if (isDriverMarker(name)) {  // a stale session marker: never merged in (see isDriverMarker)
                if (kid.delete()) journal.add("stale driver marker removed, not merged: " + kid.getAbsolutePath());
                continue;
            }
            if (itemTop.contains(name) || name.equals(CHOICE_FILE) || name.equals(MOVE_FILE) || name.equals(MARKER)
                    || name.equals(STATE_DIR) || name.equals("logs")
                    || name.endsWith(STAGING) || name.endsWith(".tmp") || isGameFile(kid)) continue;
            int r = mergeOne(kid, new File(dest, name), dest, journal);
            if (r != MERGE_OK) return r;
        }
        return MERGE_OK;
    }

    // One logs move: every entry of the old logs folder into the new one, newer wins per file (mergeOne). The newest
    // run's game log (wwe2k14_NNN.log and its rotated parts) is COPIED, not moved: the SDK numbers its next log from
    // the newest one still beside the working folder it ran in, so taking it out of that folder would restart the
    // numbering at 001 and the next run's log and tables would overwrite the moved ones. A source that is not
    // there, or already the new folder, is nothing to do; one that cannot be read defers the whole migration.
    private static int mergeLogsDir(File oldLogs, File newLogs, List<String> journal) {
        if (!oldLogs.exists()) return MERGE_OK;
        if (!oldLogs.isDirectory() || !oldLogs.canRead() || oldLogs.listFiles() == null) {
            Log.i(TAG, "user folder: migration waits for " + oldLogs + ": it is there but cannot be read "
                    + "(All files access may be off); it will be retried at the next start");
            journal.add("deferred source (not readable): " + oldLogs.getAbsolutePath());
            return MERGE_DEFER;
        }
        try {
            String s = oldLogs.getCanonicalPath(), d = newLogs.getCanonicalPath();
            if (s.equals(d) || d.startsWith(s + File.separator) || s.startsWith(d + File.separator)) return MERGE_OK;
        } catch (IOException e) {
            return MERGE_DEFER;
        }
        if (!newLogs.isDirectory() && !newLogs.mkdirs()) {
            Log.w(TAG, "user folder: cannot make " + newLogs + ": migration waits for the next start");
            return MERGE_DEFER;
        }
        int newest = newestGameLog(oldLogs);
        File[] kids = oldLogs.listFiles();
        if (kids == null) return MERGE_DEFER;
        for (File kid : kids) {
            if (kid.getName().endsWith(STAGING) || kid.getName().endsWith(".tmp")) continue;
            int r;
            if (isNewestGameLog(kid, newest)) r = copyOnly(kid, new File(newLogs, kid.getName()), newLogs, journal);
            else r = mergeOne(kid, new File(newLogs, kid.getName()), newLogs, journal);
            if (r != MERGE_OK) return r;
        }
        journal.add("logs moved to " + newLogs.getAbsolutePath()
                + (newest >= 0 ? " (newest game log " + newest + " copied to the new logs as the numbering anchor)" : ""));
        return MERGE_OK;
    }

    // The old root's numbering anchor, once its verified copy is in the new logs folder: the old copy
    // anchors nothing (no game runs with the old root as its working folder any more), so it goes with the
    // folder. A copy whose counterpart in the new logs folder did not verify stays, and the folder stays
    // with it. The merge itself still copies the newest game log, never moves it (mergeLogsDir): the copy
    // in the new logs folder is the numbering anchor now, and this only clears the leftover behind.
    private static void removeAnchorCopies(File oldLogs, File newLogs, List<String> journal) {
        int newest = newestGameLog(oldLogs);
        if (newest < 0) return;
        File[] kids = oldLogs.listFiles();
        if (kids == null) return;
        for (File kid : kids) {
            if (!isNewestGameLog(kid, newest)) continue;
            File dst = new File(newLogs, kid.getName());
            if (dst.isFile() && dst.length() == kid.length() && dst.lastModified() == kid.lastModified()) {
                if (kid.delete()) journal.add("old anchor copy removed from the old root's logs: " + kid.getName());
            } else {
                journal.add("old anchor copy kept in the old root's logs (its copy did not verify): " + kid.getName());
            }
        }
    }

    // The newest run's number in a logs folder (wwe2k14_NNN.log), or -1 when there is no game log.
    private static int newestGameLog(File logs) {
        int best = -1;
        File[] kids = logs.listFiles();
        if (kids == null) return -1;
        for (File kid : kids) {
            String n = kid.getName();
            if (!kid.isFile() || !n.startsWith("wwe2k14_") || !n.endsWith(".log")) continue;
            String stem = n.substring(0, n.length() - 4);
            if (stem.indexOf('.') >= 0) continue;  // a rotated part (wwe2k14_NNN.M.log), not the run's own log
            try {
                int v = Integer.parseInt(stem.substring("wwe2k14_".length()));
                if (v > best) best = v;
            } catch (NumberFormatException ignored) {
                // not a numbered run log: the anchor does not apply to it
            }
        }
        return best;
    }

    // True when the file is the newest run's game log, or one of its rotated parts: the numbering anchor.
    // The names are zero-padded to three digits (wwe2k14_039.log, wwe2k14_039.1.log).
    private static boolean isNewestGameLog(File kid, int newest) {
        if (newest < 0 || !kid.isFile()) return false;
        String n = kid.getName(), base = String.format(java.util.Locale.ROOT, "wwe2k14_%03d", newest);
        if (n.equals(base + ".log")) return true;
        if (!n.startsWith(base + ".") || !n.endsWith(".log")) return false;
        String mid = n.substring(base.length() + 1, n.length() - 4);
        return !mid.isEmpty() && mid.chars().allMatch(Character::isDigit);
    }

    // Copies a file or folder into its destination, newer wins, and leaves the source alone (the anchor's copy).
    // A copy that does not verify defers the migration, the source untouched.
    private static int copyOnly(File src, File dst, File destRoot, List<String> journal) {
        if (dst.exists()) {
            if (src.isDirectory() != dst.isDirectory()) {
                Log.w(TAG, "user folder: migration waits: " + src + " and " + dst + " are not the same kind");
                return MERGE_DEFER;
            }
            if (src.isFile()) {
                if (src.length() == dst.length() && src.lastModified() == dst.lastModified()) return MERGE_OK;
                if (src.lastModified() <= dst.lastModified()
                        && !(src.lastModified() == dst.lastModified() && src.length() > dst.length())) return MERGE_OK;
            }
        }
        long need = sizeOf(src);
        if (destRoot.getUsableSpace() < need + (64L << 20)) return MERGE_NOSPACE;
        if (!copyVerified(src, dst, need)) return MERGE_DEFER;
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
        // Two settings files: the driver choice in the losing copy is carried into the winner first;
        // if that cannot be written the migration defers instead of dropping the choice.
        if (dst.getName().equals(SETTINGS_FILE)) {
            boolean srcWins = src.lastModified() > dst.lastModified()
                    || (src.lastModified() == dst.lastModified() && src.length() > dst.length());
            if (!preserveDriverChoice(srcWins ? src : dst, srcWins ? dst : src, null)) return MERGE_DEFER;
        }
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

    // True when the child sits inside the parent (a folder inside the one the files are in now).
    private static boolean isInside(File child, File parent) {
        try {
            String c = child.getCanonicalPath(), p = parent.getCanonicalPath();
            return c.startsWith(p + File.separator);
        } catch (IOException e) {
            return child.getAbsolutePath().startsWith(parent.getAbsolutePath() + File.separator);
        }
    }

    /**
     * Moves the player's items and every working file to `target` (null = back to the default folder, the game
     * folder when it is known) and makes it the choice. The player's items never merge (S113 review,
     * main session decision 7): an item with content in both places stops the move before anything changes, naming every such item; an
     * item ours lacks is used as the target has it; an item only ours has moves. The working entries (every
     * other top-level entry: launcher_settings.json, touch_layout.txt, logs/, trons/, cases/,
     * save_snapshots/, logo_backups/, logo_import/, viewer/, importer/, cinecam/, update/, the save
     * set-asides (saves.before_restore, saves.before_restore_old, saves.before_restore.incoming) and the
     * markers) merge per
     * file instead, so the whole home moves and nothing working is left in the old root: a collision with
     * different contents keeps both copies, the newer under the plain name and the older beside it with a
     * .1 suffix, and only an identical duplicate (size and mtime) is dropped. The state folder, the root
     * marker, game files at the root and stopped .moving copies stay where they are. Renames where the
     * storage allows, else copies verified against the source before it goes (free space checked first).
     * The journal holds the target, the items and working entries taken on, and (written just before the choice) the originals to delete; the
     * choice written is the move's one commit point: before it every way out puts back what was moved, after it the originals are deleted,
     * by this run or by the next start (decision 8). resume = finishing a move an app kill interrupted (LauncherActivity.onCreate).
     */
    static synchronized Result move(Context c, File target, boolean resume, Progress progress) {
        migrateIfNeeded(c);
        boolean indonesian = isIndonesian(c);  // the language for every message below (read once per move)
        File state = stateDir();
        File journal = new File(state, MOVE_FILE);
        String to = choiceForTarget(c, target);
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

    // "Back to the default folder": the game folder when it is known, else 0/WWE 2K14 (a fresh install with no game
    // files picked yet). The choice that goes with it: "game" for the game folder, "default" for 0/WWE 2K14.
    private static String defaultMoveChoice(Context c) { return gameDir(c) != null ? GAME : DEFAULT; }

    // The choice that goes with a move target: "game" when the target is the game folder (its folder is the
    // home), else the target's path (or the default home when there is no target). The SAVES page's "USE GAME
    // FOLDER" button passes the game folder itself; without this the choice would be the folder's path, and
    // the next start would read it as a picked folder instead of the game folder.
    private static String choiceForTarget(Context c, File target) {
        if (target == null) return defaultMoveChoice(c);
        File g = gameDir(c);
        return g != null && sameFile(target, g) ? GAME : target.getAbsolutePath();
    }

    private static File defaultMoveTarget(Context c) {
        File g = gameDir(c);
        return g != null ? g : defaultDir();
    }

    private static Result moveImpl(Context c, File state, File journal, File target, List<String> resumed, Progress progress,
            boolean indonesian) throws IOException {
        String from = choice(c), to = choiceForTarget(c, target);
        boolean fromShared = isShared(from), toShared = target != null;
        File game = gameDir(c);
        File fromRoot = fromShared ? new File(from)
                : GAME.equals(from) ? (game != null ? game : defaultDir()) : defaultDir();
        File toRoot = toShared ? target : defaultMoveTarget(c);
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
            commit(toRoot, to, indonesian);
            journal.delete();
            return new Result(true, pick(indonesian, "Your files are in ", "File kamu ada di ") + toRoot + ".");
        }
        if (b.startsWith(a + File.separator) || a.startsWith(b + File.separator))
            return new Result(false, pick(indonesian, "Choose a folder outside the one your files are in now: nothing was changed.", "Pilih folder di luar folder tempat file kamu sekarang: tidak ada yang diubah."));
        // A root that cannot be reached (a picked folder that is gone, or a game folder that is not there any more):
        // the move still runs for what is here, and says what did not come.
        boolean unreachable = (fromShared && !fromRoot.isDirectory()) || (GAME.equals(from) && game == null);
        String fromName = GAME.equals(from) && game == null
                ? pick(indonesian, "the game folder (not found)", "folder game (tidak ditemukan)") : fromRoot.getAbsolutePath();

        // The items this move took on before an app kill (the journal's "item" lines): their content in the target is ours, arrived.
        Set<Integer> ours = new HashSet<>();
        Set<String> oursWork = new HashSet<>();
        if (resumed != null)
            for (String l : resumed) {
                if (l.startsWith(ITEM)) ours.add(Integer.parseInt(l.substring(ITEM.length()).trim()));
                else if (l.startsWith(WORK)) {
                    String name = l.substring(WORK.length()).trim();
                    if (!name.isEmpty() && name.indexOf('/') < 0 && !name.equals("..")) oursWork.add(name);
                }
            }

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
        // Every working entry besides the player's items, planned per file (planWorking): the settings,
        // the logs, the trons, the cases, the snapshots, the importer and viewer folders and the rest of
        // the home move with the items, merging into whatever the target already holds.
        List<File[]> preserve = new ArrayList<>();  // a target file kept beside (.1) for a newer incoming one
        // The driver choice as both roots hold it now (the old root's first: it is the live one). The
        // working merge settles the two settings files newer-wins, so after the commit the choice is
        // put back into the new root's settings if the winning copy holds none.
        String[] driverKeys = new String[DRIVER_KEYS.length];
        for (File settings : new File[] {new File(fromRoot, SETTINGS_FILE), new File(toRoot, SETTINGS_FILE)}) {
            String text = readText(settings);
            for (int i = 0; i < DRIVER_KEYS.length; i++)
                if (driverKeys[i] == null || driverKeys[i].isEmpty()) driverKeys[i] = jsonString(text, DRIVER_KEYS[i]);
        }
        List<String> workNames = new ArrayList<>();
        Set<String> itemNames = new HashSet<>();
        for (String[] item : ITEMS) itemNames.add(item[1]);
        File[] top = fromRoot.listFiles();
        if (top != null) {
            java.util.Arrays.sort(top, (x, y) -> x.getName().compareTo(y.getName()));
            for (File kid : top) {
                String name = kid.getName();
                if (isDriverMarker(name)) {  // a session marker of the old root: it does not move (see isDriverMarker)
                    if (kid.delete()) Log.i(TAG, "user folder: stale driver marker removed, not moved: " + kid);
                    continue;
                }
                if (itemNames.contains(name) || name.equals(STATE_DIR) || name.equals(MARKER)
                        || name.equals(CHOICE_FILE) || name.equals(MOVE_FILE) || name.equals(".wwe2k14_probe")
                        || name.endsWith(STAGING) || isGameFile(kid)) continue;
                workNames.add(name);
                planWorking(kid, new File(toRoot, name), ops, arrived, preserve);
            }
        }
        if (!oursWork.isEmpty())
            Log.i(TAG, "user folder: resuming a move that took on working entries " + oursWork);
        List<String> plan = new ArrayList<>();
        plan.add(to);
        for (int k : items) plan.add(ITEM + k);
        for (String name : workNames) plan.add(WORK + name);
        if (!writeLines(journal, plan)) return new Result(false, pick(indonesian, "The WWE 2K14 folder is not writable: nothing was moved.", "Folder WWE 2K14 tidak bisa ditulis: tidak ada yang dipindahkan."));

        // Renames first (the same storage: instant); what cannot be renamed is copied. Until the choice is written every way out (a
        // failure, an exception, the choice itself not written) puts back the renames and deletes the copies (the finally below): the
        // old place stays whole and stays the choice.
        List<File[]> renamed = new ArrayList<>(), copy = new ArrayList<>();
        List<File> copied = new ArrayList<>();
        List<File[]> preserved = new ArrayList<>();       // target files renamed beside (.1), put back on a way out
        List<File[]> preservedCopied = new ArrayList<>(); // the same by verified copy, the original then deleted
        File part = null;  // the copy being made
        long need = 0;
        boolean committed = false;
        try {
            // A target file a newer incoming file replaces is kept beside it first, so the incoming rename
            // or copy can never overwrite the only copy of it. A kill after this and before the choice is
            // resumed by re-planning: the plain name is free then, and the .1 copy stays kept beside it.
            for (File[] op : preserve) {
                deleteTree(staging(op[1]));
                if (op[0].renameTo(op[1])) { preserved.add(op); continue; }
                long size = sizeOf(op[0]);
                if (toRoot.getUsableSpace() < size + (64L << 20))
                    throw new IOException(pick(indonesian, "not enough free storage to keep ", "ruang kosong tidak cukup untuk menyimpan ") + op[0]);
                if (!copyVerified(op[0], op[1], size))
                    throw new IOException(pick(indonesian, "could not keep ", "tidak bisa menyimpan ") + op[0]);
                deleteTree(op[0]);
                preservedCopied.add(op);
            }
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
                if (!verifyTree(op[0], part))
                    throw new IOException(pick(indonesian, "the copy of ", "salinan ") + op[0]
                            + pick(indonesian, " did not verify", " tidak terverifikasi"));
                if (!part.renameTo(op[1])) throw new IOException(pick(indonesian, "could not finish ", "tidak bisa menyelesaikan ") + op[1]);
                part = null;
                copied.add(op[1]);
            }
            // (decision 8) the originals to delete go into the journal before the choice: a kill after the choice leaves them to the next start
            List<String> last = new ArrayList<>(plan);
            for (File[] op : copy) last.add(DELETE + op[0].getAbsolutePath());
            for (File f : arrived) last.add(DELETE + f.getAbsolutePath());
            if (!writeLines(journal, last)) throw new IOException(pick(indonesian, "could not write the journal in ", "tidak bisa menulis jurnal di ") + state);
            commit(toRoot, to, indonesian);
            committed = true;
        } catch (IOException e) {
            Log.w(TAG, "user folder: move failed", e);
            return new Result(false, pick(indonesian, "Your files could not be moved (", "File kamu tidak bisa dipindahkan (") + e.getMessage() + pick(indonesian, "). Nothing was changed.", "). Tidak ada yang diubah."));
        } finally {
            if (!committed) {
                if (part != null) deleteTree(part);
                for (File f : copied) deleteTree(f);
                undo(renamed);
                // The kept-beside target files go back under their plain names, newest first.
                for (int i = preservedCopied.size() - 1; i >= 0; --i) {
                    File[] op = preservedCopied.get(i);
                    if (!op[1].renameTo(op[0]) && copyVerified(op[1], op[0], sizeOf(op[1]))) deleteTree(op[1]);
                }
                undo(preserved);
            }
        }
        for (File[] op : copy) deleteTree(op[0]);  // the originals of the copies (the new place is already the choice)
        for (File f : arrived) deleteTree(f);
        for (int k = 0; k < ITEMS.length; k++) {
            File src = item(fromRoot, fromShared, k);
            if (k != SAVES) deleteEmptyDirs(src);  // (the old save folder keeps its cache)
        }
        for (String name : workNames) deleteEmptyDirs(new File(fromRoot, name));
        journal.delete();
        // The driver choice, put back if the settings merge left the new root's copy without one.
        boolean driverCarried = true;
        {
            File settings = new File(toRoot, SETTINGS_FILE);
            String text = readText(settings);
            if (text != null) {
                String merged = text;
                for (int i = 0; i < DRIVER_KEYS.length; i++) {
                    String have = jsonString(merged, DRIVER_KEYS[i]);
                    if ((have == null || have.isEmpty()) && driverKeys[i] != null && !driverKeys[i].isEmpty()) {
                        String next = setString(merged, DRIVER_KEYS[i], driverKeys[i]);
                        if (next == null) { driverCarried = false; break; }
                        merged = next;
                    }
                }
                if (driverCarried && !merged.equals(text)) driverCarried = writeText(settings, merged);
                if (driverCarried && !merged.equals(text))
                    Log.i(TAG, "user folder: driver choice carried into " + settings + " after the move");
            } else if (driverKeys[0] != null && !driverKeys[0].isEmpty()) {
                driverCarried = false;  // no settings file arrived to carry it in: say so below
            }
        }
        Log.i(TAG, "user folder: now " + toRoot + ": " + ops.size() + " moved, " + workNames.size()
                + " working entr(ies) (" + copy.size()
                + " copied, " + (need >> 20) + " MB), " + arrived.size() + " arrived before, " + used.size() + " used as found");
        StringBuilder msg = new StringBuilder(pick(indonesian, "Your files are now in ", "File kamu sekarang ada di ") + toRoot + ".");
        if (unreachable) msg.append(pick(indonesian, " Nothing came from ", " Tidak ada yang berasal dari ")).append(fromName).append(pick(indonesian, ": it could not be reached, so whatever is there stays there.", ": folder itu tidak bisa dijangkau, jadi apa pun yang ada di sana tetap di sana."));
        if (!used.isEmpty()) msg.append(pick(indonesian, " Already there and used as they are: ", " Sudah ada di sana dan dipakai apa adanya: ")).append(String.join(", ", used)).append(".");
        if (!driverCarried) msg.append(pick(indonesian,
                " Your GPU driver choice could not be carried over: pick it again under GRAPHICS.",
                " Pilihan driver GPU kamu tidak bisa dibawa: pilih lagi di GRAFIS."));
        return new Result(true, msg.toString());
    }

    // One working entry planned into the target, per file: a free name is one op whole; two folders merge
    // child by child; two files keep both copies (the newer under the plain name, the older beside it with
    // a .1 suffix, planned as a preserve op for the target's copy); an identical duplicate is an original
    // to delete once the choice is written (arrived), which is also what a resumed move finds when its
    // copy had already arrived whole, or beside the plain name, before the kill.
    private static void planWorking(File src, File dst, List<File[]> ops, List<File> arrived,
            List<File[]> preserve) {
        if (!dst.exists()) { ops.add(new File[] {src, dst}); return; }
        if (src.isDirectory() && dst.isDirectory()) {
            File[] kids = src.listFiles();
            if (kids == null) return;  // unreadable: it stays, and the move says the root could not be reached only for the root itself
            java.util.Arrays.sort(kids, (x, y) -> x.getName().compareTo(y.getName()));
            for (File kid : kids) planWorking(kid, new File(dst, kid.getName()), ops, arrived, preserve);
            return;
        }
        if (src.isFile() && dst.isFile()) {
            if (identical(src, dst)) { arrived.add(src); return; }
            if (src.lastModified() > dst.lastModified()) {
                preserve.add(new File[] {dst, freeSuffix(dst)});
                ops.add(new File[] {src, dst});
                return;
            }
            File beside = suffixFor(src, dst);
            if (beside == null) arrived.add(src);
            else ops.add(new File[] {src, beside});
            return;
        }
        ops.add(new File[] {src, freeSuffix(dst)});  // a folder where a file sits, or the other way round
    }

    // The choice written (the move's commit point); a root gets the marker that makes it a files folder of ours first.
    // The game folder is recorded with a "game" choice, so the next start finds it again; any other choice clears it.
    private static void commit(File root, String choice, boolean indonesian) throws IOException {
        try (OutputStream o = new FileOutputStream(new File(root, MARKER))) {
            o.write("WWE 2K14 files folder (the app's saves, mods, DLC, game folder, screenshots)\n".getBytes(StandardCharsets.UTF_8));
        }
        if (!writeLine(new File(stateDir(), CHOICE_FILE), choice))
            throw new IOException(pick(indonesian, "could not write the choice in ", "tidak bisa menulis pilihan di ") + stateDir());
        if (GAME.equals(choice)) writeGameFolderRecord(root);
        else writeGameFolderRecord(null);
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
