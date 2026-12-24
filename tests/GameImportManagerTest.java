// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.*;
import java.util.zip.*;

public final class GameImportManagerTest {
    private static void require(boolean condition, String message) {
        if (!condition) throw new AssertionError(message);
    }
    private static void zip(File file, String prefix, boolean unsafe) throws Exception {
        try (ZipOutputStream out = new ZipOutputStream(new FileOutputStream(file))) {
            List<String> names = new ArrayList<>(Arrays.asList(ZipImporter.REQUIRED));
            names.add("swep1rcr.exe");
            if (unsafe) names.add("../escape");
            for (String name : names) {
                out.putNextEntry(new ZipEntry(prefix + name.toUpperCase(Locale.ROOT)));
                out.write(new byte[20]);
                out.closeEntry();
            }
        }
    }
    private static void idle(GameImportManager manager) throws Exception {
        long until = System.nanoTime() + TimeUnit.MINUTES.toNanos(4);
        while (manager.busy() && System.nanoTime() < until) Thread.sleep(10);
        require(!manager.busy(), "Import worker did not finish");
    }
    private static File recoveryFixture(File files, File verified, boolean backupCopy) throws Exception {
        File backup = new File(files, (backupCopy ? "game-backup-" : "import-") + UUID.randomUUID());
        for (String path : Arrays.asList("import.complete", "swep1rcr.exe")) {
            File file = new File(backup, path); file.getParentFile().mkdirs();
            Files.copy(new File(verified, path).toPath(), file.toPath());
        }
        for (String path : ZipImporter.REQUIRED) {
            File file = new File(backup, path); file.getParentFile().mkdirs();
            Files.write(file.toPath(), new byte[32]);
        }
        return backup;
    }
    public static void main(String[] args) throws Exception {
        Path workspace = Paths.get(args[1]).toRealPath();
        Path temp = Files.createTempDirectory(workspace, "discovery-test-");
        require(temp.toRealPath().startsWith(workspace), "Test directory escaped workspace");
        try {
            File downloads = new File(temp.toFile(), "Download");
            File files = new File(temp.toFile(), "private");
            require(downloads.mkdir() && files.mkdir(), "Could not create test folders");
            GameImportManager manager = new GameImportManager(files);
            // A non-empty revision hides the setup page on a clean install.
            require(!manager.installed() && manager.revision().isEmpty() && manager.gamePath().isEmpty()
                    && !manager.status().isEmpty(), "Clean install reported an installed game");
            require(manager.scanDownloads(downloads), "Empty scan rejected");
            idle(manager);
            require(!manager.installed() && manager.status().startsWith("No complete"), "Empty scan behavior");
            require(manager.revision().isEmpty(), "Empty scan hid the setup page");
            File root = new File(downloads, "arbitrary-name.ZIP");
            zip(root, "", false);
            require(GameZipFinder.find(downloads).size() == 1, "Case-insensitive root archive not found");
            manager.scanDownloads(downloads);
            idle(manager);
            require(!manager.installed() && manager.status().contains("GOG"), "Unsupported executable accepted");
            File nested = new File(downloads, "second.zip");
            zip(nested, "Outer/My Game/", false);
            require(GameZipFinder.find(downloads).size() == 2, "Nested game root not found");
            manager.scanDownloads(downloads);
            idle(manager);
            require(!manager.installed() && manager.status().startsWith("Several"), "Ambiguous ZIP auto-selected");
            require(root.delete() && nested.delete(), "Could not remove synthetic archives");
            zip(root, "", true);
            Files.write(nested.toPath(), new byte[]{0x50, 0x4b, 3, 4});
            Files.write(new File(downloads, "copy.zip.partial").toPath(), new byte[]{0});
            require(GameZipFinder.find(downloads).isEmpty(), "Unsafe/incomplete archive selected");
            require(root.delete() && nested.delete(), "Could not remove invalid archives");
            File missing = new File(temp.toFile(), "missing");
            manager.scanDownloads(missing);
            idle(manager);
            require(manager.status().contains("Cannot read Downloads"), "Access error not explained");
            CountDownLatch opened = new CountDownLatch(1), release = new CountDownLatch(1);
            require(manager.importSelected(() -> {
                opened.countDown();
                if (!release.await(10, TimeUnit.SECONDS)) throw new IOException("Test gate timed out");
                return new ByteArrayInputStream(new byte[0]);
            }), "Manual import not started");
            require(opened.await(10, TimeUnit.SECONDS), "Worker not started");
            require(manager.busy() && manager.revision().isEmpty(), "Active import exposed a revision");
            require(!manager.scanDownloads(downloads) && !manager.importSelected(() -> null),
                    "Concurrent import was accepted");
            release.countDown();
            idle(manager);
            require(!manager.installed() && manager.revision().isEmpty() && manager.status().startsWith("Import failed"),
                    "Failed first import hid the setup page");
            String oldRevision = manager.revision();
            File actual = new File(downloads, "My owned game.zip");
            Files.copy(Paths.get(args[0]), actual.toPath());
            GameZipFinder.Candidate candidate = GameZipFinder.find(downloads).get(0);
            require(candidate.unchanged() && candidate.expandedBytes > 1000000, "Real archive not discovered");
            manager.scanDownloads(downloads);
            idle(manager);
            require(manager.installed() && !manager.revision().equals(oldRevision), manager.status());
            File model = new File(manager.gamePath(), "out_modelblock.bin");
            long modified = model.lastModified(), bytes = model.length();
            String revision = manager.revision();
            manager.scanDownloads(downloads);
            idle(manager);
            require(manager.revision().equals(revision) && model.lastModified() == modified,
                    "Automatic scan replaced installed game");
            manager.importSelected(() -> new ByteArrayInputStream(new byte[0]));
            idle(manager);
            require(manager.installed() && model.length() == bytes && manager.revision().equals(revision),
                    "Failed replacement damaged the import");
            GameImportManager restarted = new GameImportManager(files);
            require(!restarted.revision().isEmpty(), "Restart did not report the installed game");
            require(restarted.installed() && restarted.gamePath().equals(manager.gamePath()),
                    "Fresh process failed to recognize import");
            require(actual.length() == candidate.bytes && actual.lastModified() == candidate.modified,
                    "Import changed source ZIP");
            File destination = new File(files, "game");
            File validatedStage = new File(files, "import-" + UUID.randomUUID());
            require(destination.renameTo(validatedStage), "Could not simulate first-install publication gap");
            GameImportManager firstRecovery = new GameImportManager(files);
            require(firstRecovery.installed() && !validatedStage.exists() && model.length() == bytes &&
                    model.lastModified() == modified, "Completed first-install extraction was not recovered intact");
            File backup = new File(files, "game-backup-" + UUID.randomUUID());
            require(destination.renameTo(backup), "Could not simulate interrupted publication");
            File pendingReplacement = recoveryFixture(files, backup, false);
            File abandoned = new File(files, "import-" + UUID.randomUUID());
            require(abandoned.mkdir(), "Could not create interrupted staging tree");
            Files.write(new File(abandoned, "partial").toPath(), new byte[5]);
            GameImportManager recovered = new GameImportManager(files);
            require(recovered.installed() && model.length() == bytes && model.lastModified() == modified &&
                    !backup.exists() && abandoned.isDirectory() && pendingReplacement.isDirectory(),
                    "Interrupted replacement did not prefer the committed backup");
            File stale = recoveryFixture(files, destination, true);
            new GameImportManager(files);
            require(stale.isDirectory() && model.length() == bytes, "Current import was replaced by stale backup");
            File unrelated = new File(files,"import-notes"); unrelated.mkdir();
            File note = new File(unrelated,"keep.txt"); Files.write(note.toPath(),new byte[]{42});
            File completed = new File(files,"import-"+UUID.randomUUID()); completed.mkdir();
            Files.write(new File(completed,"import.complete").toPath(),new byte[]{1});
            ZipImporter.cleanAbandonedStaging(files);
            require(!abandoned.exists() && completed.isDirectory() && stale.isDirectory() && note.isFile() && model.length()==bytes,
                    "Staging cleanup changed a recovery copy or unrelated files");
            // A successful verified replacement is the commit point for clearing stale backups.
            try(InputStream input=new FileInputStream(actual)) { ZipImporter.install(input,files,value->{}); }
            require(!stale.exists() && !completed.exists() && !pendingReplacement.exists() &&
                    note.isFile() && model.length()==bytes,
                    "Committed replacement did not clean obsolete backup safely");
            File ambiguousFiles = new File(temp.toFile(), "ambiguous"); ambiguousFiles.mkdir();
            File first = recoveryFixture(ambiguousFiles, destination, true),
                 second = recoveryFixture(ambiguousFiles, destination, true);
            GameImportManager ambiguous = new GameImportManager(ambiguousFiles);
            require(!ambiguous.installed() && first.exists() && second.exists() &&
                    ambiguous.status().contains("Several previous imports"), "Ambiguous backups were guessed or changed");
            File invalidFiles = new File(temp.toFile(), "invalid"); invalidFiles.mkdir();
            File invalid = recoveryFixture(invalidFiles, destination, true);
            Files.delete(new File(invalid, ZipImporter.REQUIRED[0]).toPath());
            require(!new GameImportManager(invalidFiles).installed() && invalid.exists(),
                    "Incomplete backup was restored");
            File stageFiles = new File(temp.toFile(), "ambiguous-stages"); stageFiles.mkdir();
            File stageOne = recoveryFixture(stageFiles, destination, false),
                 stageTwo = recoveryFixture(stageFiles, destination, false);
            GameImportManager ambiguousStages = new GameImportManager(stageFiles);
            require(!ambiguousStages.installed() && stageOne.exists() && stageTwo.exists() &&
                    ambiguousStages.status().contains("Several completed imports"),
                    "Ambiguous staging copies were guessed or changed");
            File invalidStageFiles = new File(temp.toFile(), "invalid-stages"); invalidStageFiles.mkdir();
            File badMarker = recoveryFixture(invalidStageFiles, destination, false);
            Files.write(new File(badMarker, "import.complete").toPath(), new byte[]{1});
            File badExe = recoveryFixture(invalidStageFiles, destination, false);
            Files.write(new File(badExe, "swep1rcr.exe").toPath(), new byte[32]);
            GameImportManager invalidStages = new GameImportManager(invalidStageFiles);
            require(!invalidStages.installed() && badMarker.exists() && badExe.exists(),
                    "Unverified completed staging was published or removed");
            System.out.println("PASS completed first-install recovery, committed-backup precedence, " +
                    "current-import precedence, backup/staging ambiguity, invalid marker/executable and " +
                    "incomplete-backup preservation, partial staging cleanup and post-commit cleanup");
            System.out.println("PASS discovery/import: root/nested/case, arbitrary filename, incomplete/unsafe ZIP, " +
                    "ambiguity, access failure, concurrent request gate, real GOG import, revision publication, " +
                    "restart/no-reimport and failed replacement preservation");
        } finally {
            // This generated tree was resolved and confined above; never delete source assets.
            try (java.util.stream.Stream<Path> paths = Files.walk(temp)) {
                for (Path path : (Iterable<Path>) paths.sorted(Comparator.reverseOrder())::iterator)
                    Files.delete(path);
            }
        }
    }
}
