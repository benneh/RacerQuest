// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.Typeface;
import java.nio.ByteBuffer;

final class ControllerLettering {
    // One square per moving part. Keep the surrounding area clear so the
    // texture can be filtered across curved surfaces without bleeding.
    static byte[] render(String text, int tile) {
        String[] controls = text.split("\t", -1);
        Bitmap mask = Bitmap.createBitmap(tile, tile * controls.length, Bitmap.Config.ALPHA_8);
        Canvas canvas = new Canvas(mask);
        Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
        paint.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
        paint.setHinting(Paint.HINTING_OFF);
        paint.setTextSize(96);
        Rect bounds = new Rect();
        for (int i = 0; i < controls.length; ++i) {
            if (controls[i].isEmpty()) continue;
            String[] lines = controls[i].split("\n");
            float center = (i + .5f) * tile;
            // In ControllerButton order, the two face buttons taper at
            // the corners and the grip has a narrow, slanted top edge.
            boolean face = i == 1 || i == 2;
            float width = tile * (face && lines.length > 1 ? .45f : .49f);
            float lineHeight = tile * (lines.length > 1 ? .135f : i == 4 ? .19f : face ? .23f : .27f);
            for (int row = 0; row < lines.length; ++row) {
                String line = lines[row];
                paint.getTextBounds(line, 0, line.length(), bounds);
                if (bounds.isEmpty()) continue;
                float sx = Math.min(width / bounds.width(), lineHeight / bounds.height());
                float sy = Math.min(sx * 1.34f, lineHeight / bounds.height());
                float y = center + (row - (lines.length - 1) * .5f) * tile * .166f;
                canvas.save();
                canvas.translate(tile * .5f, y);
                canvas.scale(sx, sy);
                canvas.drawText(line, -bounds.exactCenterX(), -bounds.exactCenterY(), paint);
                canvas.restore();
            }
        }
        byte[] alpha = new byte[tile * mask.getHeight()];
        mask.copyPixelsToBuffer(ByteBuffer.wrap(alpha));
        mask.recycle();
        return alpha;
    }
}
