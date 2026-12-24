// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.TimeUnit;
import java.util.zip.*;

/** Whole installed folder, including GOG support files and explicit directories. */
public final class FullFolderImportTest {
    private static void require(boolean value, String message) {
        if (!value) throw new AssertionError(message);
    }
    public static void main(String[] args) throws Exception {
        File downloads = new File(args[0]), files = new File(args[1]);
        require(files.mkdir(), "Private test directory already exists");
        List<GameZipFinder.Candidate> candidates = GameZipFinder.find(downloads);
        require(candidates.size() == 1, "Full folder ZIP was not uniquely discovered");
        GameZipFinder.Candidate source = candidates.get(0);
        GameImportManager manager = new GameImportManager(files);
        require(manager.scanDownloads(downloads), "Scan did not start");
        long until = System.nanoTime() + TimeUnit.MINUTES.toNanos(4);
        while (manager.busy() && System.nanoTime() < until) Thread.sleep(10);
        require(!manager.busy() && manager.installed(), manager.status());
        Set<String> expected = new TreeSet<>();
        long bytes = 0; int extras = 0, directories = 0, pcRacers = 0, pcGlobal = 0;
        Path game = files.toPath().resolve("game");
        try (ZipFile archive = new ZipFile(source.file)) {
            String prefix = null;
            Enumeration<? extends ZipEntry> entries = archive.entries();
            while (entries.hasMoreElements()) {
                String name = ZipImporter.safeName(entries.nextElement().getName());
                if (name.endsWith("/swep1rcr.exe"))
                    prefix = name.substring(0, name.length() - 12);
            }
            require(prefix != null, "Missing installed folder wrapper");
            entries = archive.entries();
            while (entries.hasMoreElements()) {
                ZipEntry entry = entries.nextElement();
                if (entry.isDirectory()) { ++directories; continue; }
                String name = ZipImporter.safeName(entry.getName());
                require(name.startsWith(prefix), "Unexpected archive root");
                String relative = name.substring(prefix.length());
                if (!relative.equals("swep1rcr.exe") && !relative.startsWith("data/")) {
                    ++extras; continue;
                }
                expected.add(relative);
                if (relative.startsWith("data/player/") && relative.endsWith(".sav")) ++pcRacers;
                if (relative.equals("data/player/tgfd.dat")) ++pcGlobal;
                Path extracted = game.resolve(relative);
                require(Files.size(extracted) == entry.getSize(), "Wrong size: " + relative);
                CRC32 crc = new CRC32();
                try (InputStream input = Files.newInputStream(extracted)) {
                    byte[] buffer = new byte[128 * 1024]; int n;
                    while ((n = input.read(buffer)) != -1) crc.update(buffer, 0, n);
                }
                require(crc.getValue() == entry.getCrc(), "Wrong content: " + relative);
                bytes += entry.getSize();
            }
        }
        Set<String> actual = new TreeSet<>();
        try (java.util.stream.Stream<Path> paths = Files.walk(game)) {
            paths.filter(Files::isRegularFile).forEach(path ->
                actual.add(game.relativize(path).toString().replace('\\', '/')));
        }
        require(actual.remove("import.complete") && actual.equals(expected),
                "Unrelated support files were extracted, or game files were lost");
        require(extras > 0 && directories > 0 && expected.size() > 100,
                "Not a complete installed-folder fixture");
        require(source.unchanged(), "Source ZIP changed");
        System.out.println("PASS full-folder Downloads discovery/import: " + expected.size() +
                " game files CRC-verified, " + bytes + " bytes; " + extras +
                " unrelated files omitted; " + directories + " directory entries; PC racers=" + pcRacers + ", PC global=" + pcGlobal + "; ZIP unchanged");
    }
}
