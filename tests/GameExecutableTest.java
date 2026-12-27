// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;
import java.io.*;
import java.nio.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;

/**
 * Usage: GameExecutableTest <owned GOG game ZIP> <empty work folder>
 * Simulates Steam's wrapper on the owned GOG executable: scrambled program code, a changed
 * entry point, rewritten imports and an appended section. It does not replace a check with
 * a real Steam copy.
 */
public final class GameExecutableTest {
    private static void require(boolean value, String message) {
        if (!value) throw new AssertionError(message);
    }
    private static byte[] steamLike(byte[] gog) {
        byte[] image = Arrays.copyOf(gog, gog.length + 4096);
        ByteBuffer b = ByteBuffer.wrap(image).order(ByteOrder.LITTLE_ENDIAN);
        int pe = b.getInt(0x3c), count = b.getShort(pe + 6), sections = pe + 24 + b.getShort(pe + 20);
        Random random = new Random(808910);
        int code = b.getInt(sections + 20), codeEnd = code + b.getInt(sections + 16);
        for (int i = code; i < codeEnd; ++i) image[i] ^= (byte) (1 + random.nextInt(255));
        int rdata = b.getInt(sections + 40 + 20), rdataSize = b.getInt(sections + 40 + 16);
        for (int i = 0; i < 0x290; ++i) image[rdata + i] ^= 0x5a;
        for (int i = 0x4608; i < rdataSize; ++i) image[rdata + i] ^= 0x5a;
        int added = sections + count * 40;
        System.arraycopy(".bind\0\0\0".getBytes(), 0, image, added, 8);
        b.putInt(added + 8, 4096); b.putInt(added + 12, 0xad0000);
        b.putInt(added + 16, 4096); b.putInt(added + 20, gog.length);
        b.putShort(pe + 6, (short) (count + 1));
        b.putInt(pe + 40, 0xad0000);
        return image;
    }
    private static String check(File folder, byte[] image) throws Exception {
        File exe = new File(folder, "check.exe");
        Files.write(exe.toPath(), image);
        try { GameExecutable.verify(exe); return null; }
        catch (IOException error) { return error.getMessage(); }
    }
    private static byte[] changed(byte[] image, int at) {
        byte[] copy = image.clone(); copy[at] ^= 1; return copy;
    }
    private static byte[] executable(String archive) throws Exception {
        try (ZipFile zip = new ZipFile(archive)) {
            for (ZipEntry entry : Collections.list(zip.entries())) {
                if (!entry.getName().toLowerCase(Locale.ROOT).endsWith("swep1rcr.exe")) continue;
                try (InputStream in = zip.getInputStream(entry)) {
                    ByteArrayOutputStream out = new ByteArrayOutputStream();
                    byte[] buffer = new byte[65536]; int n;
                    while ((n = in.read(buffer)) != -1) out.write(buffer, 0, n);
                    return out.toByteArray();
                }
            }
        }
        throw new AssertionError("ZIP has no SWEP1RCR.EXE");
    }
    public static void main(String[] args) throws Exception {
        File work = new File(args[1]);
        byte[] gog = executable(args[0]), steam = steamLike(gog);
        require(check(work, gog) == null, "GOG executable rejected");
        require(check(work, steam) == null, "Steam-style executable rejected");
        // First and last bytes of both fingerprinted ranges.
        for (byte[] base : new byte[][]{gog, steam})
            for (int at : new int[]{0xaae90, 0xaf207, 0xb0200, 0xd37ff}) {
                String error = check(work, changed(base, at));
                require(error != null && error.matches(".*GOG or Steam.*[0-9a-f]{8}-[0-9a-f]{8}.*"),
                        "Changed game table accepted at " + at);
            }
        for (int size : new int[]{0, 1, 2, 0x40, 0x120, 0x200, 0xb0200, 0xd37ff})
            require(check(work, Arrays.copyOf(steam, size)) != null, "Truncated executable accepted: " + size);
        Random random = new Random(1);
        for (int i = 0; i < 300; ++i) {
            byte[] header = steam.clone();
            for (int k = 0; k < 8; ++k) header[random.nextInt(0x300)] = (byte) random.nextInt(256);
            check(work, header); // Any outcome but an unchecked exception is acceptable.
        }

        File archive = new File(work, "steam.zip"), files = new File(work, "private");
        try (ZipOutputStream out = new ZipOutputStream(new FileOutputStream(archive))) {
            out.putNextEntry(new ZipEntry("Steam Racer/SWEP1RCR.EXE")); out.write(steam); out.closeEntry();
            for (String name : ZipImporter.REQUIRED) {
                out.putNextEntry(new ZipEntry("Steam Racer/" + name)); out.write(new byte[32]); out.closeEntry();
            }
        }
        require(files.mkdir(), "Work folder is not empty");
        File game;
        try (InputStream in = new FileInputStream(archive)) { game = ZipImporter.install(in, files, s -> {}); }
        require(Arrays.equals(Files.readAllBytes(new File(game, "swep1rcr.exe").toPath()), steam),
                "Import changed the executable");
        File interrupted = new File(files, "game-backup-" + UUID.randomUUID());
        require(game.renameTo(interrupted) && ZipImporter.recoverPreviousImport(files) && game.isDirectory(),
                "Interrupted Steam import was not recovered");
        require(game.renameTo(interrupted), "Could not repeat interruption");
        Files.write(new File(interrupted, "swep1rcr.exe").toPath(), gog);
        require(!ZipImporter.recoverPreviousImport(files), "Marker for a different executable accepted");
        System.out.println("PASS GOG and Steam-style executables, changed tables, truncation, " +
                "damaged headers, import and interrupted-import recovery");
    }
}
