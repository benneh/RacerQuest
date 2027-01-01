// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;

import android.content.Intent;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.Settings;

/** Shared system-screen requests for production and on-device installation checks. */
public final class GameFileIntents {
    private GameFileIntents() {}
    public static Intent appAccess(String packageName) {
        return new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                          Uri.parse("package:" + packageName));
    }
    public static Intent allAccess() {
        return new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION);
    }
    /** The 8x community pack. Its files are never part of this app. */
    public static Intent texturePackPage() {
        return new Intent(Intent.ACTION_VIEW, Uri.parse("https://www.moddb.com/mods/star-wars-ep1racer-hd-redraw"
                + "/addons/swe1r-hd-redraw-13-gog-8x-textures")).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
    }
    public static Intent chooseZip() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_MIME_TYPES,
                new String[]{"application/zip", "application/x-zip-compressed", "application/octet-stream"});
        intent.putExtra(DocumentsContract.EXTRA_INITIAL_URI,
                Uri.parse("content://com.android.externalstorage.documents/document/primary%3ADownload"));
        return intent;
    }
}
