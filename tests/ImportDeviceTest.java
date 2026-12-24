// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;

import android.app.Instrumentation;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.os.Bundle;
import android.os.Environment;
import android.util.Log;
import java.io.*;
import java.util.*;
import java.util.zip.*;

/** Runs in a separate app UID/private directory, never in the playable app. */
public final class ImportDeviceTest extends Instrumentation {
    private Bundle arguments;
    @Override public void onCreate(Bundle args) { super.onCreate(args); arguments = args; start(); }
    private static void require(boolean condition, String message) {
        if (!condition) throw new AssertionError(message);
    }
    private String availableScreen(Intent intent) {
        PackageManager pm = getTargetContext().getPackageManager();
        ResolveInfo resolved = pm.resolveActivity(intent, PackageManager.MATCH_DEFAULT_ONLY);
        if (resolved == null || resolved.activityInfo == null || !resolved.activityInfo.exported ||
                !resolved.activityInfo.enabled || !resolved.activityInfo.applicationInfo.enabled)
            return null;
        String permission = resolved.activityInfo.permission;
        if (permission != null &&
                pm.checkPermission(permission, getTargetContext().getPackageName()) != PackageManager.PERMISSION_GRANTED)
            return null;
        return resolved.activityInfo.packageName + "/" + resolved.activityInfo.name;
    }
    private static void idle(GameImportManager manager) throws Exception {
        long until = System.nanoTime() + 240000000000L;
        String last = "";
        while (manager.busy() && System.nanoTime() < until) {
            String status = manager.status();
            if (!last.equals(status)) { Log.i("RacerQuestImportCheck", status); last = status; }
            Thread.sleep(20);
        }
        require(!manager.busy(), "Import timed out");
    }
    @Override public void onStart() {
        Bundle result = new Bundle();
        try {
            require(getTargetContext().getPackageName().equals("org.racerquest.importcheck"),
                    "Test must run in its isolated package");
            if ("intents".equals(arguments.getString("mode"))) {
                String app = availableScreen(GameFileIntents.appAccess(getTargetContext().getPackageName()));
                String fallback = availableScreen(GameFileIntents.allAccess());
                String picker = availableScreen(GameFileIntents.chooseZip());
                require(app != null || fallback != null, "No accessible file-access settings screen");
                require(picker != null, "No accessible ZIP picker");
                result.putString("result", "PASS system installation screens resolve and are accessible: " +
                        "app access=" + app + "; fallback=" + fallback + "; ZIP picker=" + picker +
                        "; screens not opened and permission toggle interaction not tested");
                finish(-1, result);
                return;
            }
            File files = getTargetContext().getFilesDir();
            GameImportManager manager = new GameImportManager(files);
            File downloads = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS);
            boolean denied = "denied".equals(arguments.getString("mode"));
            require(Environment.isExternalStorageManager() != denied, "Unexpected storage permission state");
            require(!manager.installed(), "Expected a fresh private installation");
            if (denied) {
                manager.scanDownloads(downloads);
                idle(manager);
                require(!manager.installed(), "Imported without storage authorization");
                result.putString("result", "PASS denied access: no import; " + manager.status());
            } else {
                List<GameZipFinder.Candidate> candidates = GameZipFinder.find(downloads);
                require(candidates.size() == 1, "Need exactly one owned Racer archive in Downloads");
                GameZipFinder.Candidate source = candidates.get(0);
                long started = System.nanoTime();
                manager.scanDownloads(downloads);
                idle(manager);
                double seconds = (System.nanoTime() - started) / 1e9;
                require(manager.installed() && !manager.revision().equals("initial"), manager.status());
                int checked = 0;
                long bytes = 0;
                File game = new File(files, "game");
                try (ZipFile zip = new ZipFile(source.file)) {
                    String prefix = null;
                    Enumeration<? extends ZipEntry> entries = zip.entries();
                    while (entries.hasMoreElements()) {
                        String name = ZipImporter.safeName(entries.nextElement().getName());
                        if (name.equals("swep1rcr.exe") || name.endsWith("/swep1rcr.exe"))
                            prefix = name.substring(0, name.length() - 12);
                    }
                    require(prefix != null, "Missing game root");
                    entries = zip.entries();
                    byte[] buffer = new byte[128 * 1024];
                    while (entries.hasMoreElements()) {
                        ZipEntry entry = entries.nextElement();
                        String name = ZipImporter.safeName(entry.getName());
                        if (entry.isDirectory() || !name.startsWith(prefix)) continue;
                        String relative = name.substring(prefix.length());
                        if (!relative.startsWith("data/") && !relative.equals("swep1rcr.exe")) continue;
                        File extracted = new File(game, relative);
                        require(extracted.length() == entry.getSize(), "Wrong extracted size: " + relative);
                        CRC32 crc = new CRC32();
                        try (InputStream input = new FileInputStream(extracted)) {
                            int count;
                            while ((count = input.read(buffer)) != -1) crc.update(buffer, 0, count);
                        }
                        require(crc.getValue() == entry.getCrc(), "Wrong extracted data: " + relative);
                        ++checked;
                        bytes += extracted.length();
                    }
                }
                require(checked > 100 && bytes > 100000000, "Incomplete owned game validation");
                File model = new File(manager.gamePath(), "out_modelblock.bin");
                long modified = model.lastModified();
                String revision = manager.revision();
                manager.scanDownloads(downloads);
                idle(manager);
                require(manager.revision().equals(revision) && modified == model.lastModified(),
                        "Repeated scan replaced the import");
                manager.importSelected(() -> new ByteArrayInputStream(new byte[0]));
                idle(manager);
                require(manager.installed() && modified == model.lastModified() &&
                        revision.equals(manager.revision()), "Failed replacement harmed existing import");
                GameImportManager restarted = new GameImportManager(files);
                require(restarted.installed() && restarted.gamePath().equals(manager.gamePath()),
                        "Process restart lost installed game");
                File completeStage = new File(files, "import-" + UUID.randomUUID());
                require(game.renameTo(completeStage), "Cannot simulate completed first-install gap");
                GameImportManager recoveredStage = new GameImportManager(files);
                require(recoveredStage.installed() && !completeStage.exists() &&
                        modified == model.lastModified(), "Completed first install did not recover: " +
                        recoveredStage.status() + "; files=" + files + "; canonical=" + files.getCanonicalPath() +
                        "; stage=" + completeStage.exists() + "; mtime=" + modified + "/" + model.lastModified());
                File previous = new File(files, "game-backup-" + UUID.randomUUID());
                require(game.renameTo(previous), "Cannot simulate replacement rename gap");
                GameImportManager recoveredBackup = new GameImportManager(files);
                require(recoveredBackup.installed() && !previous.exists() &&
                        modified == model.lastModified(), "Validated backup did not recover");
                require(source.unchanged(), "Source ZIP changed during import");
                result.putString("result", "PASS fresh Downloads import: " + checked +
                        " files CRC-verified, " + bytes + " bytes, " + seconds +
                        " seconds; repeat scan/manager reconstruction/failed replacement preserve game " +
                        "and source ZIP; completed-stage and backup rename gaps recover");
            }
            finish(-1, result);
        } catch (Throwable error) {
            Log.e("RacerQuestImportCheck", "FAILED", error);
            result.putString("result", "FAIL " + error);
            finish(1, result);
        }
    }
}
