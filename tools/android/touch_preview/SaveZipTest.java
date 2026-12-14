// Session 71: checks android/java/.../SaveZip.java on the PC with a made-up save folder (no game data): export leaves
// cache/ out, import replaces the save and keeps the old one as <save>.before_import (the newest two of that kind,
// journaled in save_backups.txt), a bad .zip leaves the save alone.
//   java SaveZipTest WORK_DIR   (tools/android/touch_preview.ps1 -SaveZip runs it)
import com.unknuw.wwe2k14.unofficial.SaveZip;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

public class SaveZipTest {
    static int failures = 0;
    static void check(String what, boolean ok) {
        System.out.println((ok ? "ok    " : "FAIL  ") + what);
        if (!ok) failures++;
    }
    static void write(File f, String text) throws IOException {
        f.getParentFile().mkdirs();
        try (FileOutputStream o = new FileOutputStream(f)) { o.write(text.getBytes(StandardCharsets.UTF_8)); }
    }
    static String read(File f) throws IOException { return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8); }
    static void wipe(File f) {
        File[] k = f.listFiles();
        if (k != null) for (File c : k) wipe(c);
        f.delete();
    }

    public static void main(String[] args) throws Exception {
        File work = new File(args[0]);
        wipe(work);
        File save = new File(work, "wwe2k14");
        write(new File(save, "profile/save.dat"), "old save");
        write(new File(save, "cache/pipelines.bin"), "cache");
        ByteArrayOutputStream zip = new ByteArrayOutputStream();
        int n = SaveZip.export(save, zip);
        check("export: 1 file (cache left out)", n == 1);

        write(new File(save, "profile/save.dat"), "newer save");
        int m = SaveZip.importTo(new ByteArrayInputStream(zip.toByteArray()), save);
        check("import: 1 file", m == 1);
        check("import: the exported save is back", read(new File(save, "profile/save.dat")).equals("old save"));
        check("import: the replaced save is kept", read(new File(work, "wwe2k14.before_import/profile/save.dat")).equals("newer save"));
        check("import: the cache moves back with the game", new File(save, "cache/pipelines.bin").isFile());
        check("import: the backup is journaled", read(new File(work, "save_backups.txt")).contains("kept wwe2k14.before_import"));

        // S170 backup rule: the next import keeps two (the previous backup becomes _old), and a third
        // removes only the oldest of the same kind, journaled - never silently, never at start-up.
        write(new File(save, "profile/save.dat"), "third save");
        SaveZip.importTo(new ByteArrayInputStream(zip.toByteArray()), save);
        check("second import: the replaced save is kept", read(new File(work, "wwe2k14.before_import/profile/save.dat")).equals("third save"));
        check("second import: the first backup is the older one", read(new File(work, "wwe2k14.before_import_old/profile/save.dat")).equals("newer save"));
        write(new File(save, "profile/save.dat"), "fourth save");
        SaveZip.importTo(new ByteArrayInputStream(zip.toByteArray()), save);
        check("third import: two backups, the oldest rotated out",
                read(new File(work, "wwe2k14.before_import/profile/save.dat")).equals("fourth save")
                        && read(new File(work, "wwe2k14.before_import_old/profile/save.dat")).equals("third save"));
        String journal = read(new File(work, "save_backups.txt"));
        check("third import: the removal is journaled", journal.contains("removed oldest wwe2k14.before_import_old")
                && journal.contains("kept as older wwe2k14.before_import_old"));

        ByteArrayOutputStream bad = new ByteArrayOutputStream();
        try (ZipOutputStream z = new ZipOutputStream(bad)) {
            z.putNextEntry(new ZipEntry("../escape.txt"));
            z.write(1);
            z.closeEntry();
        }
        boolean threw = false;
        try { SaveZip.importTo(new ByteArrayInputStream(bad.toByteArray()), save); } catch (IOException e) { threw = true; }
        check("a .zip with ../ is refused", threw && !new File(work, "escape.txt").exists());
        check("... and the save is untouched", read(new File(save, "profile/save.dat")).equals("old save"));
        threw = false;
        try { SaveZip.importTo(new ByteArrayInputStream(new byte[] {1, 2, 3}), save); } catch (IOException e) { threw = true; }
        check("a file that is not a .zip is refused", threw && read(new File(save, "profile/save.dat")).equals("old save"));
        System.out.println(failures == 0 ? "all checks passed" : failures + " check(s) failed");
        System.exit(failures == 0 ? 0 : 1);
    }
}
