// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;
import java.io.*;
import java.nio.file.*;
import java.nio.file.attribute.BasicFileAttributes;
import java.security.*;
import java.util.*;
import java.util.zip.*;

/** Streaming import with bounded expansion and atomic publication. Never executes PC code. */
public final class ZipImporter {
    public interface Progress { void update(String status); }
    private static final long TOTAL_LIMIT=3L*1024*1024*1024, FILE_LIMIT=256L*1024*1024;
    private static final String GOG_MD5="e1fcf50c8de2dbef70e6ad8e09371322";
    static final String[] REQUIRED={"data/lev01/out_modelblock.bin","data/lev01/out_textureblock.bin","data/lev01/out_splineblock.bin","data/lev01/out_spriteblock.bin","data/sounds.map"};
    static String safeName(String value) throws IOException {
        String name=value.replace('\\','/').toLowerCase(Locale.ROOT);
        if(name.startsWith("/")||name.contains(":")||name.indexOf('\0')>=0)throw new IOException("Unsafe ZIP path");
        for(String p:name.split("/",-1))if(p.equals("..")||p.equals("."))throw new IOException("Unsafe ZIP path");
        return name;
    }
    /** Recover either publication gap after process termination; never replace a current import. */
    static synchronized boolean recoverPreviousImport(File files) throws IOException {
        // Android can expose private storage through a parent-directory alias.
        // Resolve the trusted root once; reject links introduced below that root.
        files = files.getCanonicalFile();
        File destination = new File(files, "game");
        if (destination.exists()) return false;
        File[] children = files.listFiles();
        if (children == null) return false;
        File previous = recoveryCandidate(children, true);
        // Prefer the old committed installation after an interrupted replacement.
        // On a first install there is no backup: publish the validated staging tree.
        if (previous == null) previous = recoveryCandidate(children, false);
        if (previous == null) return false;
        if (!previous.renameTo(destination)) throw new IOException("Could not restore previous game import");
        return true;
    }
    private static File recoveryCandidate(File[] children, boolean backups) throws IOException {
        File previous = null;
        for (File child : children) {
            if (!temporaryName(child.getName(), backups)) continue;
            if (!child.isDirectory() || !child.getCanonicalFile().equals(child.getAbsoluteFile())) continue;
            if (!verifiedRecoveryMarker(child)) continue;
            boolean complete = true;
            for (String required : REQUIRED) {
                File data = new File(child, required);
                complete &= data.isFile() && data.length() >= 16 &&
                            data.getCanonicalFile().equals(data.getAbsoluteFile());
            }
            if (!complete) continue;
            if (previous != null) throw new IOException(backups ?
                "Several previous imports found. Choose your ZIP to reinstall." :
                "Several completed imports found. Choose your ZIP to reinstall.");
            previous = child;
        }
        return previous;
    }
    private static boolean verifiedRecoveryMarker(File root) throws IOException {
        File marker = new File(root, "import.complete"), exe = new File(root, "swep1rcr.exe");
        byte[] expected = ("RacerQuest import v2\n" + GOG_MD5 + "\n").getBytes("UTF-8");
        if (!marker.isFile() || marker.length() != expected.length || !exe.isFile() ||
            exe.length() > FILE_LIMIT ||
            !marker.getCanonicalFile().equals(marker.getAbsoluteFile()) ||
            !exe.getCanonicalFile().equals(exe.getAbsoluteFile())) return false;
        if (!Arrays.equals(Files.readAllBytes(marker.toPath()), expected)) return false;
        try {
            MessageDigest digest = MessageDigest.getInstance("MD5");
            try (InputStream input = new BufferedInputStream(new FileInputStream(exe))) {
                byte[] buffer = new byte[64 * 1024];
                int n;
                while ((n = input.read(buffer)) != -1) digest.update(buffer, 0, n);
            }
            StringBuilder hex = new StringBuilder();
            for (byte b : digest.digest()) hex.append(String.format(Locale.ROOT, "%02x", b & 255));
            return GOG_MD5.equals(hex.toString());
        } catch (NoSuchAlgorithmException unavailable) {
            throw new IOException("Cannot verify previous game import", unavailable);
        }
    }
    private static boolean temporaryName(String name, boolean backups) {
        return name.matches((backups ? "game-backup-" : "import-") +
            "[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}");
    }
    /** Called by the exclusive import worker, before reserving space or creating staging. */
    static synchronized void cleanAbandonedStaging(File files) throws IOException {
        cleanTemporaryTrees(files, false, false);
    }
    private static void cleanTemporaryTrees(File files, boolean backups, boolean committed) throws IOException {
        File[] children=files.listFiles();
        if(children==null)return;
        for(File child:children)
            if(temporaryName(child.getName(),backups) &&
               (backups || committed || !new File(child,"import.complete").exists()) &&
               Files.isDirectory(child.toPath(),LinkOption.NOFOLLOW_LINKS)) deleteTemporaryTree(files,child);
    }
    public static synchronized File install(InputStream input,File files,Progress progress) throws Exception {
        cleanAbandonedStaging(files);
        File staging=new File(files,"import-"+UUID.randomUUID());
        if(!staging.mkdir())throw new IOException("Cannot create import folder");
        boolean published=false;
        try {
            Set<String> names=new HashSet<>(),written=new HashSet<>();String gamePrefix=null,exePrefix=null,exeHash=null;
            long total=0,nextProgress=4L*1024*1024;int entries=0;byte[] buf=new byte[128*1024];
            try(ZipInputStream zip=new ZipInputStream(new BufferedInputStream(input))) {
                ZipEntry e;
                while((e=zip.getNextEntry())!=null) {
                    if(++entries>20000)throw new IOException("Too many ZIP entries");
                    String name=safeName(e.getName());if(!names.add(name))throw new IOException("Duplicate ZIP entry: "+name);
                    boolean directory=e.isDirectory();
                    int at=name.startsWith("data/")?0:name.indexOf("/data/");if(at>0)at++;
                    String relative=null;
                    // GOG includes empty __support/.../save/data directories.
                    // Directory records carry no game content and must not pick
                    // an installation root before the real data files arrive.
                    if(at>=0&&!directory){String prefix=name.substring(0,at);if(gamePrefix!=null&&!gamePrefix.equals(prefix))throw new IOException("ZIP contains multiple game folders");gamePrefix=prefix;relative=name.substring(at);}
                    boolean exe=name.equals("swep1rcr.exe")||name.endsWith("/swep1rcr.exe");
                    if(exe){if(exeHash!=null)throw new IOException("Multiple game executables");exePrefix=name.substring(0,name.length()-12);relative="swep1rcr.exe";}
                    MessageDigest digest=exe?MessageDigest.getInstance("MD5"):null;
                    OutputStream output=null;long size=0;
                    if(relative!=null&&!directory){if(!written.add(relative))throw new IOException("Duplicate game file");File dest=new File(staging,relative);String root=staging.getCanonicalPath()+File.separator;if(!dest.getCanonicalPath().startsWith(root))throw new IOException("Unsafe destination");if(!dest.getParentFile().isDirectory()&&!dest.getParentFile().mkdirs())throw new IOException("Cannot create game folder");output=new BufferedOutputStream(new FileOutputStream(dest));}
                    try {
                        int n;while((n=zip.read(buf))!=-1){size+=n;total+=n;if(size>FILE_LIMIT||total>TOTAL_LIMIT)throw new IOException("ZIP exceeds supported size");if(output!=null)output.write(buf,0,n);if(digest!=null)digest.update(buf,0,n);if(total>=nextProgress){progress.update("Importing game: "+(total/1048576)+" MB");nextProgress=total+4L*1024*1024;}}
                    }finally{if(output!=null)output.close();}
                    if(digest!=null){StringBuilder hex=new StringBuilder();for(byte b:digest.digest())hex.append(String.format(Locale.ROOT,"%02x",b&255));exeHash=hex.toString();}
                    zip.closeEntry();if(entries%20==0)progress.update("Importing game: "+(total/1048576)+" MB");
                }
            }
            if(!GOG_MD5.equals(exeHash))throw new IOException("This build needs the supported GOG SWEP1RCR.EXE in the ZIP");
            if(gamePrefix==null||!gamePrefix.equals(exePrefix))throw new IOException("Game executable and data must share one folder");
            for(String path:REQUIRED)if(!new File(staging,path).isFile()||new File(staging,path).length()<16)throw new IOException("Missing game file: "+path);
            // Retain the verified executable as read-only source data for pod parameters.
            // Native ARM64 routines consume its tables; no PC machine code runs in the APK.
            try(FileOutputStream marker=new FileOutputStream(new File(staging,"import.complete"))){marker.write(("RacerQuest import v2\n"+exeHash+"\n").getBytes("UTF-8"));}
            // Keep the old installation until the replacement is fully validated.
            File destination=new File(files,"game"),backup=new File(files,"game-backup-"+UUID.randomUUID());
            boolean old=destination.exists();if(old&&!destination.renameTo(backup))throw new IOException("Cannot preserve previous import");
            if(!staging.renameTo(destination)){if(old&&!backup.renameTo(destination))throw new IOException("Import publication failed; previous import retained at "+backup);throw new IOException("Cannot publish imported game");}
            published=true;
            // Publication has committed. A cleanup failure must not hide the new
            // revision from the renderer or report that the import itself failed.
            // Only after a verified replacement commits can older recovery copies be discarded.
            try{cleanTemporaryTrees(files,true,true);cleanTemporaryTrees(files,false,true);}
            catch(IOException cleanupFailure){ /* Keep remaining private recovery copies. */ }
            progress.update("Game imported. Loading original track...");return destination;
        }finally{if(!published)deleteTemporaryTree(files,staging);}
    }
    private static void deleteTemporaryTree(File files,File root)throws IOException {
        File base=files.getCanonicalFile(),target=root.getCanonicalFile();
        if(!base.equals(target.getParentFile()) ||
           !(temporaryName(root.getName(),false)||temporaryName(root.getName(),true)))
            throw new IOException("Temporary import folder is outside private storage");
        if(!Files.exists(root.toPath(),LinkOption.NOFOLLOW_LINKS))return;
        // walkFileTree does not follow symbolic links: nested links are removed as entries only.
        Files.walkFileTree(root.toPath(),new SimpleFileVisitor<Path>() {
            @Override public FileVisitResult visitFile(Path path,BasicFileAttributes attributes)throws IOException {
                Files.delete(path);return FileVisitResult.CONTINUE;
            }
            @Override public FileVisitResult postVisitDirectory(Path path,IOException error)throws IOException {
                if(error!=null)throw error;
                Files.delete(path);return FileVisitResult.CONTINUE;
            }
        });
    }
}
