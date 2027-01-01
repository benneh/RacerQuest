// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;

import java.io.*;
import java.nio.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.*;
import java.util.regex.*;
import java.util.zip.*;

/**
 * Converts a player's own community texture pack (textures/NNNN.png plus textures/manifest.json,
 * the SWE1R HD Redraw layout) into one compressed file that native/hd_textures.cpp maps.
 * Only the pictures are read. Programs inside a pack are never extracted or run, and the
 * imported game files are not changed.
 */
public final class HdTexturePack {
    public interface Progress { void update(String status); }
    /** Returns null when the bytes are not a readable picture. */
    public interface Decoder { Picture decode(byte[] file); }
    public static final class Picture {
        final int width, height;
        final int[] argb;
        public Picture(int width, int height, int[] argb) { this.width = width; this.height = height; this.argb = argb; }
    }
    public static final class Candidate {
        public final File file;
        public final int scale;
        Candidate(File file, int scale) { this.file = file; this.scale = scale; }
    }
    static final String NAME = "hd-textures.pack";
    static final int VERSION = 1, HEADER = 32, ENTRY = 24, TEXTURES = 1648;
    private static final int FILE_LIMIT = 32 * 1024 * 1024, SIDE_LIMIT = 2048;
    private static final Pattern PICTURE = Pattern.compile("(?:.*/)?textures/(\\d{4})\\.png");
    private static final Pattern OBJECT = Pattern.compile("\\{[^{}]*\\}");
    private static final Pattern INDEX = Pattern.compile("\"index\"\\s*:\\s*(\\d{1,5})");
    private static final Pattern WIDTH = Pattern.compile("\"width\"\\s*:\\s*(\\d{1,5})");
    private HdTexturePack() {}

    static File installed(File files) { return new File(files, NAME); }

    /** Packs in Downloads, most detailed first. Reads ZIP directories and manifests only. */
    public static List<Candidate> find(File downloads) {
        List<Candidate> found = new ArrayList<>();
        File[] files = downloads.listFiles();
        if (files == null) return found;
        for (File file : files) {
            if (!file.isFile() || !file.getName().toLowerCase(Locale.ROOT).endsWith(".zip")) continue;
            try (ZipFile zip = new ZipFile(file)) {
                if (zip.size() > 20000) continue;
                Map<Integer, Integer> widths = null;
                ZipEntry sample = null;
                Enumeration<? extends ZipEntry> entries = zip.entries();
                while (entries.hasMoreElements()) {
                    ZipEntry entry = entries.nextElement();
                    String name = ZipImporter.safeName(entry.getName());
                    if (name.endsWith("textures/manifest.json"))
                        try (InputStream in = zip.getInputStream(entry)) { widths = manifest(read(in)); }
                    else if (sample == null && PICTURE.matcher(name).matches()) sample = entry;
                }
                if (widths == null || sample == null) continue;
                Matcher id = PICTURE.matcher(ZipImporter.safeName(sample.getName()));
                if (!id.matches()) continue;
                Integer original = widths.get(Integer.parseInt(id.group(1)));
                byte[] head = new byte[24];
                try (DataInputStream in = new DataInputStream(zip.getInputStream(sample))) { in.readFully(head); }
                // The PNG header holds the width at byte 16.
                int width = ByteBuffer.wrap(head).getInt(16);
                if (original != null && original > 0 && width >= original) found.add(new Candidate(file, width / original));
            } catch (IOException | IllegalArgumentException unrelatedOrCopying) {
                // Another archive, or one still being copied, must not stop the search.
            }
        }
        found.sort((a, b) -> a.scale != b.scale ? b.scale - a.scale : a.file.getName().compareTo(b.file.getName()));
        return found;
    }

    private static byte[] read(InputStream in) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buffer = new byte[65536];
        int n;
        while ((n = in.read(buffer)) != -1) {
            out.write(buffer, 0, n);
            if (out.size() > FILE_LIMIT) throw new IOException("A file in the texture pack is too large");
        }
        return out.toByteArray();
    }

    /** Original width by texture number. */
    static Map<Integer, Integer> manifest(byte[] json) {
        Map<Integer, Integer> widths = new HashMap<>();
        Matcher object = OBJECT.matcher(new String(json, StandardCharsets.UTF_8));
        while (object.find()) {
            Matcher index = INDEX.matcher(object.group()), width = WIDTH.matcher(object.group());
            if (index.find() && width.find()) widths.put(Integer.parseInt(index.group(1)), Integer.parseInt(width.group(1)));
        }
        return widths;
    }

    /** All levels of one picture, largest first, or null if its size cannot be stored. */
    static byte[] compress(Picture picture, int[] levels) {
        int width = picture.width, height = picture.height, bytes = 0, count = 0;
        if (width < 4 || height < 4 || width > SIDE_LIMIT || height > SIDE_LIMIT) return null;
        for (int w = width, h = height; w >= 4 && h >= 4 && w % 4 == 0 && h % 4 == 0; w /= 2, h /= 2, ++count)
            bytes += AstcEncoder.size(w, h);
        if (count == 0) return null;
        byte[] out = new byte[bytes];
        int[] argb = picture.argb;
        for (int i = 0, at = 0; i < count; ++i) {
            AstcEncoder.encode(argb, width, height, out, at);
            at += AstcEncoder.size(width, height);
            if (i + 1 < count) argb = AstcEncoder.halve(argb, width, height);
            width /= 2; height /= 2;
        }
        levels[0] = count;
        return out;
    }

    /** Builds the new file beside the old one, which stays in use until this one is complete. */
    public static int install(InputStream input, File files, Decoder decoder, Progress progress) throws Exception {
        final File part = new File(files, NAME + ".part");
        final int workers = Math.max(1, Math.min(4, Runtime.getRuntime().availableProcessors() - 1));
        final ExecutorService pool = Executors.newFixedThreadPool(workers, work -> {
            Thread thread = new Thread(work, "TexturePack");
            thread.setPriority(Thread.MIN_PRIORITY);
            thread.setDaemon(true);
            return thread;
        });
        final Semaphore waiting = new Semaphore(workers * 2);
        final AtomicReference<Exception> failure = new AtomicReference<>();
        final AtomicInteger done = new AtomicInteger();
        final int table = HEADER + TEXTURES * ENTRY;
        final ByteBuffer index = ByteBuffer.allocate(table).order(ByteOrder.LITTLE_ENDIAN);
        final long[] end = {table};
        final int[] widths = new int[TEXTURES];
        Map<Integer, Integer> originals = null;
        boolean complete = false;
        try (RandomAccessFile file = new RandomAccessFile(part, "rw")) {
            file.setLength(0);
            Set<Integer> seen = new HashSet<>();
            int entries = 0;
            try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(input, 1 << 16))) {
                ZipEntry entry;
                while ((entry = zip.getNextEntry()) != null && failure.get() == null) {
                    if (++entries > 20000) throw new IOException("Too many ZIP entries");
                    String name = ZipImporter.safeName(entry.getName());
                    if (name.endsWith("textures/manifest.json")) { originals = manifest(read(zip)); continue; }
                    Matcher match = PICTURE.matcher(name);
                    if (!match.matches()) continue;
                    final int id = Integer.parseInt(match.group(1));
                    if (id >= TEXTURES) continue;
                    if (!seen.add(id)) throw new IOException("The ZIP holds texture " + id + " twice");
                    final byte[] png = read(zip);
                    waiting.acquire();
                    pool.execute(() -> {
                        try {
                            Picture picture = decoder.decode(png);
                            if (picture == null) throw new IOException("Texture " + id + " cannot be read");
                            int[] levels = new int[1];
                            byte[] data = compress(picture, levels);
                            if (data == null) return; // The original texture stays in use.
                            synchronized (file) {
                                file.seek(end[0]);
                                file.write(data);
                                int at = HEADER + id * ENTRY;
                                index.putLong(at, end[0]).putInt(at + 8, picture.width).putInt(at + 12, picture.height)
                                     .putInt(at + 16, levels[0]).putInt(at + 20, data.length);
                                widths[id] = picture.width;
                                end[0] += data.length;
                            }
                            int count = done.incrementAndGet();
                            if (count % 25 == 0) progress.update("Preparing HD textures: " + count);
                        } catch (Exception error) {
                            failure.compareAndSet(null, error);
                        } catch (OutOfMemoryError error) {
                            failure.compareAndSet(null, new IOException("Not enough memory to prepare the textures"));
                        } finally { waiting.release(); }
                    });
                }
            }
            pool.shutdown();
            if (!pool.awaitTermination(10, TimeUnit.MINUTES)) throw new IOException("Preparing the textures took too long");
            if (failure.get() != null) throw failure.get();
            if (originals == null || done.get() == 0)
                throw new IOException("This ZIP is not a supported HD texture pack");
            // The most common enlargement names the pack: 4x or 8x.
            Map<Integer, Integer> votes = new HashMap<>();
            for (int i = 0; i < TEXTURES; ++i) {
                Integer original = originals.get(i);
                if (widths[i] > 0 && original != null && original > 0) votes.merge(widths[i] / original, 1, Integer::sum);
            }
            int scale = 0, best = 0;
            for (Map.Entry<Integer, Integer> vote : votes.entrySet())
                if (vote.getValue() > best) { best = vote.getValue(); scale = vote.getKey(); }
            if (scale < 2) throw new IOException("The textures in this pack are no larger than the originals");
            index.put(0, (byte) 'R').put(1, (byte) 'Q').put(2, (byte) 'H').put(3, (byte) 'D');
            index.putInt(4, VERSION).putInt(8, scale).putInt(12, TEXTURES).putLong(16, end[0]).putInt(24, done.get());
            file.seek(0);
            file.write(index.array());
            file.getFD().sync();
            complete = true;
            // Checked above, so publication below replaces the previous pack only with a whole one.
        } finally {
            pool.shutdownNow();
            pool.awaitTermination(1, TimeUnit.MINUTES);
            if (!complete) part.delete();
        }
        Files.move(part.toPath(), installed(files).toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
        return done.get();
    }
}
