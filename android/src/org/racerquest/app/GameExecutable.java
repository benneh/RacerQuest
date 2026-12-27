// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;

import java.io.*;
import java.nio.file.Files;
import java.security.*;
import java.util.Locale;

/**
 * Identifies the 1.1 US SWEP1RCR.EXE sold on GOG and Steam.
 * Steam's copy protection encrypts the program code and appends its own section,
 * so whole-file hashes differ. RacerQuest reads only data tables from this file;
 * those tables must match the verified GOG release. The file is never executed or decrypted.
 */
final class GameExecutable {
    static final String GOG_MD5 = "e1fcf50c8de2dbef70e6ad8e09371322";
    private static final long SIZE_LIMIT = 32L * 1024 * 1024;
    private static final int IMAGE_BASE = 0x400000;
    // Constants between the import address table and import directory. Loaders may rewrite both.
    private static final int CONSTANTS = 0x4ac290, CONSTANTS_END = 0x4b0608;
    private static final String CONSTANTS_SHA256 = "f274980514ba6d90de4e0a50a2180811cea2a070de5f7eeeb886558590f42944";
    // The complete initialized data section: tables, text and fonts.
    private static final int TABLES = 0x4b2000, TABLES_END = 0x4d5600;
    private static final String TABLES_SHA256 = "3d194a6bab608f900f56f79e412f9ca34e215f2c27f984d0a5fd5a09ea41975d";

    private GameExecutable() {}

    /** Throws a user-readable error unless the data tables match the supported release. */
    static void verify(File exe) throws IOException {
        if (exe.length() > SIZE_LIMIT) throw unsupported("size");
        byte[] image = Files.readAllBytes(exe.toPath());
        if (GOG_MD5.equals(digest("MD5", image, 0, image.length))) return;
        String constants = region(image, CONSTANTS, CONSTANTS_END);
        String tables = region(image, TABLES, TABLES_END);
        if (constants == null || tables == null) throw unsupported("layout");
        if (!CONSTANTS_SHA256.equals(constants) || !TABLES_SHA256.equals(tables))
            // Short fingerprints let a player report a version without sharing the file.
            throw unsupported(constants.substring(0, 8) + "-" + tables.substring(0, 8));
    }
    private static IOException unsupported(String code) {
        return new IOException("SWEP1RCR.EXE is not the supported GOG or Steam version (" + code + ")");
    }
    /** SHA-256 of an address range held wholly in one section, or null if the layout differs. */
    private static String region(byte[] image, int from, int to) throws IOException {
        if (u16(image, 0) != 0x5a4d) return null;
        long pe = u32(image, 0x3c);
        if (u32(image, pe) != 0x4550 || u16(image, pe + 4) != 0x14c || u16(image, pe + 24) != 0x10b ||
            u32(image, pe + 52) != IMAGE_BASE) return null;
        long count = u16(image, pe + 6), sections = pe + 24 + u16(image, pe + 20);
        if (count > 96) return null;
        long start = from - IMAGE_BASE, size = to - from;
        for (long i = 0; i < count; ++i) {
            long section = sections + i * 40, address = u32(image, section + 12);
            long length = u32(image, section + 16), raw = u32(image, section + 20);
            if (address < 0 || length < 0 || raw < 0) return null;
            if (start < address || start + size > address + length) continue;
            long offset = raw + start - address;
            if (offset + size > image.length) return null;
            return digest("SHA-256", image, (int) offset, (int) size);
        }
        return null;
    }
    private static long u16(byte[] image, long at) {
        if (at < 0 || at + 2 > image.length) return -1;
        return (image[(int) at] & 255) | (image[(int) at + 1] & 255) << 8;
    }
    private static long u32(byte[] image, long at) {
        if (at < 0 || at + 4 > image.length) return -1;
        return u16(image, at) | u16(image, at + 2) << 16;
    }
    static String digest(String algorithm, byte[] data, int offset, int size) throws IOException {
        try {
            MessageDigest digest = MessageDigest.getInstance(algorithm);
            digest.update(data, offset, size);
            return hex(digest.digest());
        } catch (NoSuchAlgorithmException unavailable) {
            throw new IOException("Cannot verify SWEP1RCR.EXE", unavailable);
        }
    }
    static String hex(byte[] bytes) {
        StringBuilder hex = new StringBuilder();
        for (byte b : bytes) hex.append(String.format(Locale.ROOT, "%02x", b & 255));
        return hex.toString();
    }
}
