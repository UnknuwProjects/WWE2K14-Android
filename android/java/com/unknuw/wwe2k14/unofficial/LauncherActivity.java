// wwe2k14 Android port (Session 71, ANDROID_PLAN F3 / F4 / F7): the launcher's activity, the app's entry point. The
// launcher itself is native (src/launcher_mobile, liblauncher.so: Dear ImGui on SDL, the PC launcher's look); this class
// does what only Android can: the file pickers (the game file, DLC, save import / export), the share sheet, the
// update check's web request, and starting the game. The native side calls the j* methods on SDL's thread and gets
// answers through nativeEvent (kinds = mobile_platform.h Event::Kind).
//
// The game runs in its own process (GameActivity, android:process=":game"): PLAY starts it and closes the launcher, so
// each game starts fresh and the launcher's memory is free for it.
package com.unknuw.wwe2k14.unofficial;

import android.app.ActivityManager;
import android.app.AlertDialog;
import android.app.ApplicationExitInfo;
import android.content.ClipData;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.ImageDecoder;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.text.InputType;
import android.util.Log;
import android.webkit.MimeTypeMap;
import android.widget.EditText;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.concurrent.ConcurrentHashMap;
import java.util.Date;
import java.util.List;
import java.util.Locale;

import org.libsdl.app.SDLActivity;

public class LauncherActivity extends SDLActivity {
    private static final String TAG = "wwe2k14";
    // mobile_platform.h Event::Kind
    static final int EV_GAME_PICKED = 0, EV_DLC_ADDED = 1, EV_SAVES_EXPORTED = 2, EV_SAVES_IMPORTED = 3, EV_UPDATE = 4,
            EV_BACK = 5, EV_MESSAGE = 6, EV_DRIVER_IMPORTED = 7, EV_UPDATE_PROGRESS = 8, EV_UPDATE_DOWNLOADED = 9;
    private static final int REQ_GAME = 7101, REQ_DLC = 7102, REQ_EXPORT = 7103, REQ_IMPORT = 7104, REQ_DRIVER = 7105;
    // Session 98 (IMPORT TRON PREVIEWS): the PC launcher's EXPORT FOR PHONE zip; the native side reads it in place (jOpenFd)
    static final int EV_TRONZIP_PICKED = 10;
    private static final int REQ_TRONZIP = 7106;
    // Lane 286 (custom music on the phone): songs picked into a folder (EV_SONGS_ADDED: a = what happened, b = the theme stem, "" = new
    // songs) and a text typed in a dialog (EV_TEXT: a = the text, b = the tag the native side gave; ok = false: cancelled).
    static final int EV_SONGS_ADDED = 11, EV_TEXT = 12;
    private static final int REQ_SONGS = 7107;
    // S113 ANDSTORE: where the player's own files live (UserFolder.java). EV_USER_FOLDER ends a change (ok = it changed, a = what happened,
    // "" = cancelled); REQ_FOLDER = the folder picker, REQ_STORAGE = Android 9 / 10's storage permission question.
    static final int EV_USER_FOLDER = 13;
    private static final int REQ_FOLDER = 7108, REQ_STORAGE = 7109;
    // S113 ANDLOGO: pictures picked for MODS > LOGOS, copied into the launcher's staging folder (EV_LOGOS_PICKED: a = what happened; ok = at
    // least one). = mobile_platform.h Event::kLogosPicked (tools\tests\logo_phone_test.cpp checks the number).
    static final int EV_LOGOS_PICKED = 14;
    private static final int REQ_LOGOS = 7110;
    // S114 TRONSPHONE: one video picked for MODS > TRONS, copied into the launcher's staging folder (EV_VIDEO_PICKED: ok = copied, a = the
    // copy's file name or why not, b = the purpose the launcher gave). = mobile_platform.h Event::kVideoPicked.
    static final int EV_VIDEO_PICKED = 15;
    // v0.6.0 (driver packs): a driver feed's GitHub answer (EV_DRIVER_FEED: ok = fetched, a = the releases list,
    // b = its address). = mobile_platform.h Event::kDriverFeed.
    static final int EV_DRIVER_FEED = 16;
    private static final int REQ_VIDEO = 7111;
    private static final String[] VIDEO_EXTS = {".mp4", ".mov", ".mkv", ".bik2"};  // the files the game plays as a tron (src\tron_slots_core.h kTronExts)
    private String pendingLogoDir;  // the staging folder of the picture picker that is open
    private String pendingFolder;  // the shared folder waiting for All files access
    private boolean askedAccess;   // the system's All files access screen (or Android 9 / 10's question) is open for pendingFolder
    // (review) the activity has paused since the access screen was asked for: only the onResume after that is the way back from it. The
    // folder picker's answer (onActivityResult) is delivered just before an onResume of its own, which must not read "not allowed".
    private boolean leftForAccess;
    private long moveSaidAt;       // when the last progress line of a move was sent (the move's thread only)
    // S113 ANDSTORE review: copies into the player's folder still running (ADD DLC, songs, IMPORT SAVE: each on its own thread, into a
    // folder the native side named before). A move waits for them (startMove); the native side keeps those buttons off while a move runs.
    // A guard: the structural form is one writer lane for the player's folder that resolves the folder when it runs.
    private static final java.util.concurrent.atomic.AtomicInteger copiesRunning = new java.util.concurrent.atomic.AtomicInteger();
    private static final String[] SONG_EXTS = {".mp3", ".m4a", ".wav", ".flac", ".wma", ".aac", ".ogg", ".opus", ".oga", ".mp4"};  // = audio_import::kExts
    // What the audio picker is for (lane 297): "@library" / "@new" = several files, each keeps its name; digits = one file saved as <id>.<ext> (a wrestler's theme).
    // The whole value travels back in the answer (EV_SONGS_ADDED's b), so the launcher knows the purpose even if it was recreated meanwhile.
    private String pendingStem = "";

    static native void nativeEvent(int kind, boolean ok, String a, String b);

    private String pendingDir;  // the DLC / save folder of the picker that is open
    private boolean startingGame;
    private OnBackInvokedCallback backCallback;

    @Override
    protected String[] getLibraries() {
        return new String[] {"c++_shared", "launcher"};
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // Session 95: the icon tapped while a game runs brings that game forward; a second launcher here would only start a second
        // game over it. The process ends here, so SDL's onCreate never runs.
        // Session 98: except while BUILD TRON PREVIEWS is past the game's boot (it needs no screen then: TronExportService): the
        // launcher opens over it and shows the progress (mobile_main.cpp TronsPoll). During the boot the game comes forward as before.
        if (!getIntent().getBooleanExtra(GameActivity.EXTRA_FROM_GAME, false) && gameProcessAlive() && !tronExportPastBoot()) {
            Log.i(TAG, "the game is running: bringing it forward");
            startActivity(new Intent(this, GameActivity.class).putExtra(GameActivity.EXTRA_BRING_BACK, true));
            finish();
            overridePendingTransition(0, 0);
            android.os.Process.killProcess(android.os.Process.myPid());
            return;
        }
        writeLastGameExit();  // Session 73: before the native launcher starts (it reads the file at its start)
        writeLastLauncherExit();  // Session 95 (LADDER): the launcher's own process
        UserFolder.migrateIfNeeded(this);  // the storage move: old installs are folded into the one root once, before the move resume below
        if (savedInstanceState != null) {  // Session 95 (LADDER)
            pendingDir = savedInstanceState.getString("pendingDir");
            String st = savedInstanceState.getString("pendingStem");
            if (st != null) pendingStem = st;
            pendingFolder = savedInstanceState.getString("pendingFolder");  // S113 ANDSTORE
            askedAccess = savedInstanceState.getBoolean("askedAccess");
            leftForAccess = askedAccess;  // (a rebuilt activity was away)
        }
        super.onCreate(savedInstanceState);
        if (savedInstanceState == null && getIntent().getBooleanExtra(GameActivity.EXTRA_RESTART_GAME, false)) {
            // v0.6.0: the settings panel restarted the game for new settings. The native launcher auto-PLAYs once
            // at its start when it finds this marker (mobile_main.cpp ResumeAfterRestart, beside the precompile
            // resume): it deletes the marker first, so a refused PLAY never loops and the player just stays here
            // with the reason. Nothing else writes this file.
            try (FileOutputStream out = new FileOutputStream(new File(filesDir(), "restart_play.txt"))) {
                out.write("restart\n".getBytes(StandardCharsets.UTF_8));
            } catch (Exception e) {
                Log.w(TAG, "launcher: cannot write the restart marker, PLAY stays manual", e);
            }
        }
        HighRefresh.ask(this, "launcher");  // S112 SCROLLFEEL: the screen's fastest mode for the launcher window (OPPO holds 60 otherwise)
        // Back = the launcher's own page back (the main page leaves the app). Android 13+ with predictive back
        // (the manifest opts in) sends it here; older versions send the Back key to SDL, which the native side reads.
        if (Build.VERSION.SDK_INT >= 33) {
            backCallback = () -> event(EV_BACK, true, null, null);
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT, backCallback);
        }
        // S113 ANDSTORE: a move of the player's files that an app kill interrupted is finished now (the launcher shows "moving" meanwhile).
        String unfinished = UserFolder.moving(this);
        if (unfinished != null) startMove(unfinished.equals(UserFolder.DEFAULT) || unfinished.equals(UserFolder.GAME) ? null : new File(unfinished), true);
    }

    // Session 95 (LADDER): the folder a picker is for (DLC, saves, drivers) is kept when Android recreates this activity while the
    // picker is open (rotation, memory pressure); it used to come back null and the copy crashed or went nowhere.
    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        if (pendingDir != null) out.putString("pendingDir", pendingDir);
        out.putString("pendingStem", pendingStem);
        if (pendingFolder != null) out.putString("pendingFolder", pendingFolder);  // S113 ANDSTORE
        out.putBoolean("askedAccess", askedAccess);
    }

    @Override
    protected void onDestroy() {
        if (Build.VERSION.SDK_INT >= 33 && backCallback != null)
            getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback(backCallback);
        super.onDestroy();
        // A fresh process for the next launcher start (SDL's state is per process). The game, if starting, has its own.
        if (isFinishing()) android.os.Process.killProcess(android.os.Process.myPid());
    }

    // Session 95 (LADDER): how Android ended the launcher's own process the last time (writeLastGameExit reads only ":game"). A launcher
    // that died of a crash or low memory left nothing behind. logs/last_launcher_exit.txt goes into the shared zip.
    private void writeLastLauncherExit() {
        if (Build.VERSION.SDK_INT < 30) return;
        try {
            ActivityManager am = getSystemService(ActivityManager.class);
            List<ApplicationExitInfo> exits = am.getHistoricalProcessExitReasons(getPackageName(), 0, 8);
            for (ApplicationExitInfo e : exits) {
                if (e.getProcessName() == null || !e.getProcessName().equals(getPackageName())) continue;
                int r = e.getReason();
                // (a normal end is the launcher killing its own process after a PLAY: EXIT_SELF / SIGNALED 9 / USER_REQUESTED: not recorded)
                boolean bad = r == ApplicationExitInfo.REASON_CRASH || r == ApplicationExitInfo.REASON_CRASH_NATIVE
                        || r == ApplicationExitInfo.REASON_LOW_MEMORY || r == ApplicationExitInfo.REASON_ANR
                        || r == ApplicationExitInfo.REASON_INITIALIZATION_FAILURE;
                if (!bad) return;
                File logs = UserFolder.logsDir(this);
                if (!logs.isDirectory() && !logs.mkdirs()) return;
                String text = "time: " + new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date(e.getTimestamp()))
                        + "\nreason_code: " + r + "\nstatus: " + e.getStatus() + "\ndescription: " + e.getDescription()
                        + "\nimportance: " + e.getImportance() + "\n";
                try (OutputStream out = new FileOutputStream(new File(logs, "last_launcher_exit.txt"))) {
                    out.write(text.getBytes(StandardCharsets.UTF_8));
                }
                return;
            }
        } catch (Exception e) {
            Log.w(TAG, "could not read the launcher's last exit", e);
        }
    }

    private boolean gameProcessAlive() { return processAlive(":game"); }

    // Is this app's process with that name ending (":game", ":viewer") alive.
    private boolean processAlive(String suffix) {
        ActivityManager am = getSystemService(ActivityManager.class);
        List<ActivityManager.RunningAppProcessInfo> running = am != null ? am.getRunningAppProcesses() : null;
        if (running == null) return false;
        for (ActivityManager.RunningAppProcessInfo p : running)
            if (p.processName != null && p.processName.endsWith(suffix)) return true;
        return false;
    }

    // Session 98: the launcher's marker of a running tron export (mobile_main.cpp TronsPendingPath) and the export's own progress
    // past the boot (src/tron_export.h writes "running" once it has started decoding).
    private boolean tronExportPastBoot() {
        File files = filesDir();
        if (!new File(files, "trons_pending.txt").isFile()) return false;
        TronExportService.Progress p = TronExportService.Progress.read(new File(files, "trons").getAbsolutePath());
        return p != null && (p.exporting() || p.finished());
    }

    /** Session 98: is the game's process (":game") alive (the launcher's view of a running tron export). */
    public boolean jGameAlive() { return gameProcessAlive(); }

    /** Session 98 (review): STOP on a stuck tron export - ends the game's process (same app, same user: allowed). */
    public void jKillGame() {
        ActivityManager am = getSystemService(ActivityManager.class);
        List<ActivityManager.RunningAppProcessInfo> running = am != null ? am.getRunningAppProcesses() : null;
        if (running == null) return;
        for (ActivityManager.RunningAppProcessInfo p : running)
            if (p.processName != null && p.processName.endsWith(":game")) {
                Log.i(TAG, "launcher: stopping the game's process " + p.pid + " (a stuck tron export)");
                android.os.Process.killProcess(p.pid);
            }
    }

    private static void event(int kind, boolean ok, String a, String b) {
        try {
            nativeEvent(kind, ok, a, b);
        } catch (UnsatisfiedLinkError e) {
            Log.w(TAG, "launcher: native side not loaded", e);
        }
    }

    // Session 73: how Android says the last game process (":game") ended - a native crash, a low-memory kill, not
    // responding, killed... (ApplicationExitInfo, Android 11+) - into logs/last_game_exit.txt for the native launcher
    // (phone_check.h LastRun) and the shared logs; a native crash's tombstone / an ANR's traces as
    // logs/last_game_exit_trace.bin. Each exit written once (its time kept in logs/last_game_exit.seen).
    private void writeLastGameExit() {
        if (Build.VERSION.SDK_INT < 30) return;
        try {
            ActivityManager am = getSystemService(ActivityManager.class);
            List<ApplicationExitInfo> exits = am.getHistoricalProcessExitReasons(getPackageName(), 0, 8);
            ApplicationExitInfo game = null;
            java.util.Set<String> rebuilt = new java.util.HashSet<>();
            try {
                File rp = new File(UserFolder.logsDir(this), "rebuilt_pid.txt");
                if (rp.isFile())
                    for (String line : new String(java.nio.file.Files.readAllBytes(rp.toPath()), StandardCharsets.UTF_8).split("\\s+"))
                        if (!line.isEmpty()) rebuilt.add(line);
            } catch (Exception ignored) {
            }
            for (ApplicationExitInfo e : exits) {
                if (rebuilt.contains(Integer.toString(e.getPid()))) continue;  // the launcher-bound self-kill of a rebuilt activity
                if (e.getProcessName() != null && e.getProcessName().endsWith(":game")) {
                    game = e;
                    break;
                }
            }
            if (game == null) return;
            File logs = UserFolder.logsDir(this);
            if (!logs.isDirectory() && !logs.mkdirs()) return;
            File seen = new File(logs, "last_game_exit.seen");
            String stamp = Long.toString(game.getTimestamp());
            if (seen.isFile() && stamp.equals(new String(java.nio.file.Files.readAllBytes(seen.toPath()),
                    StandardCharsets.UTF_8).trim())) {
                return;
            }
            String[] reasons = {"UNKNOWN", "EXIT_SELF", "SIGNALED", "LOW_MEMORY", "CRASH", "CRASH_NATIVE", "ANR",
                    "INITIALIZATION_FAILURE", "PERMISSION_CHANGE", "EXCESSIVE_RESOURCE_USAGE", "USER_REQUESTED",
                    "USER_STOPPED", "DEPENDENCY_DIED", "OTHER", "FREEZER", "PACKAGE_STATE_CHANGE", "PACKAGE_UPDATED"};
            int r = game.getReason();
            String text = "time: " + new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date(game.getTimestamp()))
                    + "\nreason: " + (r >= 0 && r < reasons.length ? reasons[r] : "REASON_" + r)
                    + "\nstatus: " + game.getStatus()
                    + "\ndescription: " + game.getDescription()
                    + "\nimportance: " + game.getImportance()
                    + "\npss_kb: " + game.getPss() + "\nrss_kb: " + game.getRss() + "\n";
            try (OutputStream out = new FileOutputStream(new File(logs, "last_game_exit.txt"))) {
                out.write(text.getBytes(StandardCharsets.UTF_8));
            }
            File trace = new File(logs, "last_game_exit_trace.bin");
            if (trace.isFile() && !trace.delete()) Log.w(TAG, "could not delete " + trace);
            try (InputStream in = game.getTraceInputStream()) {
                if (in != null) {
                    try (OutputStream out = new FileOutputStream(trace)) {
                        byte[] buffer = new byte[65536];
                        int n;
                        while ((n = in.read(buffer)) > 0) out.write(buffer, 0, n);
                    }
                }
            }
            try (OutputStream out = new FileOutputStream(seen)) {
                out.write(stamp.getBytes(StandardCharsets.UTF_8));
            }
            Log.i(TAG, "last game exit: " + text.replace("\n", "; "));
        } catch (Exception e) {
            Log.w(TAG, "could not read the last game exit", e);
        }
    }

    private File filesDir() {
        return UserFolder.homeDir(this);
    }

    // The string for the player's language: the Indonesian one when the launcher's language is INDONESIAN, else the
    // English original. Read fresh each time: the player can change the language in the launcher and come back here.
    private String localized(String en, String id) {
        return UserFolder.pick(UserFolder.isIndonesian(this), en, id);
    }

    // ------------------------------------------------------------------ called by the native launcher

    public String jFilesDir() { return filesDir().getAbsolutePath(); }

    // logs/ under the data root, whatever the root is: the native launcher (platform::LogsDir) and the report
    // zip read and write their logs there.
    public String jLogsDir() { return UserFolder.logsDir(this).getAbsolutePath(); }

    // Session 72 part 8: the player's own drivers, in internal storage (DriverImport: external storage is noexec).
    public String jDriversDir() { return new File(getFilesDir(), "drivers").getAbsolutePath(); }

    public void jImportDriver(String dir) {
        runOnUiThread(() -> {
            pendingDir = dir;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
            startActivityForResult(i, REQ_DRIVER);
        });
    }

    public int[] jScreenSize() {
        android.graphics.Rect r = Build.VERSION.SDK_INT >= 30 ? getWindowManager().getMaximumWindowMetrics().getBounds() : null;
        if (r != null) return new int[] {r.width(), r.height()};
        android.util.DisplayMetrics m = new android.util.DisplayMetrics();
        getWindowManager().getDefaultDisplay().getRealMetrics(m);
        return new int[] {m.widthPixels, m.heightPixels};
    }

    public void jPickGame() {
        runOnUiThread(() -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
            startActivityForResult(i, REQ_GAME);
        });
    }

    /** The picked game file opened for reading; the caller owns the descriptor. -1 when it can't be opened. */
    public int jOpenFd(String uri) {
        try {
            ParcelFileDescriptor pfd = getContentResolver().openFileDescriptor(Uri.parse(uri), "r");
            if (pfd == null) return -1;
            // Session 95 (LADDER): the game reads the file in place by position. A provider that streams (some cloud folders) gives a
            // descriptor that cannot seek: say so now instead of failing later with a half-read disc.
            try {
                android.system.Os.lseek(pfd.getFileDescriptor(), 0, android.system.OsConstants.SEEK_END);
                android.system.Os.lseek(pfd.getFileDescriptor(), 0, android.system.OsConstants.SEEK_SET);
            } catch (android.system.ErrnoException e) {
                Log.w(TAG, "launcher: " + uri + " cannot seek (" + e.getMessage() + "): not usable in place");
                pfd.close();
                return -2;
            }
            return pfd.detachFd();
        } catch (Exception e) {
            Log.w(TAG, "launcher: cannot open " + uri, e);
            return -1;
        }
    }

    public void jAddDlc(String dir) {
        runOnUiThread(() -> {
            // The packs are copied into the WWE 2K14 folder by path, which needs All files access (Android 11+):
            // without it every copy fails and the player only gets "Moved 0 of N file(s) ... failed". Say so now
            // and open the system's screen (the same one withAccess() opens for a shared folder) instead of a
            // picker whose files cannot be installed.
            if (!UserFolder.allowed(this)) {
                event(EV_MESSAGE, true, localized("Allow All files access for WWE 2K14, then come back", "Izinkan akses semua file untuk WWE 2K14, lalu kembali"), null);
                try {
                    startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                            Uri.parse("package:" + getPackageName())));
                } catch (Exception e) {
                    try {
                        startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                    } catch (Exception e2) {
                        Log.w(TAG, "launcher: no All files access screen", e2);
                    }
                }
                return;
            }
            pendingDir = dir;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            startActivityForResult(i, REQ_DLC);
        });
    }

    /**
     * Lane 286: pick songs (the MUSIC group of the MODS page). stem "" = several files, each keeps its name (NEW SONGS); a stem such as
     * "343" = one file, saved as 343.<its extension> (a wrestler's theme). The copy goes to dir; the answer is EV_SONGS_ADDED.
     */
    public void jPickAudio(String dir, String stem) {
        runOnUiThread(() -> {
            pendingDir = dir;
            pendingStem = stem == null ? "" : stem;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .putExtra(Intent.EXTRA_MIME_TYPES, new String[] {"audio/*", "application/ogg", "application/octet-stream"})
                    .putExtra(Intent.EXTRA_ALLOW_MULTIPLE, pendingStem.isEmpty() || pendingStem.startsWith("@"));
            startActivityForResult(i, REQ_SONGS);
        });
    }

    /**
     * S113 ANDLOGO: pick pictures for LOGOS (the MODS page), several at once. Each is copied into dir twice (copyLogos): its own bytes as
     * pick<ms>_<kk>.orig.<ext> (kept later in the player's folder as 2K14_LOGO<N>.<ext>) and, decoded by Android, as pick<ms>_<kk>.png, the
     * picture the launcher writes into the save (src\launcher\logo_write.h). The answer is EV_LOGOS_PICKED.
     */
    public void jPickLogos(String dir) {
        runOnUiThread(() -> {
            pendingLogoDir = dir;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("image/*")
                    .putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            startActivityForResult(i, REQ_LOGOS);
        });
    }

    /**
     * S114 TRONSPHONE: pick one video for MODS > TRONS (a superstar's tron, a new custom tron). It is copied into dir under its own name
     * (the launcher then moves it into the mods folder's titantron folder); the answer is EV_VIDEO_PICKED. purpose is the launcher's tag,
     * carried back unchanged (kept in pendingStem, which survives a rebuilt activity).
     */
    public void jPickVideo(String dir, String purpose) {
        runOnUiThread(() -> {
            pendingDir = dir;
            pendingStem = purpose == null ? "" : purpose;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .putExtra(Intent.EXTRA_MIME_TYPES, new String[] {"video/*", "application/octet-stream"});
            startActivityForResult(i, REQ_VIDEO);
        });
    }

    /** S114 TRONSPHONE: moves the picked video into dir (jPickVideo), through a ".part" renamed when whole. The picked original is
     * removed only after the installed copy is verified whole; a video that cannot be saved leaves it alone. */
    private void copyVideo(Uri u, File dir, String purpose) {
        try {
            String name = displayName(u).replaceAll("[\\\\/:*?\"<>|]", "_").replaceAll("^\\.+", "");
            String lower = name.toLowerCase(Locale.ROOT);
            boolean known = false;
            for (String e : VIDEO_EXTS) if (lower.endsWith(e)) known = true;
            if (!known) {  // a name with no video extension (some apps give none): its type says which
                String type = getContentResolver().getType(u);
                String ext = type == null ? null : MimeTypeMap.getSingleton().getExtensionFromMimeType(type);
                if ("video/quicktime".equals(type)) ext = "mov";
                if (ext != null && (ext.equals("mp4") || ext.equals("mov") || ext.equals("mkv"))) { name = name + "." + ext; known = true; }
            }
            if (!known) {
                event(EV_VIDEO_PICKED, false, name + localized(" is not a video the game plays (MP4, MOV, MKV or BIK2)", " bukan video yang bisa dimainkan game (MP4, MOV, MKV atau BIK2)"), purpose);
                return;
            }
            dir.mkdirs();
            long need = sizeOf(u);
            if (need > 0 && dir.getUsableSpace() < need + (64L << 20)) {
                event(EV_VIDEO_PICKED, false, localized("Not enough free storage for this video: it needs ", "Ruang kosong tidak cukup untuk video ini: butuh ") + (need >> 20) + localized(" MB and the phone has ", " MB dan HP punya ")
                        + (dir.getUsableSpace() >> 20) + localized(" MB free.", " MB kosong."), purpose);
                return;
            }
            File out = new File(dir, name), part = new File(dir, name + ".part");
            try (InputStream in = getContentResolver().openInputStream(u); OutputStream o = new FileOutputStream(part)) {
                if (in == null) throw new java.io.IOException(localized("cannot read", "tidak bisa dibaca"));
                byte[] buf = new byte[1 << 20];
                for (int n; (n = in.read(buf)) > 0; ) o.write(buf, 0, n);
            }
            if (need > 0 && part.length() != need) {  // a stream that ended early: not a whole video
                part.delete();
                event(EV_VIDEO_PICKED, false, localized("The video could not be moved (the file came out short)", "Video tidak bisa dipindahkan (file tidak tersalin penuh)"), purpose);
                return;
            }
            out.delete();
            if (!part.renameTo(out)) {
                part.delete();
                event(EV_VIDEO_PICKED, false, localized("The video could not be saved", "Video tidak bisa disimpan"), purpose);
                return;
            }
            event(EV_VIDEO_PICKED, true, name, purpose);
            if (!ModSourceDelete.deleteSource(this, u))  // the installed copy is verified: the picked original may go now
                event(EV_MESSAGE, true, localized("Installed, but the original file could not be removed, so it stays as a copy.", "Terpasang, tapi file asli tidak bisa dihapus, jadi tetap tersimpan sebagai salinan."), purpose);
        } catch (Throwable t) {  // never an uncaught exception on the copy thread (a vanished file, a full phone ...)
            Log.w(TAG, "launcher: video copy failed", t);
            event(EV_VIDEO_PICKED, false, localized("The video could not be moved: ", "Video tidak bisa dipindahkan: ") + t.getMessage(), purpose);
        }
    }

    /** Lane 286: a one-line text box (renaming a song). The answer is EV_TEXT with the same tag. */
    public void jPromptText(String title, String initial, String tag) {
        runOnUiThread(() -> {
            final EditText box = new EditText(this);
            box.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS);
            box.setText(initial);
            box.setSelection(box.getText().length());
            new AlertDialog.Builder(this).setTitle(title).setView(box)
                    .setPositiveButton("OK", (d, w) -> event(EV_TEXT, true, box.getText().toString(), tag))
                    .setNegativeButton(localized("Cancel", "Batal"), (d, w) -> event(EV_TEXT, false, "", tag))
                    .setOnCancelListener(d -> event(EV_TEXT, false, "", tag)).show();
        });
    }

    private static boolean isSongName(String name) {
        String n = name.toLowerCase(Locale.ROOT);
        for (String e : SONG_EXTS) if (n.endsWith(e)) return true;
        return false;
    }

    private static String extOf(String name) {
        int dot = name.lastIndexOf('.');
        return dot < 0 ? "" : name.substring(dot).toLowerCase(Locale.ROOT);
    }

    /** Moves the picked songs into dir (lane 286). A "x.part" file first, renamed when whole, so a stopped copy leaves no half song.
     * The picked original is removed only after the native side installs the staged file (jModSourceInstalled); a song that is refused
     * or cancelled leaves it alone. */
    private void copySongs(ArrayList<Uri> uris, File dir, String purpose) {
        try {
            copySongsImpl(uris, dir, purpose);
        } catch (Throwable t) {  // never an uncaught exception on the copy thread (a null name, a vanished file ...)
            Log.w(TAG, "launcher: song copy crashed", t);
            event(EV_SONGS_ADDED, false, localized("The songs could not be moved: ", "Lagu tidak bisa dipindahkan: ") + t.getMessage(), purpose);
        }
    }

    private void copySongsImpl(ArrayList<Uri> uris, File dir, String purpose) {
        final String stem = purpose.startsWith("@") ? "" : purpose;  // "" = keep each file's name
        dir.mkdirs();
        long need = 0;
        for (Uri u : uris) need += sizeOf(u);
        if (need > 0 && dir.getUsableSpace() < need + (64L << 20)) {
            event(EV_SONGS_ADDED, false, localized("Not enough free storage for these songs: they need ", "Ruang kosong tidak cukup untuk lagu-lagu ini: butuh ") + (need >> 20) + localized(" MB and the phone has ", " MB dan HP punya ")
                    + (dir.getUsableSpace() >> 20) + localized(" MB free.", " MB kosong."), purpose);
            return;
        }
        int copied = 0, skipped = 0;
        String failed = null;  int failedCount = 0;  // the first failed name and how many
        for (Uri u : uris) {
            String name = displayName(u).replaceAll("[\\\\/:*?\"<>|]", "_").replaceAll("^\\.+", "");
            if (!isSongName(name)) { skipped++; continue; }
            String target = stem.isEmpty() ? name : stem + extOf(name);
            File out = new File(dir, target), part = new File(dir, target + ".part");
            if (stem.isEmpty() && out.exists()) {  // the same file name again: a second copy keeps both
                int dot = name.lastIndexOf('.');
                String base = name.substring(0, dot), ext = name.substring(dot);
                for (int k = 2; out.exists() && k < 100; k++) out = new File(dir, base + " (" + k + ")" + ext);
            }
            try (InputStream in = getContentResolver().openInputStream(u); OutputStream o = new FileOutputStream(part)) {
                if (in == null) throw new java.io.IOException("cannot read");
                byte[] buf = new byte[1 << 20];
                for (int n; (n = in.read(buf)) > 0; ) o.write(buf, 0, n);
            } catch (Exception e) {
                Log.w(TAG, "launcher: song copy failed for " + u, e);
                part.delete();
                if (failed == null) failed = name;  failedCount++;
                continue;
            }
            long expect = sizeOf(u);
            if (expect > 0 && part.length() != expect) {  // a stream that ended early: not a whole song
                part.delete();
                if (failed == null) failed = name;  failedCount++;
                continue;
            }
            if (!stem.isEmpty()) for (String e : SONG_EXTS) new File(dir, stem + e).delete();  // (lane 297b: dir is the theme STAGING folder; the earlier theme in the music folder is replaced by the app only after this file converts)
            if (part.renameTo(out)) {
                copied++;
                pendingSourceDelete.put(out.getAbsolutePath(), u);  // removed by jModSourceInstalled once the song is installed
            } else { part.delete(); if (failed == null) failed = name;  failedCount++; }
        }
        String msg = copied + localized(" song(s) added", " lagu ditambahkan") + (skipped > 0 ? ", " + skipped + localized(" not a song file (mp3, m4a, wav, flac, ogg, opus, aac, wma)", " bukan file lagu (mp3, m4a, wav, flac, ogg, opus, aac, wma)") : "")
                + (failed != null ? ", " + (failedCount > 1 ? failed + localized(" and ", " dan ") + (failedCount - 1) + localized(" more", " lagi") : failed) + localized(" failed", " gagal") : "");
        event(EV_SONGS_ADDED, copied > 0, msg, purpose);  // ok = something was copied (the rest is in the message)
    }

    /** S113 ANDLOGO: moves the picked pictures into dir (jPickLogos). Each file through a ".part" first, renamed when whole. The picked
     * original is removed only after the native side writes the logo into the save (jModSourceInstalled); a picture that is not picked up
     * leaves it alone. */
    private void copyLogos(ArrayList<Uri> uris, File dir) {
        try {
            copyLogosImpl(uris, dir);
        } catch (Throwable t) {  // never an uncaught exception on the copy thread (a vanished file, a picture too big to decode ...)
            Log.w(TAG, "launcher: logo copy crashed", t);
            event(EV_LOGOS_PICKED, false, localized("The pictures could not be moved: ", "Gambar tidak bisa dipindahkan: ") + t.getMessage(), null);
        }
    }

    private void copyLogosImpl(ArrayList<Uri> uris, File dir) {
        dir.mkdirs();
        long need = 0;
        for (Uri u : uris) need += sizeOf(u);
        if (need > 0 && dir.getUsableSpace() < 2 * need + (64L << 20)) {
            event(EV_LOGOS_PICKED, false, localized("Not enough free storage for these pictures: the phone has ", "Ruang kosong tidak cukup untuk gambar-gambar ini: HP punya ") + (dir.getUsableSpace() >> 20)
                    + localized(" MB free.", " MB kosong."), null);
            return;
        }
        final long stamp = System.currentTimeMillis();
        int added = 0, notPicture = 0, failedCount = 0;
        String failed = null;
        for (int k = 0; k < uris.size(); k++) {
            Uri u = uris.get(k);
            String name = displayName(u);
            String ext = extOf(name);
            if (ext.length() < 2 || ext.length() > 6) {  // no extension in the name: the type's
                String mime = getContentResolver().getType(u);
                String e = mime == null ? null : MimeTypeMap.getSingleton().getExtensionFromMimeType(mime);
                ext = e == null ? ".img" : "." + e.toLowerCase(Locale.ROOT);
            }
            String base = String.format(Locale.ROOT, "pick%d_%02d", stamp, k + 1);
            File orig = new File(dir, base + ".orig" + ext), png = new File(dir, base + ".png"), part = new File(dir, base + ".part");
            try {
                try (InputStream in = getContentResolver().openInputStream(u); OutputStream o = new FileOutputStream(part)) {
                    if (in == null) throw new java.io.IOException("cannot read");
                    byte[] buf = new byte[1 << 20];
                    for (int n; (n = in.read(buf)) > 0; ) o.write(buf, 0, n);
                }
                long expect = sizeOf(u);
                if (expect > 0 && part.length() != expect) throw new java.io.IOException("the file came out short");
                if (!part.renameTo(orig)) throw new java.io.IOException("cannot rename");
                // The picture the game reads: Android's decoder (JPEG, PNG, WebP, HEIF, GIF, BMP ...), under 2048 px a side, as a PNG.
                // (S113 ANDLOGO review) ImageDecoder (API 28, the app's minimum), not BitmapFactory: it turns the picture upright by its
                // EXIF orientation. A phone camera's JPEG is stored sideways with an orientation tag, which BitmapFactory ignores.
                Bitmap bm;
                try {
                    bm = ImageDecoder.decodeBitmap(ImageDecoder.createSource(orig), (decoder, info, source) -> {
                        decoder.setAllocator(ImageDecoder.ALLOCATOR_SOFTWARE);  // (compress reads the pixels back)
                        int big = Math.max(info.getSize().getWidth(), info.getSize().getHeight()), sample = 1;
                        while (big / (sample * 2) >= 1024) sample *= 2;
                        decoder.setTargetSampleSize(sample);
                    });
                } catch (ImageDecoder.DecodeException notDecodable) {  // not a picture this phone can open
                    bm = null;
                }
                if (bm == null) {
                    orig.delete();
                    notPicture++;
                    continue;
                }
                try (OutputStream o = new FileOutputStream(part)) {
                    if (!bm.compress(Bitmap.CompressFormat.PNG, 100, o)) throw new java.io.IOException("cannot write the PNG");
                } finally {
                    bm.recycle();
                }
                if (!part.renameTo(png)) throw new java.io.IOException("cannot rename");
                added++;
                pendingSourceDelete.put(orig.getAbsolutePath(), u);  // removed by jModSourceInstalled once the logo is in the save
            } catch (Exception e) {
                Log.w(TAG, "launcher: logo copy failed for " + u, e);
                part.delete();
                orig.delete();
                png.delete();
                if (failed == null) failed = name;
                failedCount++;
            }
        }
        String msg = added + localized(" picture(s) added", " gambar ditambahkan") + (notPicture > 0 ? ", " + notPicture + localized(" not a picture the phone can open", " bukan gambar yang bisa dibuka HP") : "")
                + (failed != null ? ", " + (failedCount > 1 ? failed + localized(" and ", " dan ") + (failedCount - 1) + localized(" more", " lagi") : failed) + localized(" failed", " gagal") : "");
        event(EV_LOGOS_PICKED, added > 0, msg, null);
    }

    public void jShare(String[] paths) {
        runOnUiThread(() -> {
            ArrayList<Uri> uris = new ArrayList<>();
            ClipData clip = null;
            for (String p : paths) {
                File f = new File(p);
                if (!f.isFile()) continue;
                try {
                    // Every shared file sits under the data root now, the report zip included (it lives in
                    // logs/ under the root): one base covers them all (FileShareProvider.uriFor checks containment).
                    Uri u = FileShareProvider.uriFor(filesDir(), f);
                    uris.add(u);
                    if (clip == null) clip = ClipData.newRawUri(f.getName(), u);
                    else clip.addItem(new ClipData.Item(u));
                } catch (Exception e) {
                    Log.w(TAG, "launcher: cannot share " + p, e);
                }
            }
            if (uris.isEmpty()) {
                event(EV_MESSAGE, false, localized("No log to share yet", "Belum ada log untuk dibagikan"), null);
                return;
            }
            boolean zip = uris.size() == 1 && uris.get(0).getPath() != null && uris.get(0).getPath().endsWith(".zip");
            Intent send = new Intent(Intent.ACTION_SEND_MULTIPLE).setType(zip ? "application/zip" : "text/plain")
                    .putParcelableArrayListExtra(Intent.EXTRA_STREAM, uris)
                    .putExtra(Intent.EXTRA_SUBJECT, localized("WWE 2K14 log", "Log WWE 2K14"))
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            send.setClipData(clip);
            startActivity(Intent.createChooser(send, localized("Share the log", "Bagikan log")));
        });
    }

    public void jExportSaves(String dir) {
        runOnUiThread(() -> {
            pendingDir = dir;
            String name = "wwe2k14_save_" + new SimpleDateFormat("yyyyMMdd_HHmm", Locale.US).format(new Date()) + ".zip";
            Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("application/zip").putExtra(Intent.EXTRA_TITLE, name);
            startActivityForResult(i, REQ_EXPORT);
        });
    }

    public void jImportSaves(String dir) {
        runOnUiThread(() -> {
            pendingDir = dir;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
            startActivityForResult(i, REQ_IMPORT);
        });
    }

    /** Session 98: the tron previews zip (EV_TRONZIP_PICKED: its address and name; the native side opens it with jOpenFd). */
    public void jPickTronZip() {
        runOnUiThread(() -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            startActivityForResult(i, REQ_TRONZIP);
        });
    }

    // ------------------------------------------------------------------ S113 ANDSTORE: the player's files folder (UserFolder.java decides)

    /** state, the folder of mods / dlc / game, the save folder, the shared folder offered first (mobile_platform.h GetUserFolder). */
    public String[] jUserFolder() {
        return new String[] {UserFolder.state(this), UserFolder.root(this).getAbsolutePath(), UserFolder.saves(this).getAbsolutePath(),
                UserFolder.defaultDir().getAbsolutePath()};
    }

    /** how: "default" (the WWE 2K14 folder on the phone's storage), "pick" (the system's folder picker). Ends with EV_USER_FOLDER. */
    public void jChangeUserFolder(String how) {
        runOnUiThread(() -> {
            if ("default".equals(how)) {
                // "USE GAME FOLDER": the game folder is the home now, so the move goes there when it is
                // known; 0/WWE 2K14 only while no game files are picked yet.
                File game = UserFolder.gameDir(this);
                withAccess(game != null ? game : UserFolder.defaultDir());
                return;
            }
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).putExtra(android.provider.DocumentsContract.EXTRA_INITIAL_URI,
                    android.provider.DocumentsContract.buildDocumentUri("com.android.externalstorage.documents",
                            "primary:"));
            try {
                startActivityForResult(i, REQ_FOLDER);
            } catch (Exception e) {
                Log.w(TAG, "launcher: no folder picker", e);
                event(EV_USER_FOLDER, false, localized("This phone has no folder picker: use the WWE 2K14 folder instead.", "HP ini tidak punya pemilih folder: pakai folder WWE 2K14 saja."), null);
            }
        });
    }

    // A shared folder needs All files access (Android 11+: the system's own screen; 9 / 10: the storage permission question). The answer
    // comes back through onResume / onRequestPermissionsResult (afterAccess).
    private void withAccess(File dir) {
        if (UserFolder.allowed(this)) {
            startMove(dir, false);
            return;
        }
        pendingFolder = dir.getAbsolutePath();
        askedAccess = true;
        leftForAccess = false;
        if (Build.VERSION.SDK_INT >= 30) {
            event(EV_MESSAGE, true, localized("Allow All files access for WWE 2K14, then come back", "Izinkan akses semua file untuk WWE 2K14, lalu kembali"), null);
            try {
                startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName())));
            } catch (Exception e) {
                try {
                    startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                } catch (Exception e2) {
                    Log.w(TAG, "launcher: no All files access screen", e2);
                    askedAccess = false;
                    pendingFolder = null;
                    event(EV_USER_FOLDER, false, localized("This phone has no All files access screen: your files stay where they are.", "HP ini tidak punya layar akses semua file: file kamu tetap di tempatnya."), null);
                }
            }
        } else {
            requestPermissions(new String[] {android.Manifest.permission.WRITE_EXTERNAL_STORAGE,
                    android.Manifest.permission.READ_EXTERNAL_STORAGE}, REQ_STORAGE);
        }
    }

    private void afterAccess() {
        if (!askedAccess) return;
        askedAccess = false;
        leftForAccess = false;
        String dir = pendingFolder;
        pendingFolder = null;
        if (dir == null) return;
        if (UserFolder.allowed(this)) startMove(new File(dir), false);
        else event(EV_USER_FOLDER, false, localized("All files access was not allowed: your files stay where they are.", "Akses semua file tidak diizinkan: file kamu tetap di tempatnya."), null);
    }

    @Override
    protected void onPause() {
        super.onPause();
        if (askedAccess) leftForAccess = true;  // (review) the access screen took the front
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (Build.VERSION.SDK_INT >= 30 && leftForAccess) afterAccess();  // back from the All files access screen
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        if (requestCode != REQ_STORAGE) {
            super.onRequestPermissionsResult(requestCode, permissions, grantResults);  // SDL's own requests
            return;
        }
        afterAccess();
    }

    // The move on its own thread (a copy can take minutes): a progress line every 2 s, then EV_USER_FOLDER. resume = finishing one an app
    // kill interrupted.
    private void startMove(File target, boolean resume) {
        // (review) Nothing else may write the player's folder while it moves: a copy still running would land half in the old place, the
        // game or the Superstar Importer (its own processes) would write into the old folder. (A resume runs at process start: none run.)
        String busy = resume ? null
                : copiesRunning.get() > 0 ? localized("Files are still being copied in (DLC, songs or a save): move your files when that is done.", "File masih disalin masuk (DLC, lagu, atau data simpanan): pindahkan file kamu setelah selesai.")
                : processAlive(":game") ? localized("The game is still running: close it, then move your files.", "Game masih berjalan: tutup dulu, lalu pindahkan file kamu.")
                : processAlive(":viewer") ? localized("The Arena Viewer / Superstar Importer is still open: close it, then move your files.", "Arena Viewer / Superstar Importer masih terbuka: tutup dulu, lalu pindahkan file kamu.") : null;
        if (busy != null) {
            event(EV_USER_FOLDER, false, busy, null);
            return;
        }
        event(EV_MESSAGE, true, resume ? localized("Finishing the move of your files...", "Menyelesaikan pemindahan file kamu...") : localized("Moving your files...", "Memindahkan file kamu..."), null);
        new Thread(() -> {
            UserFolder.Result r = UserFolder.move(this, target, resume, (done, total) -> {
                long now = System.currentTimeMillis();
                if (now - moveSaidAt < 2000) return;
                moveSaidAt = now;
                event(EV_MESSAGE, true, localized("Moving your files: ", "Memindahkan file kamu: ") + (done >> 20) + localized(" of ", " dari ") + (total >> 20) + " MB", null);
            });
            Log.i(TAG, "launcher: user folder " + (r.ok ? "changed" : "unchanged") + ": " + r.message);
            event(EV_USER_FOLDER, r.ok, r.message, null);
        }, "wwe2k14-user-folder").start();
    }

    /** GET the address (GitHub's latest release) on a thread; the body and the HTTP status go back as EV_UPDATE. */
    public void jCheckUpdate(String address) {
        new Thread(() -> {
            String body = "";
            int status = 0;
            HttpURLConnection c = null;
            try {
                // Session 81 test hook, development builds only (android:debuggable): update/update_test.json is a
                // release list as GitHub would answer, so the update screens can be tried without a real release.
                File test = new File(updateDir(), "update_test.json");
                if (isDebuggableBuild() && test.isFile()) {
                    byte[] raw = java.nio.file.Files.readAllBytes(test.toPath());
                    event(EV_UPDATE, true, new String(raw, StandardCharsets.UTF_8), "200");
                    return;
                }
                c = (HttpURLConnection) new URL(address).openConnection();
                c.setConnectTimeout(6000);
                c.setReadTimeout(6000);
                c.setRequestProperty("Accept", "application/vnd.github+json");
                c.setRequestProperty("X-GitHub-Api-Version", "2022-11-28");
                c.setRequestProperty("User-Agent", "wwe2k14-launcher-android");
                status = c.getResponseCode();
                if (status == 200) {
                    try (InputStream in = c.getInputStream()) {
                        ByteArrayOutputStream out = new ByteArrayOutputStream();
                        byte[] buf = new byte[16384];
                        for (int n; (n = in.read(buf)) > 0 && out.size() < (4 << 20); ) out.write(buf, 0, n);
                        body = new String(out.toByteArray(), StandardCharsets.UTF_8);
                    }
                }
            } catch (Exception e) {
                Log.w(TAG, "launcher: update check failed", e);
            } finally {
                if (c != null) c.disconnect();
            }
            event(EV_UPDATE, status == 200, body, Integer.toString(status));
        }, "wwe2k14-update").start();
    }

    // v0.6.0 (driver packs): the feed for one driver repo — its GitHub releases, newest first. Only the driver
    // repos' API addresses are fetched (the native side asks by repo). Answers EV_DRIVER_FEED with the releases
    // list; the native side picks the packs for this phone's GPU. This list must match driver_feed.h's sources
    // exactly. PanVK (JimVulkan/mali-panvk) was in it until v0.6.5 and is out now: it drew a garbled picture on
    // Mali-G68, so the feed no longer offers it and a stale offer could not be downloaded through this list.
    private static final String[] DRIVER_FEED_REPOS = {
            "bmdhacks/armsx2-turnip", "bmdhacks/malisx2", "StevenMXZ/Adreno-Tools-Drivers",
            "WearyConcern1165/ExynosTools", "JimVulkan/radv-xclipse"};

    public void jFetchDriverFeed(String address) {
        new Thread(() -> {
            String body = "";
            int status = 0;
            HttpURLConnection c = null;
            try {
                boolean allowed = false;
                for (String repo : DRIVER_FEED_REPOS)
                    if (address.equals("https://api.github.com/repos/" + repo + "/releases?per_page=5")) allowed = true;
                if (!allowed) throw new java.io.IOException("unexpected feed address");
                c = (HttpURLConnection) new URL(address).openConnection();
                c.setConnectTimeout(6000);
                c.setReadTimeout(6000);
                c.setRequestProperty("Accept", "application/vnd.github+json");
                c.setRequestProperty("X-GitHub-Api-Version", "2022-11-28");
                c.setRequestProperty("User-Agent", "wwe2k14-launcher-android");
                status = c.getResponseCode();
                if (status == 200) {
                    try (InputStream in = c.getInputStream()) {
                        ByteArrayOutputStream out = new ByteArrayOutputStream();
                        byte[] buf = new byte[16384];
                        for (int n; (n = in.read(buf)) > 0 && out.size() < (4 << 20); ) out.write(buf, 0, n);
                        body = new String(out.toByteArray(), StandardCharsets.UTF_8);
                    }
                }
            } catch (Exception e) {
                Log.w(TAG, "launcher: driver feed failed", e);
            } finally {
                if (c != null) c.disconnect();
            }
            event(EV_DRIVER_FEED, status == 200, body, address);
        }, "wwe2k14-feed").start();
    }

    // v0.6.0 (driver packs): one offered pack, downloaded from its project's GitHub release and imported through
    // DriverImport — the same path as a picked file, into getFilesDir()/drivers/ (internal storage: the external
    // folders cannot hold code that loads). Only the driver repos' release downloads are allowed. arg =
    // "ADDRESS SHA256" (SHA256 empty when the release notes carry none: the import's own checks and the driver
    // trial still watch it). Answers EV_DRIVER_IMPORTED, like a picked file — the launcher then chooses it.
    public void jDownloadDriver(String arg) {
        new Thread(() -> {
            String err = null;
            DriverImport.Result r = null;
            File dir = new File(getFilesDir(), "drivers");
            File zip = new File(dir, ".incoming-driver.zip");
            HttpURLConnection c = null;
            try {
                String[] p = arg.split(" ", 2);
                if (p.length < 1 || p[0].isEmpty()) throw new java.io.IOException(localized("unexpected download address", "Alamat unduhan tidak dikenal"));
                String sha = p.length > 1 ? p[1].trim() : "";
                boolean allowed = false;
                for (String repo : DRIVER_FEED_REPOS)
                    if (p[0].startsWith("https://github.com/" + repo + "/releases/download/")) allowed = true;
                if (!allowed) throw new java.io.IOException(localized("unexpected download address", "Alamat unduhan tidak dikenal"));
                String file = p[0].substring(p[0].lastIndexOf('/') + 1);
                dir.mkdirs();
                c = (HttpURLConnection) new URL(p[0]).openConnection();
                c.setConnectTimeout(10000);
                c.setReadTimeout(20000);
                c.setRequestProperty("User-Agent", "wwe2k14-launcher-android");
                int status = c.getResponseCode();
                if (status != 200) throw new java.io.IOException(localized("GitHub answered ", "GitHub menjawab ") + status);
                java.security.MessageDigest md = java.security.MessageDigest.getInstance("SHA-256");
                long downloaded = 0;
                try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(zip)) {
                    byte[] buf = new byte[65536];
                    for (int n; (n = in.read(buf)) > 0; ) {
                        downloaded += n;
                        if (downloaded > (256L << 20)) throw new java.io.IOException(localized("the driver pack is too big", "Paket driver terlalu besar"));
                        out.write(buf, 0, n);
                        md.update(buf, 0, n);
                    }
                }
                if (!sha.isEmpty()) {
                    StringBuilder hex = new StringBuilder();
                    for (byte b : md.digest()) hex.append(String.format(Locale.ROOT, "%02x", b));
                    if (!hex.toString().equalsIgnoreCase(sha))
                        throw new java.io.IOException(localized("the download did not match the release's checksum; nothing was changed", "Unduhan tidak cocok dengan checksum rilis; tidak ada yang diubah"));
                }
                try (InputStream in = new java.io.FileInputStream(zip)) {
                    r = DriverImport.run(in, file, dir, UserFolder.isIndonesian(this));
                }
            } catch (Exception e) {
                Log.w(TAG, "launcher: driver download failed", e);
                err = (e.getMessage() == null ? e.toString() : e.getMessage());
            } finally {
                if (c != null) c.disconnect();
                zip.delete();
            }
            if (r != null) {
                event(EV_DRIVER_IMPORTED, r.ok, r.message, r.folder);
            } else {
                event(EV_DRIVER_IMPORTED, false, err == null ? localized("The driver could not be downloaded", "Driver tidak bisa diunduh") : err, null);
            }
        }, "wwe2k14-driver-dl").start();
    }

    // Session 81 (Jarrod): the launcher installs its own updates. The player presses UPDATE NOW; the APK is downloaded
    // to <root>/update/, checked against GitHub's SHA-256 and then handed to Android's own
    // installer (one tap on its "Update this app?" screen; the first time the player also allows installs from this
    // app). Updates only install over the same signing key. Any failure is an EV_UPDATE_DOWNLOADED with the reason.
    private static final String UPDATE_PREFIX = "https://github.com/UnknuwProjects/WWE2K14-Android/releases/download/";

    private boolean isDebuggableBuild() {
        return (getApplicationInfo().flags & android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) != 0;
    }

    private File updateDir() {
        return new File(filesDir(), "update");
    }

    /** arg = "ADDRESS SHA256". Progress goes back as EV_UPDATE_PROGRESS ("done total"). */
    public void jDownloadUpdate(String arg) {
        new Thread(() -> {
            String err = null;
            File dir = updateDir();
            File part = dir == null ? null : new File(dir, "update.apk.part"), apk = dir == null ? null : new File(dir, "update.apk");
            HttpURLConnection c = null;
            try {
                String[] p = arg.split(" ");
                // (a development build also takes file:/// addresses: a test APK pushed into the WWE 2K14 folder)
                if (dir == null || p.length != 2 || !(p[0].startsWith(UPDATE_PREFIX) || (isDebuggableBuild() && p[0].startsWith("file:///")))) throw new java.io.IOException(localized("unexpected download address", "Alamat unduhan tidak dikenal"));
                dir.mkdirs();
                if (apk.exists()) apk.delete();
                InputStream src;
                long total;
                if (p[0].startsWith("file:///")) {  // development builds: a file in the WWE 2K14 folder (test hook)
                    File f = new File(p[0].substring(7));
                    src = new java.io.FileInputStream(f);
                    total = f.length();
                } else {
                    c = (HttpURLConnection) new URL(p[0]).openConnection();
                    c.setConnectTimeout(10000);
                    c.setReadTimeout(20000);
                    c.setRequestProperty("User-Agent", "wwe2k14-launcher-android");
                    int status = c.getResponseCode();
                    if (status != 200) throw new java.io.IOException(localized("GitHub answered ", "GitHub menjawab ") + status);
                    total = c.getContentLengthLong();
                    src = c.getInputStream();
                }
                long done = 0, last = 0;
                java.security.MessageDigest md = java.security.MessageDigest.getInstance("SHA-256");
                try (InputStream in = src; OutputStream out = new FileOutputStream(part)) {
                    byte[] buf = new byte[65536];
                    for (int n; (n = in.read(buf)) > 0; ) {
                        out.write(buf, 0, n);
                        md.update(buf, 0, n);
                        done += n;
                        long now = System.currentTimeMillis();
                        if (now - last > 300) {
                            last = now;
                            event(EV_UPDATE_PROGRESS, true, done + " " + total, null);
                        }
                    }
                }
                StringBuilder hex = new StringBuilder();
                for (byte b : md.digest()) hex.append(String.format(Locale.ROOT, "%02x", b));
                if (!hex.toString().equalsIgnoreCase(p[1]))
                    throw new java.io.IOException(localized("the download did not match GitHub's checksum; nothing was changed", "Unduhan tidak cocok dengan checksum GitHub; tidak ada yang diubah"));
                if (!part.renameTo(apk)) throw new java.io.IOException(localized("the download could not be saved", "Unduhan tidak bisa disimpan"));
            } catch (Exception e) {
                Log.w(TAG, "launcher: update download failed", e);
                err = (e.getMessage() == null ? e.toString() : e.getMessage());
                if (part != null) part.delete();
            } finally {
                if (c != null) c.disconnect();
            }
            event(EV_UPDATE_DOWNLOADED, err == null, err == null ? "" : err, null);
        }, "wwe2k14-update-dl").start();
    }

    /** Hands the downloaded APK to Android's installer. */
    public void jInstallUpdate() {
        runOnUiThread(() -> {
            try {
                File dir = updateDir();
                File apk = dir == null ? null : new File(dir, "update.apk");
                if (apk == null || !apk.isFile()) {
                    event(EV_MESSAGE, false, localized("The update file is gone: download it again", "File update hilang: unduh lagi"), null);
                    return;
                }
                if (Build.VERSION.SDK_INT >= 26 && !getPackageManager().canRequestPackageInstalls()) {
                    event(EV_MESSAGE, true, localized("Allow installs from this app, then come back and press INSTALL again", "Izinkan instalasi dari aplikasi ini, lalu kembali dan tekan INSTALL lagi"), null);
                    startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                            Uri.parse("package:" + getPackageName())));
                    return;
                }
                Uri u = FileShareProvider.uriFor(filesDir(), apk);
                startActivity(new Intent(Intent.ACTION_VIEW).setDataAndType(u, "application/vnd.android.package-archive")
                        .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK));
            } catch (Exception e) {
                Log.w(TAG, "launcher: update install failed", e);
                event(EV_MESSAGE, false, localized("The update could not be started: ", "Update tidak bisa dimulai: ") + e.getMessage(), null);
            }
        });
    }

    /** The app is up to date (an update was installed or none was needed): the downloaded file is not needed any more. */
    public void jClearUpdate() {
        new Thread(() -> {
            File dir = updateDir();
            File[] files = dir == null ? null : dir.listFiles();
            if (files != null) for (File f : files) f.delete();
            if (dir != null) dir.delete();
        }, "wwe2k14-update-clean").start();
    }

    public void jOpenUrl(String url) {
        if (url == null || !url.startsWith("https://github.com/")) return;  // only ever GitHub pages
        runOnUiThread(() -> {
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
            } catch (Exception e) {
                Log.w(TAG, "launcher: no browser for " + url, e);
            }
        });
    }

    /** PLAY: the game in its own process with these arguments, then the launcher closes. */
    public void jStartGame(String[] args, String gameUri, int[] touch) {
        runOnUiThread(() -> {
            Intent i = new Intent(this, GameActivity.class)
                    .putExtra(GameActivity.EXTRA_ARGS, args)
                    .putExtra(GameActivity.EXTRA_GAME_URI, gameUri)
                    .putExtra(GameActivity.EXTRA_TOUCH, touch);
            // A fresh activity with these arguments, never Android's saved record of an earlier run (a killed :game).
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
            startingGame = true;
            startActivity(i);
            finish();
        });
    }

    /** Session 98 (Arena Viewer phone port): ARENA VIEWER - ViewerActivity (its own process) over the launcher, which stays below. */
    // Session 98 stage C review: a one-time token in the WWE 2K14 folder proves the extras come from here (ViewerActivity is
    // exported for adb; it ignores extras without the matching token and deletes the file).
    public void jStartViewer(String[] args, String gameUri) {
        runOnUiThread(() -> {
            String token = java.util.UUID.randomUUID().toString();
            try (OutputStream out = new FileOutputStream(new File(filesDir(), ViewerActivity.LAUNCH_TOKEN_FILE))) {
                out.write(token.getBytes(StandardCharsets.UTF_8));
            } catch (Exception e) {
                Log.w(TAG, "launcher: cannot write the viewer's launch token", e);
                event(EV_MESSAGE, true, localized("The Arena Viewer could not be started (the WWE 2K14 folder is not writable).", "Arena Viewer tidak bisa dimulai (folder WWE 2K14 tidak bisa ditulis)."), null);
                return;
            }
            startActivity(new Intent(this, ViewerActivity.class)
                    .putExtra(ViewerActivity.EXTRA_ARGS, args)
                    .putExtra(ViewerActivity.EXTRA_GAME_URI, gameUri)
                    .putExtra(ViewerActivity.EXTRA_LAUNCH_TOKEN, token));
        });
    }

    /** Session 74: MOVE THE CONTROLS (TouchEditActivity) with the launcher's Size and Opacity. */
    public void jEditTouch(int[] look) {
        runOnUiThread(() -> startActivity(new Intent(this, TouchEditActivity.class)
                .putExtra(TouchEditActivity.EXTRA_LOOK, look)));
    }

    public void jQuit() {
        runOnUiThread(this::finish);
    }

    // ------------------------------------------------------------------ picker answers

    private String displayName(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                String n = c.getString(0);
                if (n != null && !n.isEmpty()) return n;
            }
        } catch (Exception ignored) {
        }
        String s = uri.getLastPathSegment();
        return s != null ? s : "file";
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);  // SDL's own file dialogs
        final boolean ok = resultCode == RESULT_OK && data != null;
        switch (requestCode) {
            case REQ_GAME: {
                if (!ok || data.getData() == null) { event(EV_GAME_PICKED, false, null, null); return; }
                Uri uri = data.getData();
                try {
                    getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
                } catch (SecurityException e) {
                    Log.w(TAG, "launcher: no lasting permission for " + uri, e);
                    // Session 95 (LADDER): without lasting permission the file works now and fails at the next start: say so.
                    event(EV_MESSAGE, true, localized("Android would not keep access to that file. Choose it again from the phone's own storage (not a cloud or app folder).", "Android tidak mau menyimpan akses ke file itu. Pilih lagi dari penyimpanan HP sendiri (bukan folder cloud atau aplikasi)."), null);
                    return;  // not accepted: it would work now and fail at the next start (and the message must stay on screen)
                }
                event(EV_GAME_PICKED, true, uri.toString(), displayName(uri));
                return;
            }
            case REQ_DLC: {
                if (!ok) return;
                ArrayList<Uri> uris = new ArrayList<>();
                if (data.getClipData() != null)
                    for (int k = 0; k < data.getClipData().getItemCount(); k++) uris.add(data.getClipData().getItemAt(k).getUri());
                else if (data.getData() != null) uris.add(data.getData());
                final String dir = pendingDir;
                event(EV_MESSAGE, true, localized("Moving ", "Memindahkan ") + uris.size() + localized(" file(s)...", " file..."), null);
                copiesRunning.incrementAndGet();  // S113 ANDSTORE review: a move waits for it
                new Thread(() -> {
                    try {
                        copyDlc(uris, new File(dir));
                    } finally {
                        copiesRunning.decrementAndGet();
                    }
                }, "wwe2k14-dlc").start();
                return;
            }
            case REQ_EXPORT: {
                if (!ok || data.getData() == null) return;
                final Uri uri = data.getData();
                final File dir = new File(pendingDir);
                new Thread(() -> {
                    try (OutputStream out = getContentResolver().openOutputStream(uri, "w")) {
                        int n = SaveZip.export(dir, out, UserFolder.isIndonesian(this));
                        event(EV_SAVES_EXPORTED, true, localized("Save exported (", "Data simpanan diekspor (") + n + localized(" files)", " file)"), null);
                    } catch (Exception e) {
                        Log.w(TAG, "launcher: export failed", e);
                        event(EV_SAVES_EXPORTED, false, localized("Export failed: ", "Ekspor gagal: ") + e.getMessage(), null);
                    }
                }, "wwe2k14-export").start();
                return;
            }
            case REQ_IMPORT: {
                if (!ok || data.getData() == null) return;
                final Uri uri = data.getData();
                final File dir = new File(pendingDir);
                copiesRunning.incrementAndGet();  // S113 ANDSTORE review: a move waits for it
                new Thread(() -> {
                    try (InputStream in = getContentResolver().openInputStream(uri)) {
                        int n = SaveZip.importTo(in, dir, UserFolder.isIndonesian(this));
                        event(EV_SAVES_IMPORTED, true, localized("Save imported (", "Data simpanan diimpor (") + n + localized(" files); the old one is kept as a backup", " file); data lama disimpan sebagai cadangan"), null);
                    } catch (Exception e) {
                        Log.w(TAG, "launcher: import failed", e);
                        event(EV_SAVES_IMPORTED, false, localized("Import failed: ", "Impor gagal: ") + e.getMessage(), null);
                    } finally {
                        copiesRunning.decrementAndGet();
                    }
                }, "wwe2k14-import").start();
                return;
            }
            case REQ_DRIVER: {
                if (!ok || data.getData() == null) return;
                final Uri uri = data.getData();
                final File dir = new File(pendingDir);
                final String name = displayName(uri);
                event(EV_MESSAGE, true, localized("Adding ", "Menambahkan ") + name + "...", null);
                new Thread(() -> {
                    DriverImport.Result r;
                    try (InputStream in = getContentResolver().openInputStream(uri)) {
                        if (in == null) throw new java.io.IOException(localized("cannot read", "tidak bisa dibaca"));
                        r = DriverImport.run(in, name, dir, UserFolder.isIndonesian(this));
                    } catch (Exception e) {
                        Log.w(TAG, "launcher: driver import failed", e);
                        r = new DriverImport.Result();
                        r.message = localized("Could not read ", "Tidak bisa membaca ") + name + ": " + e.getMessage();
                    }
                    event(EV_DRIVER_IMPORTED, r.ok, r.message, r.folder);
                }, "wwe2k14-driver").start();
                return;
            }
            case REQ_SONGS: {  // lane 286 (custom music)
                if (!ok) return;
                ArrayList<Uri> uris = new ArrayList<>();
                if (data.getClipData() != null)
                    for (int k = 0; k < data.getClipData().getItemCount(); k++) uris.add(data.getClipData().getItemAt(k).getUri());
                else if (data.getData() != null) uris.add(data.getData());
                if (uris.isEmpty()) return;
                final String dir = pendingDir, purpose = pendingStem;
                if (dir == null) return;
                event(EV_MESSAGE, true, localized("Moving ", "Memindahkan ") + uris.size() + localized(" song(s)...", " lagu..."), null);
                copiesRunning.incrementAndGet();  // S113 ANDSTORE review: a move waits for it
                new Thread(() -> {
                    try {
                        copySongs(uris, new File(dir), purpose);
                    } finally {
                        copiesRunning.decrementAndGet();
                    }
                }, "wwe2k14-songs").start();
                return;
            }
            case REQ_LOGOS: {  // S113 ANDLOGO (MODS > LOGOS)
                if (!ok) return;
                ArrayList<Uri> uris = new ArrayList<>();
                if (data.getClipData() != null)
                    for (int k = 0; k < data.getClipData().getItemCount(); k++) uris.add(data.getClipData().getItemAt(k).getUri());
                else if (data.getData() != null) uris.add(data.getData());
                final String dir = pendingLogoDir;
                if (uris.isEmpty() || dir == null) return;
                event(EV_MESSAGE, true, localized("Moving ", "Memindahkan ") + uris.size() + localized(" picture(s)...", " gambar..."), null);
                new Thread(() -> copyLogos(uris, new File(dir)), "wwe2k14-logos").start();  // (into the WWE 2K14 folder: no move waits for it)
                return;
            }
            case REQ_VIDEO: {  // S114 TRONSPHONE (MODS > TRONS)
                final String dir = pendingDir, purpose = pendingStem;
                if (!ok || data.getData() == null || dir == null) {
                    event(EV_VIDEO_PICKED, false, "", purpose);  // (cancelled: the launcher says nothing)
                    return;
                }
                final Uri uri = data.getData();
                event(EV_MESSAGE, true, localized("Moving the video...", "Memindahkan video..."), null);
                copiesRunning.incrementAndGet();  // (into the player's files folder, beside titantron: a move of that folder waits for it)
                new Thread(() -> {
                    try {
                        copyVideo(uri, new File(dir), purpose);
                    } finally {
                        copiesRunning.decrementAndGet();
                    }
                }, "wwe2k14-video").start();
                return;
            }
            case REQ_TRONZIP: {  // Session 98 (IMPORT TRON PREVIEWS)
                if (!ok || data.getData() == null) return;
                final Uri uri = data.getData();
                event(EV_TRONZIP_PICKED, true, uri.toString(), displayName(uri));
                return;
            }
            case REQ_FOLDER: {  // S113 ANDSTORE: the folder picker's answer
                if (!ok || data.getData() == null) {
                    event(EV_USER_FOLDER, false, "", null);
                    return;
                }
                File dir = UserFolder.fromTree(this, data.getData());
                if (dir == null) {
                    event(EV_USER_FOLDER, false, localized("That place has no folder the game can use: choose one on the phone's storage or its SD card.", "Tempat itu tidak punya folder yang bisa dipakai game: pilih yang ada di penyimpanan HP atau kartu SD."), null);
                    return;
                }
                withAccess(UserFolder.rootFor(dir));  // (S113 review, decision 6) a WWE 2K14 folder of ours inside the picked one, unless the picked folder is the game folder (UserFolder.rootFor)
                return;
            }
            default:
                break;
        }
    }

    private long sizeOf(Uri u) {
        try (Cursor c = getContentResolver().query(u, new String[] {OpenableColumns.SIZE}, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) return c.getLong(0);
        } catch (Exception ignored) {
        }
        return 0;
    }

    // The move system: a staged file's absolute path -> the picked original it came from.
    // The copy thread records it once the staged copy is verified whole; the native side
    // calls jModSourceInstalled once the file is installed in its final place, and only
    // then is the original removed. A file that is never installed (refused, cancelled,
    // the app killed first) simply stays in the map and its original is never touched.
    private final ConcurrentHashMap<String, Uri> pendingSourceDelete = new ConcurrentHashMap<>();

    /** Called by the native side when a staged mod file is installed: its picked original may go now. */
    public void jModSourceInstalled(String stagedPath) {
        Uri uri = stagedPath == null ? null : pendingSourceDelete.remove(stagedPath);
        if (uri == null && stagedPath != null) {  // the native side may hand back the same file under a rebuilt path: match by name
            String name = new File(stagedPath).getName();
            for (String key : pendingSourceDelete.keySet())
                if (new File(key).getName().equals(name)) { uri = pendingSourceDelete.remove(key); break; }
        }
        if (uri == null) return;
        final Uri src = uri;
        new Thread(() -> {
            if (!ModSourceDelete.deleteSource(LauncherActivity.this, src))
                event(EV_MESSAGE, true, localized("Installed, but the original file could not be removed, so it stays as a copy.", "Terpasang, tapi file asli tidak bisa dihapus, jadi tetap tersimpan sebagai salinan."), null);
        }, "wwe2k14-modmove").start();
    }

    private void copyDlc(ArrayList<Uri> uris, File dir) {
        try {
            copyDlcImpl(uris, dir);
        } catch (Throwable t) {
            Log.w(TAG, "launcher: DLC copy crashed", t);
            event(EV_DLC_ADDED, false, localized("The files could not be moved: ", "File tidak bisa dipindahkan: ") + t.getMessage(), null);
        }
    }

    private void copyDlcImpl(ArrayList<Uri> uris, File dir) {
        dir.mkdirs();
        // Safety net for the gate in jAddDlc: the permission can go away between the pick and this copy. Refuse
        // with the reason instead of a "Moved 0 of N" toast that names a file but never says why. The same for a
        // folder that cannot be made or written for another reason.
        if (!UserFolder.allowed(this)) {
            event(EV_DLC_ADDED, false, localized("DLC needs All files access: allow it for WWE 2K14, then add the files again.", "DLC butuh akses semua file: izinkan untuk WWE 2K14, lalu tambahkan lagi file-nya."), null);
            return;
        }
        if (!dir.isDirectory() || !dir.canWrite()) {
            event(EV_DLC_ADDED, false, localized("The DLC folder cannot be written: ", "Folder DLC tidak bisa ditulis: ") + dir.getAbsolutePath(), null);
            return;
        }
        // Session 95 (LADDER): the free space is checked before the copy starts, so a full phone says so instead of leaving half a file.
        long need = 0;
        for (Uri u : uris) need += sizeOf(u);
        if (need > 0 && dir.getUsableSpace() < need + (64L << 20)) {
            event(EV_DLC_ADDED, false, localized("Not enough free storage for these files: they need ", "Ruang kosong tidak cukup untuk file-file ini: butuh ") + (need >> 20) + localized(" MB and the phone has ", " MB dan HP punya ")
                    + (dir.getUsableSpace() >> 20) + localized(" MB free. Free some space and try again.", " MB kosong. Kosongkan ruang lalu coba lagi."), null);
            return;
        }
        int copied = 0;
        long bytes = 0;
        String failed = null, failedReason = null, kept = null;  // kept = an original that could not be removed after its install
        for (Uri u : uris) {
            String name = displayName(u).replaceAll("[\\\\/:*?\"<>|]", "_");
            File out = new File(dir, name);
            long expect = sizeOf(u), written = 0;
            try (InputStream in = getContentResolver().openInputStream(u); OutputStream o = new FileOutputStream(out)) {
                if (in == null) throw new java.io.IOException("cannot read");
                byte[] buf = new byte[1 << 20];
                for (int n; (n = in.read(buf)) > 0; ) { o.write(buf, 0, n); bytes += n; written += n; }
                if (expect > 0 && written != expect) throw new java.io.IOException("the file came out short");
                copied++;
            } catch (Exception e) {
                Log.w(TAG, "launcher: DLC copy failed for " + u, e);
                out.delete();
                if (failed == null) { failed = name; failedReason = e.getMessage(); }  // first failure names the file and its reason
                continue;
            }
            // The installed copy is verified whole: the picked original may go now.
            if (!ModSourceDelete.deleteSource(this, u) && kept == null) kept = name;
        }
        String msg = localized("Moved ", "Dipindahkan ") + copied + localized(" of ", " dari ") + uris.size() + localized(" file(s), ", " file, ") + (bytes >> 20) + " MB"
                + (failed != null ? " (" + failed + localized(" failed", " gagal") + (failedReason != null ? ": " + failedReason : "") + ")" : "")
                + (kept != null ? localized(" (the original of ", " (file asli ") + kept + localized(" could not be removed, so it stays as a copy)", " tidak bisa dihapus, jadi tetap tersimpan sebagai salinan)") : "");
        event(EV_DLC_ADDED, failed == null, msg, null);
    }
}
