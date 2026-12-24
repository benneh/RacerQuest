// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;

import java.io.*;
import java.util.*;
import java.util.zip.*;

/** Reads ZIP directories only; never extracts unrelated archives or changes Downloads. */
public final class GameZipFinder {
    public static final class Candidate {
        public final File file;
        public final long bytes, modified, expandedBytes;
        Candidate(File file, long expandedBytes) {
            this.file = file;
            this.bytes = file.length();
            this.modified = file.lastModified();
            this.expandedBytes = expandedBytes;
        }
        public boolean unchanged() {
            return file.isFile() && bytes == file.length() && modified == file.lastModified();
        }
    }

    public static List<Candidate> find(File downloads) throws IOException {
        File[] files = downloads.listFiles();
        if (files == null) throw new IOException("Cannot read Downloads. Enable file access or select Choose game ZIP manually.");
        List<Candidate> matches = new ArrayList<>();
        String root = downloads.getCanonicalPath();
        for (File file : files) {
            if (!file.isFile() || !file.getName().toLowerCase(Locale.ROOT).endsWith(".zip")) continue;
            // Do not follow links outside the requested folder.
            if (!root.equals(file.getCanonicalFile().getParent())) continue;
            Candidate before = new Candidate(file, 0);
            try (ZipFile zip = new ZipFile(file)) {
                if (zip.size() > 20000) continue;
                Set<String> names = new HashSet<>();
                List<String> prefixes = new ArrayList<>();
                long expanded = 0;
                boolean invalid = false;
                Enumeration<? extends ZipEntry> entries = zip.entries();
                while (entries.hasMoreElements()) {
                    ZipEntry entry = entries.nextElement();
                    String name = ZipImporter.safeName(entry.getName());
                    if (!names.add(name) || entry.getSize() < 0 || entry.getSize() > 256L * 1024 * 1024) {
                        invalid = true;
                        break;
                    }
                    expanded += entry.getSize();
                    if (expanded > 3L * 1024 * 1024 * 1024) { invalid = true; break; }
                    if (!entry.isDirectory() && (name.equals("swep1rcr.exe") || name.endsWith("/swep1rcr.exe")))
                        prefixes.add(name.substring(0, name.length() - 12));
                }
                if (invalid || prefixes.size() != 1 || !before.unchanged()) continue;
                String prefix = prefixes.get(0);
                boolean complete = true;
                for (String required : ZipImporter.REQUIRED)
                    complete &= names.contains(prefix + required);
                if (complete) matches.add(new Candidate(file, expanded));
            } catch (IOException malformedOrCopying) {
                // An unrelated or still-copying archive must not block discovery.
            }
        }
        matches.sort(Comparator.comparing(c -> c.file.getName().toLowerCase(Locale.ROOT)));
        return matches;
    }
}
