// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;

import java.io.*;
import java.util.*;

/** One process-wide worker shared by activity instances and both import paths. */
public final class GameImportManager {
    public interface Source { InputStream open() throws Exception; }
    private interface Work { void run() throws Exception; }
    private final File files;
    private volatile String status = "Select Set up game, or Choose game ZIP manually.";
    // Empty until a complete import exists. The VR menu shows first-run setup
    // only while this is empty; any other value means a game is being loaded.
    private volatile String revision = "";
    private volatile boolean busy;
    // The game stays playable while textures are prepared, so this is separate from busy.
    private volatile boolean preparingTextures;
    private volatile String texturePack = "";
    private boolean texturePackMissing;

    public GameImportManager(File files) {
        this.files = files;
        try {
            if (ZipImporter.recoverPreviousImport(files))
                status = "Previous game import restored. Loading...";
        } catch (IOException error) { status = error.getMessage(); }
        if (installed()) revision = "initial";
        publishTexturePack();
    }
    /** "stamp|path" of the prepared texture pack, or empty. */
    public String texturePack() { return texturePack; }
    public boolean available() { return !busy && !preparingTextures; }
    /** Reported once, so the menu can offer the download page. */
    public synchronized boolean takeTexturePackMissing() {
        boolean missing = texturePackMissing;
        texturePackMissing = false;
        return missing;
    }
    public synchronized void texturePackMissing(String reason) {
        if (busy) return;
        status = reason;
        texturePackMissing = true;
    }
    private void publishTexturePack() {
        File pack = HdTexturePack.installed(files);
        texturePack = pack.isFile() ? pack.lastModified() + "-" + pack.length() + "|" + pack.getAbsolutePath() : "";
    }
    private synchronized boolean startTextures(Work work) {
        if (!available()) return false;
        preparingTextures = true;
        Thread worker = new Thread(() -> {
            try { work.run(); }
            catch (Exception error) {
                status = "HD textures were not added: " +
                    (error.getMessage() == null ? "could not read ZIP" : error.getMessage());
            } finally { preparingTextures = false; }
        }, "TexturePackImport");
        worker.setDaemon(true);
        worker.start();
        return true;
    }
    private void installTextures(Source source, HdTexturePack.Decoder decoder) throws Exception {
        // An 8x pack needs about 400 MB once prepared.
        if (files.getUsableSpace() < 600L * 1024 * 1024)
            throw new IOException("Free at least 600 MB on the headset first");
        try (InputStream input = source.open()) {
            if (input == null) throw new IOException("Could not open the selected ZIP");
            int count = HdTexturePack.install(input, files, decoder, value -> status = value);
            publishTexturePack();
            status = count + " HD textures added.";
        }
    }
    public boolean addTexturePack(Source source, HdTexturePack.Decoder decoder) {
        return startTextures(() -> { status = "Opening the texture pack..."; installTextures(source, decoder); });
    }
    public boolean addTexturePack(File downloads, HdTexturePack.Decoder decoder) {
        return startTextures(() -> {
            status = "Looking for a texture pack in Downloads...";
            List<HdTexturePack.Candidate> found = HdTexturePack.find(downloads);
            if (found.isEmpty()) {
                texturePackMissing("There is no HD texture pack in Downloads yet.");
                return;
            }
            File pack = found.get(0).file;
            status = "Found a " + found.get(0).scale + "x texture pack. Preparing...";
            installTextures(() -> new FileInputStream(pack), decoder);
        });
    }
    public String status() { return status; }
    public String revision() { return busy ? "" : revision; }
    public boolean busy() { return busy; }
    public boolean installed() { return new File(files, "game/import.complete").isFile(); }
    public String gamePath() {
        return installed() ? new File(files, "game/data/lev01").getAbsolutePath() : "";
    }
    public void message(String value) { if (!busy) status = value; }

    private synchronized boolean start(Work work) {
        if (!available()) return false;
        busy = true;
        Thread worker = new Thread(() -> {
            try { work.run(); }
            catch (Exception error) {
                status = "Import failed: " + (error.getMessage() == null ? "could not read ZIP" : error.getMessage());
            } finally { busy = false; }
        }, "GameImport");
        worker.setDaemon(true);
        worker.start();
        return true;
    }
    private void install(Source source) throws Exception {
        try (InputStream input = source.open()) {
            if (input == null) throw new IOException("Could not open the selected ZIP");
            ZipImporter.install(input, files, value -> status = value);
            revision = UUID.randomUUID().toString();
        }
    }
    public boolean importSelected(Source source) {
        return start(() -> { status = "Opening selected game ZIP..."; install(source); });
    }
    public boolean scanDownloads(File downloads) {
        return start(() -> {
            // Automatic discovery never replaces an existing private installation.
            if (installed()) { status = "Game already imported."; return; }
            status = "Looking for the game ZIP in Downloads...";
            ZipImporter.cleanAbandonedStaging(files);
            List<GameZipFinder.Candidate> candidates = GameZipFinder.find(downloads);
            if (candidates.isEmpty()) {
                status = "No complete game ZIP found. Finish copying, then retry.";
                return;
            }
            if (candidates.size() != 1) {
                status = "Several game ZIPs found. Select Choose game ZIP manually.";
                return;
            }
            GameZipFinder.Candidate candidate = candidates.get(0);
            if (files.getUsableSpace() < candidate.expandedBytes + 64L * 1024 * 1024)
                throw new IOException("Not enough free space to extract the game");
            if (!candidate.unchanged()) throw new IOException("ZIP is still being copied. Try again shortly");
            status = "Found game ZIP. Importing...";
            install(() -> new FileInputStream(candidate.file));
        });
    }
}
