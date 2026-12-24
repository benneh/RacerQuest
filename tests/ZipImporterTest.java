package org.racerquest.app;
import java.io.*;
import java.nio.file.*;
import java.util.zip.*;
public class ZipImporterTest {
    private static void rejectsMultipleDataRoots(File dir) throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        try (ZipOutputStream zip = new ZipOutputStream(out)) {
            for (String name : new String[]{"first/data/file", "second/data/file"}) {
                zip.putNextEntry(new ZipEntry(name)); zip.write(1); zip.closeEntry();
            }
        }
        try { ZipImporter.install(new ByteArrayInputStream(out.toByteArray()), dir, s -> {}); }
        catch (IOException error) {
            if (error.getMessage().contains("multiple game folders")) return;
            throw error;
        }
        throw new AssertionError("Multiple nonempty data roots accepted");
    }
    private static void rejectsDirectoryBomb(File dir) throws Exception {
        ByteArrayOutputStream out=new ByteArrayOutputStream();
        try(ZipOutputStream z=new ZipOutputStream(out)){
            z.putNextEntry(new ZipEntry("payload/"));
            byte[] zero=new byte[1024*1024];
            for(int i=0;i<257;i++)z.write(zero);
            z.closeEntry();
        }
        try{ZipImporter.install(new ByteArrayInputStream(out.toByteArray()),dir,s->{});}
        catch(IOException e){if(e.getMessage().contains("exceeds supported size"))return;throw e;}
        throw new AssertionError("Oversized directory payload accepted");
    }
    private static byte[] archive(String name) throws Exception {
        ByteArrayOutputStream out=new ByteArrayOutputStream();
        try(ZipOutputStream z=new ZipOutputStream(out)){z.putNextEntry(new ZipEntry(name));z.write(new byte[]{1,2,3});z.closeEntry();}return out.toByteArray();
    }
    private static void rejects(byte[] data,File dir) throws Exception {
        boolean rejected=false;try{ZipImporter.install(new ByteArrayInputStream(data),dir,s->{});}catch(Exception e){rejected=true;}
        if(!rejected)throw new AssertionError("Malformed ZIP accepted");
    }
    public static void main(String[] args) throws Exception {
        File root=Files.createTempDirectory(Paths.get(args[1]),"zip-test-").toFile();
        rejects(archive("../escape"),root);rejects(archive("C:/escape"),root);rejects(archive("game/data/../../escape"),root);rejects(archive("data/lev01/out_modelblock.bin"),root);rejects(new byte[]{1,2,3},root);
        rejectsDirectoryBomb(root);
        rejectsMultipleDataRoots(root);
        File game;try(InputStream input=new FileInputStream(args[0])){game=ZipImporter.install(input,root,s->{});}
        if(!new File(game,"import.complete").isFile())throw new AssertionError("No import marker");
        byte[] exe=Files.readAllBytes(new File(game,"swep1rcr.exe").toPath());
        StringBuilder hash=new StringBuilder();for(byte b:java.security.MessageDigest.getInstance("MD5").digest(exe))hash.append(String.format("%02x",b&255));
        if(!hash.toString().equals("e1fcf50c8de2dbef70e6ad8e09371322"))throw new AssertionError("Imported pod parameter source differs from original");
        long modelSize=new File(game,"data/lev01/out_modelblock.bin").length();
        rejects(archive("data/lev01/out_modelblock.bin"),root);
        if(!new File(game,"import.complete").exists()||new File(game,"data/lev01/out_modelblock.bin").length()!=modelSize)throw new AssertionError("Failed import damaged existing installation");
        System.out.println("ZIP import tests passed: traversal, drive paths, missing data, bad ZIP, directory payload limit, multiple nonempty roots, real GOG import, retained parameter source, existing-data preservation");
        System.out.println("Validated game directory: "+game);
    }
}
