// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;

import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;
import javax.imageio.ImageIO;

/** Host test. Arguments: scratch folder, then optional real pack ZIPs to convert and measure. */
public final class HdTexturePackTest {
    private static void require(boolean ok, String message) { if (!ok) throw new AssertionError(message); }
    static HdTexturePack.Picture decode(byte[] file) {
        try {
            BufferedImage image = ImageIO.read(new ByteArrayInputStream(file));
            if (image == null) return null;
            int w = image.getWidth(), h = image.getHeight();
            int[] argb = new int[w * h];
            if (image.getRaster().getNumBands() == 1) {
                // ImageIO applies a gamma curve to grey pictures; Android does not.
                int[] grey = image.getRaster().getSamples(0, 0, w, h, 0, (int[]) null);
                for (int i = 0; i < grey.length; ++i) argb[i] = 0xff000000 | grey[i] * 0x10101;
            } else image.getRGB(0, 0, w, h, argb, 0, w);
            return new HdTexturePack.Picture(w, h, argb);
        } catch (IOException e) { return null; }
    }
    private static int bits(byte[] b, int at, int first, int count) {
        int v = 0;
        for (int i = 0; i < count; ++i) v |= (b[at + (first + i) / 8] >> (first + i) % 8 & 1) << i;
        return v;
    }
    /** Independent reader for the three block kinds, following the ASTC bit layout. */
    static int[] read(byte[] data, int start, int width, int height) {
        int[] out = new int[width * height];
        for (int block = 0; block < width / 4 * (height / 4); ++block) {
            int at = start + block * 16, bx = block % (width / 4) * 4, by = block / (width / 4) * 4;
            int mode = bits(data, at, 0, 11);
            if ((mode & 0x1ff) == 0x1fc) {
                int p = (data[at + 15] & 255) << 24 | (data[at + 9] & 255) << 16 | (data[at + 11] & 255) << 8 | data[at + 13] & 255;
                for (int i = 0; i < 16; ++i) out[(by + i / 4) * width + bx + i % 4] = p;
                continue;
            }
            boolean opaque = mode == AstcEncoder.MODE_OPAQUE;
            require(opaque || mode == AstcEncoder.MODE_ALPHA, "Unknown block mode");
            require(bits(data, at, 11, 2) == 0 && bits(data, at, 13, 4) == (opaque ? 8 : 12), "Unknown endpoint mode");
            int[] v = new int[8];
            for (int i = 0; i < (opaque ? 6 : 8); ++i) v[i] = bits(data, at, 17 + i * 8, 8);
            if (opaque) v[6] = v[7] = 255;
            require(v[1] + v[3] + v[5] >= v[0] + v[2] + v[4], "Endpoints would be read as blue contracted");
            int step = opaque ? 3 : 2;
            for (int i = 0; i < 16; ++i) {
                int w = 0;
                for (int b = 0; b < step; ++b) w |= bits(data, at, 127 - i * step - b, 1) << b;
                int u = opaque ? w << 3 | w : w * 21;
                if (u > 32) ++u;
                int[] c = new int[4];
                for (int k = 0; k < 4; ++k) c[k] = (v[k * 2] * 257 * (64 - u) + v[k * 2 + 1] * 257 * u + 32 >> 6) >> 8;
                out[(by + i / 4) * width + bx + i % 4] = c[3] << 24 | c[0] << 16 | c[1] << 8 | c[2];
            }
        }
        return out;
    }
    static double error(int[] a, int[] b) {
        double sum = 0;
        for (int i = 0; i < a.length; ++i)
            for (int s = 0; s < 32; s += 8) { int d = (a[i] >>> s & 255) - (b[i] >>> s & 255); sum += d * d; }
        return sum / a.length / 4;
    }
    static double psnr(double error) { return error == 0 ? 99 : 10 * Math.log10(255 * 255 / error); }
    private static byte[] png(int w, int h, boolean alpha, int seed) throws IOException {
        BufferedImage image = new BufferedImage(w, h, alpha ? BufferedImage.TYPE_INT_ARGB : BufferedImage.TYPE_INT_RGB);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                image.setRGB(x, y, (alpha && x + y < w / 2 ? 0 : 255) << 24 | x * 255 / w << 16 | y * 255 / h << 8 | seed);
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        ImageIO.write(image, "png", out);
        return out.toByteArray();
    }
    private static void zip(File file, Map<String, byte[]> entries) throws IOException {
        try (ZipOutputStream out = new ZipOutputStream(new FileOutputStream(file))) {
            for (Map.Entry<String, byte[]> e : entries.entrySet()) {
                out.putNextEntry(new ZipEntry(e.getKey())); out.write(e.getValue()); out.closeEntry();
            }
        }
    }
    private static int install(File zip, File files) throws Exception {
        try (InputStream in = new FileInputStream(zip)) { return HdTexturePack.install(in, files, HdTexturePackTest::decode, s -> {}); }
    }
    private static void rejects(File zip, File files, byte[] before) throws Exception {
        boolean refused = false;
        try { install(zip, files); } catch (Exception expected) { refused = true; }
        require(refused, "Accepted " + zip.getName());
        require(Arrays.equals(before, Files.readAllBytes(HdTexturePack.installed(files).toPath())), "A failed import changed the pack in use");
        require(!new File(files, HdTexturePack.NAME + ".part").exists(), "A failed import left its working file");
    }
    private static double check(File zip, File files) throws Exception {
        double total = 0, worst = 99; long pixels = 0; String worstName = "";
        try (RandomAccessFile pack = new RandomAccessFile(HdTexturePack.installed(files), "r"); ZipFile source = new ZipFile(zip)) {
            byte[] table = new byte[HdTexturePack.HEADER + HdTexturePack.TEXTURES * HdTexturePack.ENTRY];
            pack.readFully(table);
            ByteBuffer index = ByteBuffer.wrap(table).order(ByteOrder.LITTLE_ENDIAN);
            require(index.getLong(16) == pack.length(), "Stored length differs");
            Enumeration<? extends ZipEntry> entries = source.entries();
            while (entries.hasMoreElements()) {
                ZipEntry e = entries.nextElement();
                if (!e.getName().matches(".*textures/\\d{4}\\.png")) continue;
                int id = Integer.parseInt(e.getName().substring(e.getName().length() - 8, e.getName().length() - 4));
                if (id >= HdTexturePack.TEXTURES) continue;
                byte[] png; try (DataInputStream in = new DataInputStream(source.getInputStream(e))) { png = new byte[(int) e.getSize()]; in.readFully(png); }
                HdTexturePack.Picture picture = decode(png);
                int at = HdTexturePack.HEADER + id * HdTexturePack.ENTRY, w = index.getInt(at + 8), h = index.getInt(at + 12);
                require(w == picture.width && h == picture.height && index.getInt(at + 16) > 0, "Missing texture " + id);
                byte[] data = new byte[index.getInt(at + 20)];
                pack.seek(index.getLong(at)); pack.readFully(data);
                double error = error(picture.argb, read(data, 0, w, h));
                total += error * w * h; pixels += (long) w * h;
                if (psnr(error) < worst) { worst = psnr(error); worstName = e.getName(); }
            }
        }
        System.out.printf("%s: average %.1f dB, worst %.1f dB (%s)%n", zip.getName(), psnr(total / pixels), worst, worstName);
        return psnr(total / pixels);
    }
    public static void main(String[] args) throws Exception {
        File root = Files.createTempDirectory(Paths.get(args[0]), "hd-test-").toFile(), files = new File(root, "files"), downloads = new File(root, "Download");
        files.mkdir(); downloads.mkdir();
        Map<String, byte[]> entries = new LinkedHashMap<>();
        entries.put("Pack/install.exe", new byte[]{1, 2, 3});
        entries.put("Pack/textures/0000.png", png(64, 32, false, 40));
        entries.put("Pack/textures/0007.png", png(32, 64, true, 90));
        entries.put("Pack/textures/9999.png", png(32, 64, true, 90));
        entries.put("Pack/textures/manifest.json", "[{\"index\": 0, \"width\": 8, \"height\": 4},\n {\"index\": 7, \"width\": 4, \"height\": 8}]".getBytes());
        File good = new File(downloads, "b.zip");
        zip(good, entries);
        require(install(good, files) == 2, "Wrong texture count");
        ByteBuffer head = ByteBuffer.wrap(Files.readAllBytes(HdTexturePack.installed(files).toPath())).order(ByteOrder.LITTLE_ENDIAN);
        require(head.getInt(8) == 8, "Wrong scale");
        require(check(good, files) > 38, "Synthetic pictures were damaged");
        byte[] before = Files.readAllBytes(HdTexturePack.installed(files).toPath());
        Map<String, byte[]> bad = new LinkedHashMap<>(entries);
        bad.put("Pack/textures/0001.png", new byte[]{9, 9, 9});
        File file = new File(root, "broken-picture.zip"); zip(file, bad); rejects(file, files, before);
        bad = new LinkedHashMap<>(entries); bad.remove("Pack/textures/manifest.json");
        file = new File(root, "no-manifest.zip"); zip(file, bad); rejects(file, files, before);
        bad = new LinkedHashMap<>(entries); bad.put("../escape", new byte[]{1});
        file = new File(root, "unsafe.zip"); zip(file, bad); rejects(file, files, before);
        bad = new LinkedHashMap<>(entries); bad.put("Other/textures/0000.png", png(64, 32, false, 1));
        file = new File(root, "twice.zip"); zip(file, bad); rejects(file, files, before);
        bad = new LinkedHashMap<>(); bad.put("data/file", new byte[]{1});
        file = new File(downloads, "unrelated.zip"); zip(file, bad); rejects(file, files, before);
        byte[] cut = Arrays.copyOf(Files.readAllBytes(good.toPath()), 700);
        file = new File(downloads, "copying.zip"); Files.write(file.toPath(), cut); rejects(file, files, before);
        Map<String, byte[]> smaller = new LinkedHashMap<>(entries);
        smaller.put("Pack/textures/0000.png", png(32, 16, false, 40)); smaller.put("Pack/textures/0007.png", png(16, 32, true, 90));
        zip(new File(downloads, "a.zip"), smaller);
        List<HdTexturePack.Candidate> found = HdTexturePack.find(downloads);
        require(found.size() == 2 && found.get(0).scale == 8 && found.get(0).file.equals(good) && found.get(1).scale == 4, "Downloads search differs");
        System.out.println("HD texture pack tests passed: encoding, scale, search order, damaged, unsafe, duplicate and unrelated ZIPs, old pack kept");
        for (int i = 1; i < args.length; ++i) {
            File real = new File(args[i]), out = new File(args[0], real.getName().replace(".zip", "")); out.mkdir();
            long start = System.nanoTime();
            int count = install(real, out);
            System.out.printf("%s: %d textures in %.1f s, %d MB%n", real.getName(), count, (System.nanoTime() - start) / 1e9, HdTexturePack.installed(out).length() >> 20);
            check(real, out);
        }
    }
}
