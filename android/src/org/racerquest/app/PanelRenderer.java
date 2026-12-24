// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;
import android.graphics.*;
import java.util.ArrayList;

/** Shared by the VR texture and offscreen layout checks. */
public final class PanelRenderer {
    private static final class Line {
        String text; boolean selected, title; int option;
        Line(String text, boolean selected, boolean title, int option) {
            this.text=text; this.selected=selected; this.title=title; this.option=option;
        }
    }
    private static ArrayList<Line> layout(String text) {
        Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
        paint.setTypeface(Typeface.create("sans-serif",Typeface.NORMAL));
        ArrayList<Line> lines=new ArrayList<>();
        boolean title=true;
        int option = -1;
        for(String original:text.split("\n",-1)) {
            boolean selected=original.startsWith(">");
            boolean actionable=selected || original.startsWith("  ");
            if(actionable) ++option;
            paint.setTextSize(title?38:27);
            String rest=original;
            do {
                int count=paint.breakText(rest,true,960,null);
                if(count<rest.length()) {
                    int space=rest.lastIndexOf(' ',count);
                    if(space>0)count=space;
                }
                count=Math.max(rest.isEmpty()?0:1,count);
                lines.add(new Line(rest.substring(0,count),selected,title,actionable?option:-1));
                rest=rest.substring(count).trim();
            } while(!rest.isEmpty());
            title=false;
        }
        return lines;
    }
    private static float spacing(ArrayList<Line> lines) {
        return Math.min(38,922f/Math.max(1,lines.size()-1));
    }
    private static boolean setup(String text) { return text.startsWith("WELCOME TO RACERQUEST"); }
    private static int optionCount(ArrayList<Line> lines) {
        int options=0;for(Line line:lines) options=Math.max(options,line.option+1);return options;
    }
    public static int[] hitRegions(String text) {
        ArrayList<Line> lines=layout(text);
        int options=optionCount(lines);
        int[] regions=new int[options*2];
        java.util.Arrays.fill(regions,-1);
        if(setup(text)) {
            for(int option=0;option<options;++option) {
                int y=650+option*70;regions[option*2]=y-30;regions[option*2+1]=y+30;
            }
            return regions;
        }
        float step=spacing(lines), y=58;
        for(Line line:lines) {
            if(line.option>=0) {
                int i=line.option*2;
                if(regions[i]<0) regions[i]=Math.round(y-step*.8f);
                regions[i+1]=Math.round(y+step*.2f);
            }
            y+=step;
        }
        return regions;
    }
    private static void centered(Canvas canvas,Paint paint,String text,float y,float size,int colour) {
        paint.setTextSize(size);float x=(1024-paint.measureText(text))*.5f;
        paint.setColor(Color.BLACK);canvas.drawText(text,x+2,y+2,paint);
        paint.setColor(colour);canvas.drawText(text,x,y,paint);
    }
    private static Bitmap renderSetup(String text) {
        ArrayList<Line> lines=layout(text),before=new ArrayList<>(),after=new ArrayList<>(),actions=new ArrayList<>();
        boolean foundAction=false;
        for(Line line:lines) {
            if(line.option>=0){foundAction=true;actions.add(line);}
            else if(!line.text.isEmpty()&&!line.title)(foundAction?after:before).add(line);
        }
        Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);paint.setTypeface(Typeface.create("sans-serif",Typeface.NORMAL));
        Bitmap bitmap=Bitmap.createBitmap(1024,1024,Bitmap.Config.ARGB_8888);Canvas canvas=new Canvas(bitmap);
        centered(canvas,paint,"WELCOME TO RACERQUEST",76,38,Color.rgb(255,204,87));
        float step=Math.min(34,440f/Math.max(1,before.size())),y=132;
        for(Line line:before){centered(canvas,paint,line.text,y,21,Color.rgb(225,232,242));y+=step;}
        for(Line line:actions)centered(canvas,paint,line.text,650+line.option*70,34,
                line.selected?Color.rgb(255,204,87):Color.rgb(225,232,242));
        y=858;for(Line line:after){centered(canvas,paint,line.text,y,18,Color.rgb(183,245,255));y+=28;}
        return bitmap;
    }
    public static Bitmap render(String text) {
        if(setup(text)) return renderSetup(text);
        ArrayList<Line> lines=layout(text);
        Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
        paint.setTypeface(Typeface.create("sans-serif",Typeface.NORMAL));
        Bitmap bitmap=Bitmap.createBitmap(1024,1024,Bitmap.Config.ARGB_8888);
        Canvas canvas=new Canvas(bitmap);canvas.drawColor(Color.rgb(12,19,29));
        paint.setColor(Color.rgb(255,192,72));canvas.drawRect(0,0,1024,8,paint);
        float spacing=spacing(lines),y=58;
        for(Line line:lines) {
            paint.setTextSize((line.title?38:27)*spacing/38);
            paint.setColor(line.selected?Color.rgb(255,204,87):Color.rgb(225,232,242));
            canvas.drawText(line.text,32,y,paint);y+=spacing;
        }
        return bitmap;
    }
}
