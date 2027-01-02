// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;
import android.app.NativeActivity;
import android.content.Intent;
import android.graphics.*;
import android.net.Uri;
import android.os.Bundle;
import android.os.Build;
import android.os.Environment;
import android.util.Log;
import java.io.*;

public final class MainActivity extends NativeActivity {
    private static GameImportManager manager;
    private boolean requestingAccess;
    private final NameKeyboard nameKeyboard = new NameKeyboard(this);
    public void openNameKeyboard(int request, String text, int limit) { nameKeyboard.open(request, text, limit); }
    public void closeNameKeyboard() { nameKeyboard.close(); }
    public String getNameKeyboard() { return nameKeyboard.state(); }
    private android.net.wifi.WifiManager.MulticastLock lanLock;
    /** Lets broadcasts from other machines reach the app while the multiplayer menu is in use. */
    public void listenOnLan(boolean on) {
        try {
            if (lanLock == null) {
                lanLock = ((android.net.wifi.WifiManager) getApplicationContext().getSystemService(WIFI_SERVICE)).createMulticastLock("RacerQuest");
                lanLock.setReferenceCounted(false);
            }
            if (on) lanLock.acquire(); else if (lanLock.isHeld()) lanLock.release();
        } catch (RuntimeException error) { android.util.Log.e("RacerQuest", "LAN_LOCK", error); }
    }
    private void exportLegacyTakes() {
        File dir = getExternalFilesDir(null);
        if (dir == null) return;
        File[] clips = dir.listFiles((d, name) -> name.matches("Race-[0-9]+[.]mp4"));
        if (clips == null) return;
        for (File clip : clips) {
            File usb = new File(dir, clip.getName() + ".usb");
            File temp = new File(dir, usb.getName() + ".part");
            if (usb.exists() || clip.length() == 0) continue;
            try {
                if ((android.system.Os.stat(clip.getPath()).st_mode & 0040) != 0) continue;
                if (dir.getUsableSpace() < clip.length() + 100000000L)
                    throw new IOException("Insufficient free space");
                try (InputStream in = new FileInputStream(clip);
                     OutputStream out = new FileOutputStream(temp)) {
                    byte[] buffer = new byte[262144];
                    int count;
                    while ((count = in.read(buffer)) != -1) out.write(buffer, 0, count);
                }
                if (temp.length() != clip.length() || !temp.renameTo(usb))
                    throw new IOException("Incomplete export");
                Log.i("RacerQuest", "USB export complete " + usb.getName());
            } catch (Exception e) {
                Log.e("RacerQuest", "USB export failed", e);
            }
        }
    }
    private GameImportManager imports() {
        synchronized (MainActivity.class) {
            if (manager == null) manager = new GameImportManager(getFilesDir());
            return manager;
        }
    }
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(128);
        // Explicit USB recovery for private v0.96.47 takes. Keep originals untouched.
        if ((getApplicationInfo().flags & android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) != 0
                && getIntent().getBooleanExtra("exportLegacyTakes", false))
            new Thread(this::exportLegacyTakes, "ExportTakes").start();
        requestingAccess = state != null && state.getBoolean("requestingGameFileAccess", false);
    }
    @Override protected void onSaveInstanceState(Bundle state) {
        state.putBoolean("requestingGameFileAccess", requestingAccess);
        super.onSaveInstanceState(state);
    }
    @Override public void onResume() {
        super.onResume();
        GameImportManager work = imports();
        if (!work.installed() && !work.busy() && canFindDownloads()) scanDownloads();
        else if (requestingAccess && !canFindDownloads())
            work.message("File access was not allowed. Select Set up game to try again, or Choose game ZIP manually.");
        requestingAccess = false;
    }
    private boolean canFindDownloads() {
        return Build.VERSION.SDK_INT >= 30 && Environment.isExternalStorageManager();
    }
    private void scanDownloads() {
        imports().scanDownloads(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS));
    }
    public String getImportStatus(){return imports().status();}
    public String getGameRevision(){return imports().revision();}
    public String getGamePath(){return imports().gamePath();}
    public String getTexturePack(){return imports().texturePack();}
    public String takeTexturePackMissing(){return imports().takeTexturePackMissing()?"1":"";}
    /** Uses the most detailed pack in Downloads. Without one, the menu offers the download page. */
    public void addTexturePack() { runOnUiThread(() -> {
        if (!imports().available()) return;
        if (!canFindDownloads()) {
            imports().texturePackMissing("RacerQuest cannot look in Downloads. Choose the ZIP yourself.");
            return;
        }
        imports().addTexturePack(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS),
            MainActivity::decodeTexture);
    }); }
    public void openTexturePackPage() { runOnUiThread(() -> {
        try { startActivity(GameFileIntents.texturePackPage()); }
        catch (Exception e) { imports().message("Could not open the browser. Search moddb.com for SWE1R HD Redraw."); }
    }); }
    public void chooseTexturePack() { runOnUiThread(() -> {
        if (!imports().available()) return;
        try { startActivityForResult(GameFileIntents.chooseZip(), 102); }
        catch (Exception e) { imports().message("Could not open file picker: " + e.getMessage()); }
    }); }
    private static HdTexturePack.Picture decodeTexture(byte[] file) {
        BitmapFactory.Options options = new BitmapFactory.Options();
        options.inPreferredConfig = Bitmap.Config.ARGB_8888;
        options.inPremultiplied = false; // Transparent texels keep their colour, as in the original.
        options.inScaled = false;
        options.inJustDecodeBounds = true;
        BitmapFactory.decodeByteArray(file, 0, file.length, options);
        if (options.outWidth <= 0 || options.outHeight <= 0 || options.outWidth > 2048 || options.outHeight > 2048) return null;
        options.inJustDecodeBounds = false;
        Bitmap bitmap = BitmapFactory.decodeByteArray(file, 0, file.length, options);
        if (bitmap == null) return null;
        int width = bitmap.getWidth(), height = bitmap.getHeight();
        int[] argb = new int[width * height];
        bitmap.getPixels(argb, 0, width, 0, 0, width, height);
        bitmap.recycle();
        return new HdTexturePack.Picture(width, height, argb);
    }
    public void findZip() { runOnUiThread(() -> {
        if (imports().busy()) return;
        if (canFindDownloads()) { scanDownloads(); return; }
        if (Build.VERSION.SDK_INT < 30) { chooseZip(); return; }
        imports().message("Enable file access, then return to import from Downloads.");
        requestingAccess = true;
        try {
            startActivityForResult(GameFileIntents.appAccess(getPackageName()), 101);
        } catch (Exception unavailable) {
            try { startActivityForResult(GameFileIntents.allAccess(), 101); }
            catch (Exception noSettings) {
                requestingAccess = false;
                chooseZip();
            }
        }
    }); }
    public void chooseZip(){runOnUiThread(()->{
        if(imports().busy())return;
        Intent intent=GameFileIntents.chooseZip();
        try{startActivityForResult(intent,100);}catch(Exception e){imports().message("Could not open file picker: "+e.getMessage());Log.e("RacerQuest",imports().status(),e);}
    });}
    @Override protected void onActivityResult(int request,int result,Intent data){super.onActivityResult(request,result,data);
        if(request==102&&result==RESULT_OK&&data!=null&&data.getData()!=null){
            final Uri pack=data.getData();final android.content.ContentResolver resolver=getApplicationContext().getContentResolver();
            imports().addTexturePack(()->resolver.openInputStream(pack),MainActivity::decodeTexture);
        }
        if(request==100&&result==RESULT_OK&&data!=null&&data.getData()!=null){Uri uri=data.getData();importZip(uri);}}
    private void importZip(Uri uri) {
        final android.content.ContentResolver resolver = getApplicationContext().getContentResolver();
        imports().importSelected(() -> resolver.openInputStream(uri));
    }
    public int[] drawPanel(String text){
        Bitmap bitmap=PanelRenderer.render(text);
        int[] pixels=new int[1024*1024];bitmap.getPixels(pixels,0,1024,0,0,1024,1024);bitmap.recycle();return pixels;
    }
    public int[] panelHitRegions(String text) { return PanelRenderer.hitRegions(text); }
    public byte[] drawControllerLabels(String text, int tile) {
        return ControllerLettering.render(text, tile);
    }
}
