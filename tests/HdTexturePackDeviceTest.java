package org.racerquest.app;
import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.lang.reflect.Method;

/** Runs the shipped importer and Android's own PNG decoder from adb shell, in a scratch folder. */
public class HdTexturePackDeviceTest {
    public static void main(String[] args) throws Exception {
        File downloads = new File(args[0]), files = new File(args[1]);
        long found = HdTexturePack.find(downloads).size();
        if (found == 0) throw new Exception("No pack found in " + downloads);
        Method decode = MainActivity.class.getDeclaredMethod("decodeTexture", byte[].class);
        decode.setAccessible(true);
        String[] last = {""};
        long start = System.nanoTime();
        int count;
        try (InputStream in = new FileInputStream(args[2])) {
            count = HdTexturePack.install(in, files, data -> {
                try { return (HdTexturePack.Picture) decode.invoke(null, (Object) data); }
                catch (ReflectiveOperationException e) { throw new RuntimeException(e); }
            }, value -> last[0] = value);
        }
        System.out.println("PASS found=" + found + " textures=" + count + " seconds=" + (System.nanoTime() - start) / 1000000 / 1000.0
            + " peakJavaMB=" + Runtime.getRuntime().totalMemory() / 1048576 + " lastStatus=" + last[0]);
    }
}