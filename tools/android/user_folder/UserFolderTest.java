// Storage move review: UserFolder.java's one root (0/WWE2K14 by default, or a picked folder), its moves between the default and a
// picked folder, and the one-time migration out of the old layout (the app's own folder, Download/WWE 2K14), run on the PC against the
// host stubs in stubs/ (tools/android/user_folder.ps1). Every arm names what must hold for the player's data. On one PC volume every
// rename succeeds, so the copy path (Android/data is its own mount on the phone) is not reached here — except where a destination file
// already exists and the source is newer, which forces a copy over it.
package com.unknuw.wwe2k14.unofficial;

import android.content.Context;
import android.net.Uri;
import android.os.Environment;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

public class UserFolderTest {
    static int fails = 0;
    static File base;

    static void check(boolean ok, String what) {
        if (!ok) {
            fails++;
            System.out.println("FAIL: " + what);
        }
    }

    static void write(File f, String s) throws IOException {
        f.getParentFile().mkdirs();
        Files.write(f.toPath(), s.getBytes(StandardCharsets.UTF_8));
    }

    static String read(File f) throws IOException {
        return f.isFile() ? new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8) : null;
    }

    static void wipe(File f) {
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) wipe(k);
        f.delete();
    }

    // The old layout: the app's own folder with a save (and its shader cache), mods, DLC, a game folder and photos, all under the old
    // names, plus the working files that lived there (launcher settings). The new root is empty until the migration runs.
    static Context phone(String name) throws IOException {
        File root = new File(base, name);
        wipe(root);
        Context c = new Context();
        c.externalFilesDir = new File(root, "app");
        c.filesDir = new File(root, "internal");
        c.externalFilesDir.mkdirs();
        Environment.storage = new File(root, "storage");
        Environment.manager = true;
        File save = new File(c.externalFilesDir, ".local/share/wwe2k14");
        write(new File(save, "content/0000/545408B2/00000001/save.dat"), "our save");
        write(new File(save, "cache/shaders/a.bin"), "shader cache");
        write(new File(save, "keybinds.toml"), "keys");
        write(new File(c.externalFilesDir, "mods/superstars/pack.json"), "our pack");
        write(new File(c.externalFilesDir, "dlc/pack1"), "dlc 1");
        write(new File(c.externalFilesDir, "game/game.iso"), "iso");
        write(new File(c.externalFilesDir, "WWE 2K14/photo.png"), "photo");
        write(new File(c.externalFilesDir, "logos/2K14_LOGO1.jpeg"), "logo 1's picked file");
        write(new File(c.externalFilesDir, "launcher_settings.json"), "{}");
        return c;
    }

    static File appSave(Context c) { return new File(c.externalFilesDir, ".local/share/wwe2k14"); }
    static File stateDir() { return new File(UserFolder.defaultDir(), ".launcher"); }
    static File marker() { return new File(stateDir(), "migrated"); }

    static void oldChoice(Context c, String line) throws IOException {
        write(new File(c.externalFilesDir, "user_folder.txt"), line + "\n");
    }

    public static void main(String[] args) throws Exception {
        base = Files.createTempDirectory("wwe2k14_user_folder_test").toFile();
        try {
            run();
        } finally {
            wipe(base);
        }
        System.out.println(fails == 0 ? "user_folder: all arms pass" : "user_folder: " + fails + " failure(s)");
        System.exit(fails == 0 ? 0 : 1);
    }

    static void run() throws Exception {
        // 1. A fresh install: no old locations, so the marker is written at once and the choice stays unset ("unasked").
        {
            Context c = phone("fresh");
            wipe(new File(c.externalFilesDir, ".local"));
            for (String n : new String[] {"mods", "dlc", "game", "WWE 2K14", "logos", "launcher_settings.json"})
                wipe(new File(c.externalFilesDir, n));
            check(UserFolder.migrateIfNeeded(c), "1: a fresh install migrates at once");
            check(marker().isFile() && "4".equals(read(marker()).trim()), "1: the marker holds the version");
            check(UserFolder.state(c).equals("unasked") && UserFolder.choice(c) == null, "1: the choice stays unset");
            check(UserFolder.homeDir(c).equals(UserFolder.defaultDir()), "1: the root is the default folder");
            check(UserFolder.logsDir(c).equals(new File(UserFolder.defaultDir(), "logs")), "1: the logs folder is logs/ under the root");
            check(UserFolder.migrateIfNeeded(c), "1: the marker is the fast path on the next start");
        }
        // 2. The app-folder migration: an old "app" choice becomes "default"; every item arrives under its new name, the old shader
        //    cache is removed (rebuilt in the new root), the working files move into the root, and the game's flags point at the new root.
        {
            Context c = phone("migrate_app");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "2: the migration succeeds");
            File r = UserFolder.defaultDir();
            check("our save".equals(read(new File(r, "saves/content/0000/545408B2/00000001/save.dat"))), "2: the save arrived");
            check("keys".equals(read(new File(r, "saves/keybinds.toml"))), "2: the keybinds arrived with the save");
            check(!new File(r, "saves/cache").exists(), "2: the shader cache did not move");
            check(!new File(appSave(c), "cache").exists(), "2: the old shader cache is removed with the move");
            check(!new File(appSave(c), "content").exists(), "2: the save left the app");
            check("our pack".equals(read(new File(r, "mods/superstars/pack.json"))), "2: mods arrived");
            check("dlc 1".equals(read(new File(r, "dlc/pack1"))), "2: dlc arrived");
            check("iso".equals(read(new File(r, "game/game.iso"))), "2: the game folder arrived");
            check("photo".equals(read(new File(r, "screenshots/photo.png"))), "2: photos arrived");
            check("logo 1's picked file".equals(read(new File(r, "logos/2K14_LOGO1.jpeg"))), "2: the kept logo originals arrived");
            check("{}".equals(read(new File(r, "launcher_settings.json"))), "2: the working files moved into the root");
            check(UserFolder.choice(c).equals("default") && UserFolder.state(c).equals("default"), "2: the choice is default");
            check(UserFolder.root(c).equals(r) && UserFolder.saves(c).equals(new File(r, "saves")), "2: the root and saves are the new root");
            check(UserFolder.cache(c).equals(new File(r, "saves/cache")), "2: the cache is <root>/saves/cache");
            java.util.List<String> a = new java.util.ArrayList<>();
            UserFolder.addGameArgs(c, a);
            check(a.contains("--user_data_root=" + new File(r, "saves").getAbsolutePath()), "2: --user_data_root = the new root " + a);
            check(a.contains("--cache_root=" + new File(r, "saves/cache").getAbsolutePath()), "2: --cache_root " + a);
            check(a.contains("--wwe2k14_photo_dir=" + new File(r, "screenshots").getAbsolutePath()), "2: photo dir " + a);
            check(new File(stateDir(), "user_folder.txt").isFile(), "2: the choice lives in the state folder");
            check(!new File(c.externalFilesDir, "user_folder.txt").exists(), "2: the old choice file is gone");
        }
        // 3. The Download migration: a choice naming the old Download/WWE 2K14 becomes "default" too, and its files move up to 0/WWE2K14.
        {
            Context c = phone("migrate_download");
            File old = new File(Environment.storage, "Download/WWE 2K14");
            write(new File(old, "saves/content/old.dat"), "the old save");
            write(new File(old, "mods/superstars/pack.json"), "the old pack");
            write(new File(old, ".wwe2k14-root"), "x");
            oldChoice(c, old.getAbsolutePath());
            check(UserFolder.migrateIfNeeded(c), "3: the migration succeeds");
            File r = UserFolder.defaultDir();
            check("the old save".equals(read(new File(r, "saves/content/old.dat"))), "3: the Download save arrived");
            check("the old pack".equals(read(new File(r, "mods/superstars/pack.json"))), "3: the Download mods arrived");
            check(!new File(old, "saves").exists() && !new File(old, "mods").exists(), "3: nothing is left in Download");
            check(UserFolder.choice(c).equals("default") && UserFolder.state(c).equals("default"), "3: the choice is default");
        }
        // 4. A picked folder is preserved, not moved: only the working files move into it, and the choice is re-homed to the state folder.
        {
            Context c = phone("migrate_custom");
            File custom = new File(Environment.storage, "Games");
            write(new File(custom, "saves/content/keep.dat"), "the picked save");
            write(new File(custom, ".wwe2k14-root"), "x");
            oldChoice(c, custom.getAbsolutePath());
            check(UserFolder.migrateIfNeeded(c), "4: the migration succeeds");
            check("the picked save".equals(read(new File(custom, "saves/content/keep.dat"))), "4: the picked save is untouched");
            check("{}".equals(read(new File(custom, "launcher_settings.json"))), "4: the working files moved into the picked folder");
            check(UserFolder.choice(c).equals(custom.getAbsolutePath()) && UserFolder.state(c).equals("shared"), "4: the choice is kept");
            check(UserFolder.root(c).equals(custom) && UserFolder.saves(c).equals(new File(custom, "saves")), "4: the root is the picked folder");
            check(!new File(UserFolder.defaultDir(), "saves").exists(), "4: nothing moved into the default folder");
        }
        // 5. Newer wins per file: a newer destination save is kept (the older source copy dropped), a newer source pack overwrites the
        //    older destination one (a copy over it, verified), and equal size and mtime means already moved.
        {
            Context c = phone("migrate_merge");
            oldChoice(c, "app");
            File r = UserFolder.defaultDir();
            long now = System.currentTimeMillis(), old = now - 100000;
            File dstSave = new File(r, "saves/content/0000/545408B2/00000001/save.dat");
            write(dstSave, "newer save");
            dstSave.setLastModified(now);
            File srcSave = new File(appSave(c), "content/0000/545408B2/00000001/save.dat");
            srcSave.setLastModified(old);
            File dstPack = new File(r, "mods/superstars/pack.json");
            write(dstPack, "old pack");
            dstPack.setLastModified(old);
            new File(c.externalFilesDir, "mods/superstars/pack.json").setLastModified(now);
            File dstDlc = new File(r, "dlc/pack1");
            write(dstDlc, "dlc 1");
            dstDlc.setLastModified(now);
            new File(c.externalFilesDir, "dlc/pack1").setLastModified(now);
            check(UserFolder.migrateIfNeeded(c), "5: the migration succeeds");
            check("newer save".equals(read(dstSave)), "5: the newer destination save is kept");
            check(!srcSave.exists(), "5: the older source save is dropped");
            check("our pack".equals(read(dstPack)), "5: the newer source pack overwrote the older one");
            check("dlc 1".equals(read(dstDlc)) && !new File(c.externalFilesDir, "dlc/pack1").exists(), "5: equal size and mtime is already moved");
        }
        // 6. The marker prevents a second run: files added to the app's folder after the migration stay there.
        {
            Context c = phone("migrate_once");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "6: the first migration succeeds");
            write(new File(c.externalFilesDir, "mods/superstars/late.json"), "too late");
            check(UserFolder.migrateIfNeeded(c), "6: the second call is the fast path");
            check("too late".equals(read(new File(c.externalFilesDir, "mods/superstars/late.json"))), "6: the late file was not moved");
            check(!new File(UserFolder.defaultDir(), "mods/superstars/late.json").exists(), "6: nothing new arrived in the root");
        }
        // 7. An interrupted migration resumes: the save already arrived, the mods still in the app's folder, no marker yet.
        {
            Context c = phone("migrate_resume");
            oldChoice(c, "app");
            File r = UserFolder.defaultDir();
            new File(r, "saves").mkdirs();
            check(new File(appSave(c), "content").renameTo(new File(r, "saves/content")), "7: setup (the save already arrived)");
            check(UserFolder.migrateIfNeeded(c), "7: the migration finishes");
            check("our save".equals(read(new File(r, "saves/content/0000/545408B2/00000001/save.dat"))), "7: the save is still there");
            check("our pack".equals(read(new File(r, "mods/superstars/pack.json"))), "7: the mods arrived on the retry");
            check(marker().isFile(), "7: the marker is written");
        }
        // 8. A source that cannot be read defers that source: the app's files still move, no marker is written, and the next start
        //    retries the deferred source once it can be read.
        {
            Context c = phone("migrate_defer");
            oldChoice(c, "app");
            File download = new File(Environment.storage, "Download/WWE 2K14");
            write(download, "a file where the old folder should be");  // there, but not a folder: not readable as a source
            check(!UserFolder.migrateIfNeeded(c), "8: the migration defers");
            check(!marker().isFile(), "8: no marker while a source waits");
            check("{}".equals(read(new File(UserFolder.defaultDir(), "launcher_settings.json"))), "8: what is readable still moved");
            check(UserFolder.choice(c).equals("default"), "8: the choice was still re-homed");
            download.delete();
            write(new File(download, "saves/content/late.dat"), "the late save");
            check(UserFolder.migrateIfNeeded(c), "8: the retry succeeds once the source can be read");
            check("the late save".equals(read(new File(UserFolder.defaultDir(), "saves/content/late.dat"))), "8: the deferred save arrived");
            check(marker().isFile(), "8: the marker is written on the retry");
        }
        // 9. An old move journal, committed (its target is the choice): its DELETE lines name originals to delete now.
        {
            Context c = phone("migrate_journal_committed");
            File custom = new File(Environment.storage, "Games");
            write(new File(custom, "mods/superstars/pack.json"), "our pack");
            oldChoice(c, custom.getAbsolutePath());
            File old = new File(c.externalFilesDir, "mods");
            write(new File(c.externalFilesDir, "user_folder_move.txt"),
                    custom.getAbsolutePath() + "\nitem 1\ndelete " + old.getAbsolutePath() + "\n");
            check(UserFolder.migrateIfNeeded(c), "9: the migration succeeds");
            check(!old.exists(), "9: the original the journal lists is deleted");
            check("our pack".equals(read(new File(custom, "mods/superstars/pack.json"))), "9: the moved copy is untouched");
            check("our save".equals(read(new File(custom, "saves/content/0000/545408B2/00000001/save.dat"))),
                    "9: the save moved into the picked folder");
            check(!new File(c.externalFilesDir, "user_folder_move.txt").exists(), "9: the old journal is folded away");
        }
        // 10. An old move journal, not committed: its target is one more merge source, and the items it lists already arrived there.
        {
            Context c = phone("migrate_journal_open");
            oldChoice(c, "app");
            File target = new File(Environment.storage, "Games");
            write(new File(target, "mods/superstars/other.json"), "their pack");
            write(new File(c.externalFilesDir, "user_folder_move.txt"), target.getAbsolutePath() + "\nitem 1\n");
            check(UserFolder.migrateIfNeeded(c), "10: the migration succeeds");
            File r = UserFolder.defaultDir();
            check("our pack".equals(read(new File(r, "mods/superstars/pack.json"))), "10: our mods arrived from the app's folder");
            check("their pack".equals(read(new File(r, "mods/superstars/other.json"))), "10: the old target's mods merged in too");
            check(!new File(c.externalFilesDir, "user_folder_move.txt").exists(), "10: the old journal is folded away");
        }
        // 11. Into a picked folder and back: every item arrives under the same name, the shader cache never moves, the choice is written.
        {
            Context c = phone("to_custom");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "11: the migration succeeds");
            File r = UserFolder.defaultDir();
            File custom = new File(Environment.storage, "Games");
            UserFolder.Result res = UserFolder.move(c, custom, false, null);
            check(res.ok, "11: the move succeeds: " + res.message);
            check("our save".equals(read(new File(custom, "saves/content/0000/545408B2/00000001/save.dat"))), "11: the save arrived");
            check("keys".equals(read(new File(custom, "saves/keybinds.toml"))), "11: the keybinds arrived with the save");
            check(!new File(custom, "saves/cache").exists(), "11: the shader cache did not move");
            check("shader cache".equals(read(new File(r, "saves/cache/shaders/a.bin"))), "11: the shader cache stays in the default root");
            check("our pack".equals(read(new File(custom, "mods/superstars/pack.json"))), "11: mods arrived");
            check("photo".equals(read(new File(custom, "screenshots/photo.png"))), "11: photos arrived");
            check("logo 1's picked file".equals(read(new File(custom, "logos/2K14_LOGO1.jpeg"))), "11: the kept logo originals arrived");
            check(UserFolder.state(c).equals("shared") && UserFolder.root(c).equals(custom), "11: the choice is the picked folder");
            check(UserFolder.moving(c) == null, "11: no journal left");
            // 12. And back to the default: the same layout as before the move, the cache where it always was.
            UserFolder.Result back = UserFolder.move(c, null, false, null);
            check(back.ok, "12: the move back succeeds: " + back.message);
            check("our save".equals(read(new File(r, "saves/content/0000/545408B2/00000001/save.dat"))), "12: the save is back");
            check("our pack".equals(read(new File(r, "mods/superstars/pack.json"))), "12: mods are back");
            check("photo".equals(read(new File(r, "screenshots/photo.png"))), "12: photos are back");
            check("shader cache".equals(read(new File(r, "saves/cache/shaders/a.bin"))), "12: the cache never moved");
            check(UserFolder.state(c).equals("default"), "12: the choice is default");
            check(!new File(custom, "saves").exists() && !new File(custom, "mods").exists(), "12: nothing of ours is left in the picked folder");
        }
        // 13. (decision 7) Never a merge: a picked folder that already holds a save stops the move before anything changes.
        {
            Context c = phone("save_conflict");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "13: the migration succeeds");
            File r = new File(Environment.storage, "Games");
            write(new File(r, "saves/content/other.dat"), "another save");
            UserFolder.Result res = UserFolder.move(c, r, false, null);
            check(!res.ok, "13: a second save stops the move");
            check("our save".equals(read(new File(UserFolder.defaultDir(), "saves/content/0000/545408B2/00000001/save.dat"))),
                    "13: our save is untouched");
            check("another save".equals(read(new File(r, "saves/content/other.dat"))), "13: the other save is untouched");
            check(UserFolder.choice(c).equals("default") && UserFolder.moving(c) == null, "13: no choice change, no journal");
        }
        // 14. A folder inside the one the files are in now: refused.
        {
            Context c = phone("inside");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "14: the migration succeeds");
            UserFolder.Result res = UserFolder.move(c, new File(UserFolder.defaultDir(), "sub"), false, null);
            check(!res.ok, "14: a target inside the root is refused");
            check(UserFolder.choice(c).equals("default"), "14: no choice written");
        }
        // 15. (review, planted) The choice cannot be written after the renames: everything is put back, nothing is stranded at the target.
        {
            Context c = phone("commit_fails");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "15: the migration succeeds");
            new File(stateDir(), "user_folder.txt.tmp").mkdirs();  // writeLine's .tmp is a folder: the choice cannot be written
            File r = new File(Environment.storage, "Games");
            UserFolder.Result res = UserFolder.move(c, r, false, null);
            check(!res.ok, "15: a choice that cannot be written fails the move");
            check("our save".equals(read(new File(UserFolder.defaultDir(), "saves/content/0000/545408B2/00000001/save.dat"))),
                    "15: the save is back in the default folder");
            check("our pack".equals(read(new File(UserFolder.defaultDir(), "mods/superstars/pack.json"))), "15: the mods are back");
            check(!new File(r, "saves/content").exists() && !new File(r, "mods").exists(), "15: nothing is stranded in the target");
            check(UserFolder.choice(c).equals("default") && UserFolder.moving(c) == null, "15: no choice change, no journal");
        }
        // 16. (review, planted) A resume whose move already ended (its journal is gone) changes nothing: never a second run of a move
        //     with the save check skipped.
        {
            Context c = phone("resume_ended");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "16: the migration succeeds");
            File r = new File(Environment.storage, "Games");
            write(new File(r, "saves/content/other.dat"), "another save");
            UserFolder.Result res = UserFolder.move(c, r, true, null);
            check(!new File(r, "saves/content/0000").exists(), "16: no journal: the two saves are not merged");
            check("our save".equals(read(new File(UserFolder.defaultDir(), "saves/content/0000/545408B2/00000001/save.dat"))),
                    "16: our save is untouched");
            check(UserFolder.choice(c).equals("default") && UserFolder.moving(c) == null, "16: no choice change, no journal (" + res.message + ")");
        }
        // 17. A move the app was killed in (journal present, part of it arrived): the next start finishes it.
        {
            Context c = phone("resume_killed");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "17: the migration succeeds");
            File r = UserFolder.defaultDir();
            File target = new File(Environment.storage, "Games");
            // the journal of a move that took on every item, killed with the mods renamed, the dlc copied whole (its original not yet
            // deleted) and the save's copy half made
            write(new File(stateDir(), "user_folder_move.txt"),
                    target.getAbsolutePath() + "\nitem 0\nitem 1\nitem 2\nitem 3\nitem 4\n");
            target.mkdirs();
            check(new File(r, "mods").renameTo(new File(target, "mods")), "17: setup (mods already arrived)");
            write(new File(target, "dlc/pack1"), "dlc 1");
            write(new File(target, "saves/content.moving/half.dat"), "half a copy");  // a copy the kill stopped
            check(UserFolder.state(c).equals("moving"), "17: an unfinished move reads as moving");
            UserFolder.Result res = UserFolder.move(c, target, true, null);
            check(res.ok && !res.message.contains("used as they are"), "17: the resume succeeds (ours, not found): " + res.message);
            check("our save".equals(read(new File(target, "saves/content/0000/545408B2/00000001/save.dat"))), "17: the save arrived");
            check("our pack".equals(read(new File(target, "mods/superstars/pack.json"))), "17: the mods that arrived before are kept");
            check(!new File(target, "saves/content.moving").exists(), "17: the stopped copy is cleared");
            check("dlc 1".equals(read(new File(target, "dlc/pack1"))), "17: the dlc that arrived before is kept");
            check(!new File(r, "dlc").exists(), "17: (decision 8) its original is deleted, not left behind");
            check(UserFolder.state(c).equals("shared") && UserFolder.moving(c) == null, "17: the choice is the picked folder, no journal");
        }
        // 18. The picker's answer as a path.
        {
            Context c = phone("tree");
            StorageManager sm = new StorageManager();
            File card = new File(base, "card");
            sm.volumes.add(new StorageVolume("1234-ABCD", card));
            c.storageManager = sm;
            String ext = "com.android.externalstorage.documents";
            check(new File(Environment.storage, "Download/WWE 2K14").equals(UserFolder.fromTree(c, new Uri(ext, "primary:Download/WWE 2K14"))), "18: primary");
            check(Environment.storage.equals(UserFolder.fromTree(c, new Uri(ext, "primary:"))), "18: primary root");
            check(new File(Environment.storage, "Documents/x").equals(UserFolder.fromTree(c, new Uri(ext, "home:x"))), "18: home");
            check(new File(card, "Games").equals(UserFolder.fromTree(c, new Uri(ext, "1234-ABCD:Games"))), "18: an SD card");
            check(UserFolder.fromTree(c, new Uri("com.android.providers.downloads.documents", "msf:12")) == null, "18: the Downloads provider is refused");
            check(UserFolder.fromTree(c, new Uri(ext, "nocolon")) == null, "18: an id without a volume is refused");
        }
        // 19. (decision 6) A picked folder is never the root — unless it is the game folder, or already a folder
        //     of ours: Pictures (with the phone's own Screenshots) gets Pictures/WWE 2K14; there and back, the
        //     phone's screenshots are never touched. A folder of ours (the marker) picked again is the root itself.
        {
            Context c = phone("picked_pictures");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "19: the migration succeeds");
            File pictures = new File(Environment.storage, "Pictures");
            write(new File(pictures, "Screenshots/phone.png"), "the phone's own screenshot");
            File r = UserFolder.rootFor(pictures);
            check(r.equals(new File(pictures, "WWE 2K14")), "19: the root is Pictures/WWE 2K14: " + r);
            check(UserFolder.move(c, r, false, null).ok, "19: the move there succeeds");
            check("photo".equals(read(new File(r, "screenshots/photo.png"))), "19: our photos are in our own folder");
            check(UserFolder.rootFor(r).equals(r), "19: our own folder (the marker) picked again is the root itself");
            check(UserFolder.rootFor(UserFolder.defaultDir()).equals(UserFolder.defaultDir()),
                    "19: the default folder (the marker) picked again is the root itself");
            check(UserFolder.move(c, null, false, null).ok, "19: the move back succeeds");
            check("the phone's own screenshot".equals(read(new File(pictures, "Screenshots/phone.png"))), "19: the phone's screenshots stay");
            check("photo".equals(read(new File(UserFolder.defaultDir(), "screenshots/photo.png"))), "19: our photos are back");
        }
        // 20. (decision 7) Ours empty (a fresh install), a picked folder holding a files folder of ours: used as it is.
        {
            Context c = phone("reinstall");
            oldChoice(c, "app");
            for (String n : new String[] {"mods", "dlc", "game", "WWE 2K14"}) wipe(new File(c.externalFilesDir, n));
            wipe(new File(appSave(c), "content"));
            new File(appSave(c), "keybinds.toml").delete();
            check(UserFolder.migrateIfNeeded(c), "20: the migration succeeds");
            File custom = new File(Environment.storage, "Games");
            write(new File(custom, ".wwe2k14-root"), "x");
            write(new File(custom, "saves/content/old.dat"), "the old save");
            write(new File(custom, "mods/superstars/pack.json"), "the old pack");
            UserFolder.Result res = UserFolder.move(c, custom, false, null);
            check(res.ok && res.message.contains("used as they are"), "20: the folder is taken as it is: " + res.message);
            check("the old save".equals(read(new File(custom, "saves/content/old.dat"))) && UserFolder.saves(c).equals(new File(custom, "saves")),
                    "20: its save is the save");
            check("the old pack".equals(read(new File(custom, "mods/superstars/pack.json"))), "20: its mods are the mods");
        }
        // 21. (decision 8) A start after a kill between the choice and the deletion of the originals: the journal's list is deleted, said.
        {
            Context c = phone("cleanup");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "21: the migration succeeds");
            File r = UserFolder.defaultDir();
            File target = new File(Environment.storage, "Games");
            write(new File(target, "mods/superstars/pack.json"), "our pack");
            write(new File(stateDir(), "user_folder.txt"), target.getAbsolutePath() + "\n");
            File old = new File(r, "mods");
            write(new File(stateDir(), "user_folder_move.txt"),
                    target.getAbsolutePath() + "\nitem 1\ndelete " + old.getAbsolutePath() + "\n");
            check(UserFolder.state(c).equals("moving"), "21: reads as moving until the clean-up ran");
            UserFolder.Result res = UserFolder.move(c, target, true, null);
            check(res.ok && res.message.contains("cleaning up"), "21: the clean-up is said: " + res.message);
            check(!old.exists(), "21: the original left behind is deleted");
            check("our pack".equals(read(new File(target, "mods/superstars/pack.json"))), "21: the moved copy is untouched");
            check("our save".equals(read(new File(r, "saves/content/0000/545408B2/00000001/save.dat"))), "21: nothing unlisted is touched");
            check(UserFolder.moving(c) == null && UserFolder.state(c).equals("shared"), "21: no journal, the choice stands");
        }
        // 22. The storage revert: a v0.6.4 install (marker "2", choice "default", files in 0/WWE2K14) moves back
        //     to the game folder the old journal names. The disc image stays, the marker becomes "4".
        {
            Context c = phone("revert_v2");
            File gameFolder = new File(Environment.storage, "Download/WWE 2K14");
            write(new File(gameFolder, "WWE 2K14.iso"), "the disc image");
            write(new File(stateDir(), "migrated"), "2\n");
            write(new File(stateDir(), "user_folder.txt"), "default\n");
            write(new File(stateDir(), "migration.txt"),
                    "migration 2\nchoice " + gameFolder.getAbsolutePath() + "\nroot " + gameFolder.getAbsolutePath() + "\n");
            File r = UserFolder.defaultDir();
            write(new File(r, "saves/content/v2.dat"), "the v2 save");
            write(new File(r, "dlc/pack1"), "dlc 1");
            write(new File(r, "logs/wwe2k14_038.log"), "run 038");
            write(new File(r, "logs/wwe2k14_039.log"), "run 039");
            write(new File(r, "logs/wwe2k14_039.1.log"), "run 039 part");
            check(UserFolder.migrateIfNeeded(c), "22: the migration succeeds");
            check(UserFolder.choice(c).equals("game"), "22: the choice is game");
            check("the v2 save".equals(read(new File(gameFolder, "saves/content/v2.dat"))), "22: the save moved back");
            check(!new File(r, "saves/content/v2.dat").exists(), "22: the save left 0/WWE2K14");
            check("dlc 1".equals(read(new File(gameFolder, "dlc/pack1"))), "22: the dlc moved back");
            check("run 038".equals(read(new File(gameFolder, "logs/wwe2k14_038.log"))), "22: the older game log moved back");
            check(!new File(r, "logs/wwe2k14_038.log").exists(), "22: the older game log left 0/WWE2K14/logs");
            check("run 039".equals(read(new File(gameFolder, "logs/wwe2k14_039.log"))), "22: the newest game log was copied back");
            check("run 039".equals(read(new File(r, "logs/wwe2k14_039.log"))), "22: the newest game log stays as the anchor");
            check("run 039 part".equals(read(new File(gameFolder, "logs/wwe2k14_039.1.log"))), "22: the rotated part was copied back");
            check("run 039 part".equals(read(new File(r, "logs/wwe2k14_039.1.log"))), "22: the rotated part stays");
            check(UserFolder.logsDir(c).equals(new File(gameFolder, "logs")), "22: the logs folder is the game folder's logs/");
            check("our save".equals(read(new File(gameFolder, "saves/content/0000/545408B2/00000001/save.dat"))),
                    "22: the app folder's save moved back too");
            check("the disc image".equals(read(new File(gameFolder, "WWE 2K14.iso"))), "22: the disc image stayed");
            check("4".equals(read(marker()).trim()), "22: the marker holds the version");
            check(UserFolder.homeDir(c).equals(gameFolder), "22: the root is the game folder");
            check(UserFolder.state(c).equals("default"), "22: the game folder reads as the default");
            check(gameFolder.getAbsolutePath().equals(read(new File(stateDir(), "game_folder.txt")).trim()),
                    "22: the game folder is recorded");
        }
        // 23. The logs move: a root that already is the game folder keeps its root and its logs, which are
        //     home already in the game folder's logs/. Logs left in the old fixed logs home (0/WWE2K14/logs)
        //     move in: older game logs move, the newest run's game log is copied and left in place so the SDK's
        //     numbering never restarts.
        {
            Context c = phone("revert_logs");
            File gameFolder = new File(Environment.storage, "Download/WWE 2K14");
            write(new File(gameFolder, "WWE 2K14.iso"), "the disc image");
            write(new File(stateDir(), "migrated"), "2\n");
            write(new File(stateDir(), "user_folder.txt"), gameFolder.getAbsolutePath() + "\n");
            write(new File(stateDir(), "migration.txt"),
                    "migration 2\nchoice " + gameFolder.getAbsolutePath() + "\nroot " + gameFolder.getAbsolutePath() + "\n");
            File liveLogs = new File(gameFolder, "logs");
            write(new File(liveLogs, "wwe2k14_038.log"), "run 038");
            write(new File(liveLogs, "wwe2k14_039.log"), "run 039");
            write(new File(liveLogs, "wwe2k14_039.1.log"), "run 039 part");
            write(new File(liveLogs, "frames_038.csv"), "frames 038");
            write(new File(liveLogs, "launcher.log"), "launcher");
            write(new File(liveLogs, "startup.txt"), "startup");
            write(new File(liveLogs, "run_history.txt"), "history");
            File legacyLogs = new File(UserFolder.defaultDir(), "logs");
            write(new File(legacyLogs, "wwe2k14_036.log"), "run 036");
            write(new File(legacyLogs, "wwe2k14_037.log"), "run 037");
            write(new File(legacyLogs, "wwe2k14_037.1.log"), "run 037 part");
            check(UserFolder.migrateIfNeeded(c), "23: the migration succeeds");
            File logs = UserFolder.logsDir(c);
            check(logs.equals(liveLogs), "23: the logs folder is the game folder's logs/");
            check("run 038".equals(read(new File(logs, "wwe2k14_038.log"))), "23: the live older game log stayed");
            check("run 039".equals(read(new File(logs, "wwe2k14_039.log"))), "23: the live newest game log stayed");
            check("run 039 part".equals(read(new File(logs, "wwe2k14_039.1.log"))), "23: the live rotated part stayed");
            check("frames 038".equals(read(new File(logs, "frames_038.csv"))), "23: the live frame table stayed");
            check("launcher".equals(read(new File(logs, "launcher.log"))), "23: the live launcher log stayed");
            check("startup".equals(read(new File(logs, "startup.txt"))), "23: the live start-up record stayed");
            check("history".equals(read(new File(logs, "run_history.txt"))), "23: the live run history stayed");
            check("run 036".equals(read(new File(logs, "wwe2k14_036.log"))), "23: the legacy older game log moved in");
            check(!new File(legacyLogs, "wwe2k14_036.log").exists(), "23: the legacy older game log left");
            check("run 037".equals(read(new File(logs, "wwe2k14_037.log"))), "23: the legacy newest game log was copied in");
            check("run 037".equals(read(new File(legacyLogs, "wwe2k14_037.log"))), "23: the legacy newest game log stays as the anchor");
            check("run 037 part".equals(read(new File(logs, "wwe2k14_037.1.log"))), "23: the legacy rotated part was copied in");
            check("run 037 part".equals(read(new File(legacyLogs, "wwe2k14_037.1.log"))), "23: the legacy rotated part stays");
            check(UserFolder.choice(c).equals(gameFolder.getAbsolutePath()), "23: the root is untouched");
            check(UserFolder.homeDir(c).equals(gameFolder), "23: the root is still the game folder");
        }
        // 24. No game folder known: a "default" root in 0/WWE2K14 stays there, the marker is still written, and
        //     the SAVES page's button finishes the move once game files are picked.
        {
            Context c = phone("revert_unknown");
            write(new File(stateDir(), "migrated"), "2\n");
            write(new File(stateDir(), "user_folder.txt"), "default\n");
            File r = UserFolder.defaultDir();
            write(new File(r, "saves/content/v2.dat"), "the v2 save");
            check(UserFolder.migrateIfNeeded(c), "24: the migration succeeds");
            check(UserFolder.choice(c).equals("default"), "24: the choice stays default");
            check("the v2 save".equals(read(new File(r, "saves/content/v2.dat"))), "24: the save stays in 0/WWE2K14");
            check("4".equals(read(marker()).trim()), "24: the marker holds the version");
            check(UserFolder.homeDir(c).equals(r), "24: the root stays 0/WWE2K14");
            check(UserFolder.logsDir(c).equals(new File(r, "logs")), "24: the logs folder is 0/WWE2K14/logs while the root is there");
        }
        // 25. "Back to the default folder" is the game folder now: from a picked folder, the button moves the
        //     files back to the game folder, and the choice becomes "game".
        {
            Context c = phone("move_to_game");
            File gameFolder = new File(Environment.storage, "Download/WWE 2K14");
            write(new File(gameFolder, "WWE 2K14.iso"), "the disc image");
            write(new File(c.externalFilesDir, "launcher_settings.json"),
                    "{\"game_uri\": \"content://com.android.externalstorage.documents/document/primary%3ADownload%2FWWE%202K14%2FWWE%202K14.iso\"}\n");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "25: the migration succeeds");
            check(UserFolder.choice(c).equals("game"), "25: the migration already moved the root to the game folder");
            File custom = new File(Environment.storage, "Games");
            check(UserFolder.move(c, custom, false, null).ok, "25: the move to a picked folder succeeds");
            check(UserFolder.choice(c).equals(custom.getAbsolutePath()), "25: the choice is the picked folder");
            UserFolder.Result back = UserFolder.move(c, null, false, null);
            check(back.ok, "25: the move back succeeds: " + back.message);
            check(UserFolder.choice(c).equals("game"), "25: the choice is game again");
            check("our save".equals(read(new File(gameFolder, "saves/content/0000/545408B2/00000001/save.dat"))),
                    "25: the save is back in the game folder");
            check(!new File(custom, "saves/content/0000/545408B2/00000001/save.dat").exists(), "25: the save left the picked folder");
            check("the disc image".equals(read(new File(gameFolder, "WWE 2K14.iso"))), "25: the disc image stayed");
            check(UserFolder.logsDir(c).equals(new File(gameFolder, "logs")), "25: the logs folder is the game folder's logs/");
        }
        // 26. The game folder from the picked game file alone: no journal at all, only game_uri in the settings
        //     that already live in 0/WWE2K14, and the root still moves back.
        {
            Context c = phone("revert_uri");
            File gameFolder = new File(Environment.storage, "Download/WWE 2K14");
            write(new File(gameFolder, "WWE 2K14.iso"), "the disc image");
            write(new File(stateDir(), "migrated"), "2\n");
            write(new File(stateDir(), "user_folder.txt"), "default\n");
            File r = UserFolder.defaultDir();
            write(new File(r, "launcher_settings.json"),
                    "{\"game_uri\": \"content://com.android.externalstorage.documents/document/primary%3ADownload%2FWWE%202K14%2FWWE%202K14.iso\"}\n");
            write(new File(r, "saves/content/v2.dat"), "the v2 save");
            check(UserFolder.migrateIfNeeded(c), "26: the migration succeeds");
            check(UserFolder.choice(c).equals("game"), "26: the choice is game");
            check("the v2 save".equals(read(new File(gameFolder, "saves/content/v2.dat"))), "26: the save moved back");
            check("the disc image".equals(read(new File(gameFolder, "WWE 2K14.iso"))), "26: the disc image stayed");
            check(UserFolder.logsDir(c).equals(new File(gameFolder, "logs")), "26: the logs folder is the game folder's logs/");
        }
        // 27. (decision 6, the game-folder exception) A picked folder that holds the game files is the root
        //     itself: no WWE 2K14 folder is made inside it. A picked folder that holds no game files still
        //     gets one, as before.
        {
            Context c = phone("picked_game_folder");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "27: the migration succeeds");
            File gameFolder = new File(Environment.storage, "Download/WWE 2K14");
            write(new File(gameFolder, "WWE-2K14.iso"), "the disc image");
            check(UserFolder.rootFor(gameFolder).equals(gameFolder), "27: the game folder picked is the root itself");
            File other = new File(Environment.storage, "Download/WWE 2K14 - apkvision.org");
            check(UserFolder.rootFor(other).equals(new File(other, "WWE 2K14")), "27: a folder without game files still gets its own WWE 2K14");
            File r = UserFolder.rootFor(gameFolder);
            write(new File(UserFolder.defaultDir(), "launcher_settings.json"),
                    "{\"game_uri\": \"content://com.android.externalstorage.documents/document/primary%3ADownload%2FWWE%202K14%2FWWE%202K14.iso\"}\n");
            check(UserFolder.move(c, r, false, null).ok, "27: the move into the game folder succeeds");
            check(UserFolder.choice(c).equals("game"), "27: the choice is game, not the folder's path");
            check("our save".equals(read(new File(gameFolder, "saves/content/0000/545408B2/00000001/save.dat"))), "27: the save is in the game folder");
            check(UserFolder.homeDir(c).equals(gameFolder), "27: the root is the game folder");
            check(UserFolder.logsDir(c).equals(new File(gameFolder, "logs")), "27: the logs folder is the game folder's logs/");
        }
        // 28. The storage repair (v4): the phone's root is the WWE 2K14 folder the old pick made inside the
        //     download folder (Download/WWE 2K14 - apkvision.org/WWE 2K14), while the game folder is
        //     Download/WWE 2K14 — the ISO moved there and the game file was picked from it. The migration
        //     moves the root's contents into the game folder, the choice becomes "game", the marker becomes
        //     "4", and the old root is gone. Before: the root is the apkvision folder; after: the root is
        //     the ISO folder.
        {
            Context c = phone("repair_apkvision");
            File gameFolder = new File(Environment.storage, "Download/WWE 2K14");
            write(new File(gameFolder, "WWE-2K14.iso"), "the disc image");
            File oldRoot = new File(Environment.storage, "Download/WWE 2K14 - apkvision.org/WWE 2K14");
            write(new File(stateDir(), "migrated"), "3\n");
            write(new File(stateDir(), "user_folder.txt"), oldRoot.getAbsolutePath() + "\n");
            write(new File(oldRoot, "saves/content/0000/545408B2/00000001/save.dat"), "the apkvision save");
            write(new File(oldRoot, "saves/cache/shaders/a.bin"), "shader cache");
            write(new File(oldRoot, "saves/keybinds.toml"), "keys");
            write(new File(oldRoot, "mods/superstars/pack.json"), "our pack");
            write(new File(oldRoot, "dlc/pack1"), "dlc 1");
            write(new File(oldRoot, "logs/wwe2k14_004.log"), "run 004");
            write(new File(oldRoot, "logs/wwe2k14_005.log"), "run 005");
            write(new File(oldRoot, "logs/wwe2k14_005.1.log"), "run 005 part");
            write(new File(oldRoot, "logs/launcher.log"), "launcher");
            write(new File(oldRoot, "indonesian_strings.bin"), "translations");
            write(new File(oldRoot, "launcher_settings.json"),
                    "{\"game_uri\": \"content://com.android.externalstorage.documents/document/primary%3ADownload%2FWWE%202K14%2FWWE%202K14.iso\"}\n");
            write(new File(oldRoot, ".wwe2k14-root"), "x");
            check(UserFolder.migrateIfNeeded(c), "28: the migration succeeds");
            check(UserFolder.choice(c).equals("game"), "28: the choice is game");
            check(UserFolder.homeDir(c).equals(gameFolder), "28: the root is the ISO folder, not the apkvision folder: " + UserFolder.homeDir(c));
            check(UserFolder.logsDir(c).equals(new File(gameFolder, "logs")), "28: the logs folder is the ISO folder's logs/");
            check("the apkvision save".equals(read(new File(gameFolder, "saves/content/0000/545408B2/00000001/save.dat"))), "28: the save moved into the ISO folder");
            check("keys".equals(read(new File(gameFolder, "saves/keybinds.toml"))), "28: the keybinds moved");
            check("our pack".equals(read(new File(gameFolder, "mods/superstars/pack.json"))), "28: the mods moved");
            check("dlc 1".equals(read(new File(gameFolder, "dlc/pack1"))), "28: the dlc moved");
            check("translations".equals(read(new File(gameFolder, "indonesian_strings.bin"))), "28: the translation file moved");
            check("run 004".equals(read(new File(gameFolder, "logs/wwe2k14_004.log"))), "28: the older game log moved");
            check(!new File(oldRoot, "logs/wwe2k14_004.log").exists(), "28: the older game log left the old root");
            check("run 005".equals(read(new File(gameFolder, "logs/wwe2k14_005.log"))), "28: the newest game log was copied into the ISO folder");
            check("run 005 part".equals(read(new File(gameFolder, "logs/wwe2k14_005.1.log"))), "28: the rotated part was copied");
            check("launcher".equals(read(new File(gameFolder, "logs/launcher.log"))), "28: the launcher log moved");
            check(!new File(oldRoot, "saves/cache").exists(), "28: the old shader cache is gone with the old root");
            check(!oldRoot.exists(), "28: the old root is gone");
            check("the disc image".equals(read(new File(gameFolder, "WWE-2K14.iso"))), "28: the disc image stayed");
            check("4".equals(read(marker()).trim()), "28: the marker holds the version");
            check(gameFolder.getAbsolutePath().equals(read(new File(stateDir(), "game_folder.txt")).trim()), "28: the game folder is recorded");
            check(UserFolder.state(c).equals("default"), "28: the ISO folder reads as the default");
            check(read(new File(stateDir(), "migration.txt")).contains("the root moves into the game folder"), "28: the journal names the repair");
        }
        // 29. No repair when the root already is the game folder: a shared choice naming the ISO folder
        //     stays exactly as it is (the migration does not re-home it), and the marker still advances.
        {
            Context c = phone("repair_already");
            File gameFolder = new File(Environment.storage, "Download/WWE 2K14");
            write(new File(gameFolder, "WWE-2K14.iso"), "the disc image");
            write(new File(gameFolder, "launcher_settings.json"),
                    "{\"game_uri\": \"content://com.android.externalstorage.documents/document/primary%3ADownload%2FWWE%202K14%2FWWE%202K14.iso\"}\n");
            write(new File(stateDir(), "migrated"), "3\n");
            write(new File(stateDir(), "user_folder.txt"), gameFolder.getAbsolutePath() + "\n");
            write(new File(gameFolder, "saves/content/keep.dat"), "the keep save");
            check(UserFolder.migrateIfNeeded(c), "29: the migration succeeds");
            check(UserFolder.choice(c).equals(gameFolder.getAbsolutePath()), "29: the choice is untouched");
            check(UserFolder.homeDir(c).equals(gameFolder), "29: the root is still the ISO folder");
            check("the keep save".equals(read(new File(gameFolder, "saves/content/keep.dat"))), "29: the save is untouched");
            check("4".equals(read(marker()).trim()), "29: the marker holds the version");
            check(read(new File(stateDir(), "migration.txt")).contains("the root stays: it already is the game folder"), "29: the journal names the skipped repair");
        }
        // 30. No repair when no game folder is known: a picked root stays where it is, the marker still
        //     advances, and the files are untouched.
        {
            Context c = phone("repair_unknown");
            File custom = new File(Environment.storage, "Games");
            write(new File(stateDir(), "migrated"), "3\n");
            write(new File(stateDir(), "user_folder.txt"), custom.getAbsolutePath() + "\n");
            write(new File(custom, "saves/content/keep.dat"), "the keep save");
            write(new File(custom, ".wwe2k14-root"), "x");
            check(UserFolder.migrateIfNeeded(c), "30: the migration succeeds");
            check(UserFolder.choice(c).equals(custom.getAbsolutePath()), "30: the choice is untouched");
            check(UserFolder.homeDir(c).equals(custom), "30: the root stays the picked folder");
            check("the keep save".equals(read(new File(custom, "saves/content/keep.dat"))), "30: the save is untouched");
            check("4".equals(read(marker()).trim()), "30: the marker holds the version");
            check(read(new File(stateDir(), "migration.txt")).contains("the root stays: the game folder is not known yet"), "30: the journal names the skipped repair");
        }
        // 31. "USE GAME FOLDER" passes the game folder itself (not 0/WWE2K14): the move lands there and
        //     the choice becomes "game", not the folder's path.
        {
            Context c = phone("button_game_folder");
            File gameFolder = new File(Environment.storage, "Download/WWE 2K14");
            write(new File(gameFolder, "WWE-2K14.iso"), "the disc image");
            write(new File(c.externalFilesDir, "launcher_settings.json"),
                    "{\"game_uri\": \"content://com.android.externalstorage.documents/document/primary%3ADownload%2FWWE%202K14%2FWWE%202K14.iso\"}\n");
            oldChoice(c, "app");
            check(UserFolder.migrateIfNeeded(c), "31: the migration succeeds");
            check(UserFolder.choice(c).equals("game"), "31: the migration already moved the root to the game folder");
            File custom = new File(Environment.storage, "Games");
            check(UserFolder.move(c, custom, false, null).ok, "31: the move to a picked folder succeeds");
            UserFolder.Result back = UserFolder.move(c, gameFolder, false, null);
            check(back.ok, "31: the move back to the game folder succeeds: " + back.message);
            check(UserFolder.choice(c).equals("game"), "31: the choice is game, not the game folder's path");
            check("our save".equals(read(new File(gameFolder, "saves/content/0000/545408B2/00000001/save.dat"))), "31: the save is back in the game folder");
            check(UserFolder.logsDir(c).equals(new File(gameFolder, "logs")), "31: the logs folder is the game folder's logs/");
        }
        // 32. A game file in the old root never moves: a disc image the old root still holds stays there,
        //     and the old root stays with it (named in the journal), while everything of ours moves up.
        {
            Context c = phone("repair_keeps_iso");
            File gameFolder = new File(Environment.storage, "Download/WWE 2K14");
            write(new File(gameFolder, "WWE-2K14.iso"), "the disc image");
            File oldRoot = new File(Environment.storage, "Download/WWE 2K14 - apkvision.org/WWE 2K14");
            write(new File(stateDir(), "migrated"), "3\n");
            write(new File(stateDir(), "user_folder.txt"), oldRoot.getAbsolutePath() + "\n");
            write(new File(oldRoot, "WWE-2K14.iso"), "the old disc image");
            write(new File(oldRoot, "saves/content/keep.dat"), "the keep save");
            write(new File(oldRoot, "launcher_settings.json"),
                    "{\"game_uri\": \"content://com.android.externalstorage.documents/document/primary%3ADownload%2FWWE%202K14%2FWWE%202K14.iso\"}\n");
            write(new File(oldRoot, ".wwe2k14-root"), "x");
            check(UserFolder.migrateIfNeeded(c), "32: the migration succeeds");
            check(UserFolder.choice(c).equals("game"), "32: the choice is game");
            check("the keep save".equals(read(new File(gameFolder, "saves/content/keep.dat"))), "32: the save moved into the ISO folder");
            check("the old disc image".equals(read(new File(oldRoot, "WWE-2K14.iso"))), "32: the old disc image stayed in the old root");
            check("the disc image".equals(read(new File(gameFolder, "WWE-2K14.iso"))), "32: the ISO folder's disc image stayed");
            check(oldRoot.exists(), "32: the old root stays (it still holds a game file)");
            check(read(new File(stateDir(), "migration.txt")).contains("the old root stays"), "32: the journal says the old root stays");
        }
        // 33. No repair when the game folder sits inside the picked root: the root stays exactly as it
        //     is (moving it into the game folder would move the game folder into itself), and the marker
        //     still advances.
        {
            Context c = phone("repair_inside");
            File parent = new File(Environment.storage, "Download");
            File gameFolder = new File(parent, "WWE 2K14");
            write(new File(gameFolder, "WWE-2K14.iso"), "the disc image");
            write(new File(parent, "launcher_settings.json"),
                    "{\"game_uri\": \"content://com.android.externalstorage.documents/document/primary%3ADownload%2FWWE%202K14%2FWWE%202K14.iso\"}\n");
            write(new File(stateDir(), "migrated"), "3\n");
            write(new File(stateDir(), "user_folder.txt"), parent.getAbsolutePath() + "\n");
            write(new File(parent, "saves/content/keep.dat"), "the keep save");
            check(UserFolder.migrateIfNeeded(c), "33: the migration succeeds");
            check(UserFolder.choice(c).equals(parent.getAbsolutePath()), "33: the choice is untouched");
            check(UserFolder.homeDir(c).equals(parent), "33: the root stays the picked folder");
            check("the keep save".equals(read(new File(parent, "saves/content/keep.dat"))), "33: the save is untouched");
            check("4".equals(read(marker()).trim()), "33: the marker holds the version");
            check(read(new File(stateDir(), "migration.txt")).contains("the root stays: the game folder sits inside it"), "33: the journal names the skipped repair");
        }
        // 34. The driver choice survives the legacy fold (0.7.3-beta.1 lost it on the test phone: the
        //     game ran on the phone's own driver after the update). Two settings files meeting in the
        //     fold settle newer-wins, so a driverless copy must not park the choice in a .1 file, in
        //     either direction; and a stale driver_trial left in the old folder must not be folded
        //     into the root, where it reads as a failed PLAY and clears the choice.
        {
            String driver = "user:malisx2_0.7.0__7ff78affed_";
            long old = 1_700_000_000_000L, newer = old + 86_400_000L;
            for (int arm = 0; arm < 2; arm++) {
                Context c = phone("fold_driver_" + arm);
                UserFolder.resetSweepsForTest();
                File gameFolder = new File(Environment.storage, "Download/WWE 2K14");
                write(new File(gameFolder, "WWE-2K14.iso"), "the disc image");
                write(new File(stateDir(), "migrated"), "4\n");
                write(new File(stateDir(), "user_folder.txt"), "game\n");
                write(new File(stateDir(), "game_folder.txt"), gameFolder.getAbsolutePath() + "\n");
                File live = new File(gameFolder, "launcher_settings.json");
                File left = new File(UserFolder.defaultDir(), "launcher_settings.json");
                // arm 0: the choice is in the older copy left behind; arm 1: in the live copy, and
                // the driverless copy left behind is the newer one.
                write(live, arm == 0 ? "{\"driver\": \"\", \"language\": 16}\n" : "{\"driver\": \"" + driver + "\"}\n");
                write(left, arm == 0 ? "{\"driver\": \"" + driver + "\"}\n" : "{\"driver\": \"\", \"language\": 16}\n");
                live.setLastModified(arm == 0 ? newer : old);
                left.setLastModified(arm == 0 ? old : newer);
                write(new File(UserFolder.defaultDir(), "driver_trial"), driver + "\n");
                write(new File(UserFolder.defaultDir(), "driver_ask"), driver + "\n");
                check(UserFolder.migrateIfNeeded(c), "34." + arm + ": the fold runs");
                check(read(live) != null && read(live).contains(driver),
                        "34." + arm + ": the driver choice is readable in the live settings: " + read(live));
                check(!new File(gameFolder, "driver_trial").exists(), "34." + arm + ": no stale driver_trial folded in");
                check(!new File(gameFolder, "driver_ask").exists(), "34." + arm + ": no stale driver_ask folded in");
            }
        }
        // 35. The driver choice survives a folder move onto a folder whose settings are newer but
        //     driverless: the new root's settings name the driver afterwards.
        {
            String driver = "user:malisx2_0.7.0__7ff78affed_";
            long old = 1_700_000_000_000L, newer = old + 86_400_000L;
            Context c = phone("move_driver");
            UserFolder.resetSweepsForTest();
            File gameFolder = new File(Environment.storage, "Download/WWE 2K14");
            write(new File(gameFolder, "WWE-2K14.iso"), "the disc image");
            write(new File(stateDir(), "migrated"), "4\n");
            write(new File(stateDir(), "user_folder.txt"), "game\n");
            write(new File(stateDir(), "game_folder.txt"), gameFolder.getAbsolutePath() + "\n");
            File live = new File(gameFolder, "launcher_settings.json");
            write(live, "{\"driver\": \"" + driver + "\"}\n");
            live.setLastModified(old);
            write(new File(gameFolder, "saves/content/keep.dat"), "the keep save");
            File custom = new File(Environment.storage, "Games");
            File target = new File(custom, "launcher_settings.json");
            write(target, "{\"driver\": \"\", \"language\": 16}\n");
            target.setLastModified(newer);
            check(UserFolder.move(c, custom, false, null).ok, "35: the move succeeds");
            check(read(target) != null && read(target).contains(driver),
                    "35: the driver choice is readable at the new root: " + read(target));
        }
    }
}
