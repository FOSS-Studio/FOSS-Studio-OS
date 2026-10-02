#!/bin/bash
# ═══════════════════════════════════════════════════════════
#  gerar_framework.sh — OS Mobile ARM64
#  Gera todos os .java do framework UI
#  Uso: bash gerar_framework.sh [destino]
# ═══════════════════════════════════════════════════════════

DEST="${1:-$HOME/os/system/framework/src}"
mkdir -p "$DEST"
echo "📁 Destino: $DEST"
rm -f "$DEST"/*.java
echo "🗑  Fontes antigas removidas"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Paint.java" << 'JAVA'
package framework;
public class Paint {
    private int color; private float textSize; private boolean antialias; private Style style;
    public enum Style { FILL, STROKE, FILL_AND_STROKE }
    public Paint() { this.color=0xFF000000; this.textSize=16; this.antialias=true; this.style=Style.FILL; }
    public void setColor(int c)      { this.color=c; }
    public int  getColor()           { return color; }
    public void setTextSize(float s) { this.textSize=s; }
    public float getTextSize()       { return textSize; }
    public void setAntiAlias(boolean a){ this.antialias=a; }
    public boolean isAntiAlias()     { return antialias; }
    public void setStyle(Style s)    { this.style=s; }
    public Style getStyle()          { return style; }
    public static int rgb(int r,int g,int b){ return 0xFF000000|(r<<16)|(g<<8)|b; }
    public static int argb(int a,int r,int g,int b){ return (a<<24)|(r<<16)|(g<<8)|b; }
    public static int parseColor(String hex){
        if(hex==null||hex.isEmpty()) return 0xFF000000;
        hex=hex.trim().replace("#","");
        try{
            if(hex.length()==6) return 0xFF000000|(int)Long.parseLong(hex,16);
            if(hex.length()==8) return (int)Long.parseLong(hex,16);
        }catch(Exception ignored){}
        return 0xFF000000;
    }
}
JAVA
echo "✔ Paint.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Canvas.java" << 'JAVA'
package framework;
public class Canvas {
    private long handle; private int width, height;
    static { System.loadLibrary("render"); }
    public Canvas(int w,int h){ this.width=w; this.height=h; this.handle=nativeCreate(w,h); }
    public void drawRect(int x,int y,int w,int h,Paint p){
        int c=p.getColor();
        nativeDrawRect(handle,x,y,w,h,(c>>16)&0xFF,(c>>8)&0xFF,c&0xFF,(c>>24)&0xFF);
    }
    public void drawRoundRect(int x,int y,int w,int h,int rx,int ry,Paint p){ drawRect(x,y,w,h,p); }
    public void drawCircle(int cx,int cy,int r,Paint p){ drawRect(cx-r,cy-r,r*2,r*2,p); }
    public void drawText(String t,int x,int y,Paint p){
        int c=p.getColor();
        nativeDrawText(handle,t,x,y,p.getTextSize(),(c>>16)&0xFF,(c>>8)&0xFF,c&0xFF);
    }
    public void clear(int color){ Paint p=new Paint(); p.setColor(color); drawRect(0,0,width,height,p); }
    public byte[] getPixels(){ return nativeGetPixels(handle); }
    public int getWidth(){ return width; } public int getHeight(){ return height; }
    public static void loadFont(String path){ nativeLoadFont(path); }
    public void dispose(){ if(handle!=0){ nativeDestroy(handle); handle=0; } }
    private static native long    nativeCreate(int w,int h);
    private static native void    nativeDestroy(long h);
    private static native byte[]  nativeGetPixels(long h);
    private static native boolean nativeLoadFont(String path);
    private static native void    nativeDrawRect(long h,int x,int y,int w,int hh,int r,int g,int b,int a);
    private static native void    nativeDrawText(long h,String t,int x,int y,float s,int r,int g,int b);
}
JAVA
echo "✔ Canvas.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/DDSClient.java" << 'JAVA'
package framework;
public class DDSClient {
    static { System.loadLibrary("ddsjni"); }
    private long nativeHandle=0;
    /** Conecta ao servidor DDS. Retorna true se OK. */
    public native boolean connect();
    /** Envia frame RGBA para o compositor. */
    public native void sendFrame(int x,int y,int z,int w,int h,byte[] pixels);
    /** Bloqueia até receber um evento de toque. Retorna [action, x, y] ou null se timeout. */
    public native int[] pollEvent();
    /** Desconecta. */
    public native void disconnect();
}
JAVA
echo "✔ DDSClient.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/View.java" << 'JAVA'
package framework;
public class View {
    protected int x,y,width,height; protected int backgroundColor; protected String id="";
    public View(int x,int y,int w,int h){ this.x=x;this.y=y;this.width=w;this.height=h; this.backgroundColor=Paint.argb(0,0,0,0); }
    public View(){ this(0,0,0,0); }
    public void setId(String id)           { this.id=id; }
    public String getId()                  { return id; }
    public void setPosition(int x,int y)   { this.x=x; this.y=y; }
    public void setSize(int w,int h)       { this.width=w; this.height=h; }
    public void setBackgroundColor(int c)  { this.backgroundColor=c; }
    public int getX()                      { return x; }
    public int getY()                      { return y; }
    public int getWidth()                  { return width; }
    public int getHeight()                 { return height; }
    public void draw(Canvas canvas){
        if((backgroundColor>>24&0xFF)>0){ Paint p=new Paint(); p.setColor(backgroundColor); canvas.drawRect(x,y,width,height,p); }
    }
    public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        if((backgroundColor>>24&0xFF)>0){ Paint p=new Paint(); p.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,p); }
    }
    public void applyAttr(String name,String value){
        switch(name){
            case "x": x=parseInt(value,x); break; case "y": y=parseInt(value,y); break;
            case "width": width=parseInt(value,width); break; case "height": height=parseInt(value,height); break;
            case "id": id=value; break; case "backgroundColor": backgroundColor=Paint.parseColor(value); break;
        }
    }
    protected int parseInt(String v,int def){ try{ return Integer.parseInt(v.trim()); }catch(Exception e){ return def; } }
    protected float parseFloat(String v,float def){ try{ return Float.parseFloat(v.trim()); }catch(Exception e){ return def; } }
    protected boolean parseBool(String v){ return "true".equalsIgnoreCase(v.trim()); }
}
JAVA
echo "✔ View.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/TextView.java" << 'JAVA'
package framework;
public class TextView extends View {
    private String text=""; private int textColor=Paint.rgb(255,255,255); private float textSize=16;
    private boolean bold=false; private String gravity="left";
    public TextView(){ super(); }
    public TextView(int x,int y,int w,int h,String text){ super(x,y,w,h); this.text=text; }
    public void setText(String t)    { this.text=t; }
    public void setTextColor(int c)  { this.textColor=c; }
    public void setTextSize(float s) { this.textSize=s; }
    public void setBold(boolean b)   { this.bold=b; }
    public void setGravity(String g) { this.gravity=g; }
    public String getText()          { return text; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":      text=value; break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            case "bold":      bold=parseBool(value); break;
            case "gravity":   gravity=value; break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        Paint p=new Paint(); p.setColor(textColor); p.setTextSize(textSize);
        int tx=x-wx, ty=y-wy+(int)textSize;
        canvas.drawText(text,tx,ty,p);
    }
}
JAVA
echo "✔ TextView.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Button.java" << 'JAVA'
package framework;
public class Button extends View {
    private String text="Button"; private int textColor=Paint.rgb(255,255,255);
    private float textSize=16; private int borderColor=Paint.rgb(100,100,100); private Runnable onClick;
    public Button(){ super(); this.backgroundColor=Paint.rgb(50,50,200); }
    public Button(int x,int y,int w,int h,String t){ super(x,y,w,h); this.text=t; this.backgroundColor=Paint.rgb(50,50,200); }
    public void setOnClick(Runnable r) { this.onClick=r; }
    public void click()                { if(onClick!=null) onClick.run(); }
    public void setText(String t)      { this.text=t; }
    public void setTextColor(int c)    { this.textColor=c; }
    public void setTextSize(float s)   { this.textSize=s; }
    public void setBorderColor(int c)  { this.borderColor=c; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":        text=value; break;
            case "textColor":   textColor=Paint.parseColor(value); break;
            case "textSize":    textSize=parseFloat(value,textSize); break;
            case "borderColor": borderColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint fill=new Paint(); fill.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,12,12,fill);
        Paint border=new Paint(); border.setColor(borderColor); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,12,12,border);
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(text,rx+10,ry+(int)(height/2f+textSize/3f),tp);
    }
}
JAVA
echo "✔ Button.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/ImageView.java" << 'JAVA'
package framework;
public class ImageView extends View {
    private String src=""; private int tint=0; private String scaleType="fitCenter";
    public ImageView(){ super(); }
    public ImageView(int x,int y,int w,int h){ super(x,y,w,h); }
    public void setSrc(String s)        { this.src=s; }
    public void setTint(int c)          { this.tint=c; }
    public void setScaleType(String s)  { this.scaleType=s; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "src":       src=value; break;
            case "tint":      tint=Paint.parseColor(value); break;
            case "scaleType": scaleType=value; break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint p=new Paint(); p.setColor(backgroundColor!=Paint.argb(0,0,0,0)?backgroundColor:Paint.rgb(60,60,70));
        canvas.drawRect(rx,ry,width,height,p);
        if(!src.isEmpty()){ Paint tp=new Paint(); tp.setColor(Paint.rgb(180,180,180)); tp.setTextSize(11); canvas.drawText(src,rx+4,ry+height/2,tp); }
    }
}
JAVA
echo "✔ ImageView.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/EditText.java" << 'JAVA'
package framework;
public class EditText extends View {
    private String text=""; private String hint=""; private int textColor=Paint.rgb(255,255,255);
    private int hintColor=Paint.rgb(120,120,120); private int borderColor=Paint.rgb(80,80,80);
    private float textSize=16; private boolean password=false;
    public EditText(){ super(); this.backgroundColor=Paint.rgb(35,35,40); }
    public EditText(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(35,35,40); }
    public void setText(String t)      { this.text=t; }
    public void setHint(String h)      { this.hint=h; }
    public void setTextColor(int c)    { this.textColor=c; }
    public void setHintColor(int c)    { this.hintColor=c; }
    public void setTextSize(float s)   { this.textSize=s; }
    public void setPassword(boolean p) { this.password=p; }
    public String getText()            { return text; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":        text=value; break;
            case "hint":        hint=value; break;
            case "textColor":   textColor=Paint.parseColor(value); break;
            case "hintColor":   hintColor=Paint.parseColor(value); break;
            case "textSize":    textSize=parseFloat(value,textSize); break;
            case "password":    password=parseBool(value); break;
            case "borderColor": borderColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        // fundo
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
        // borda
        Paint border=new Paint(); border.setColor(borderColor); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,8,8,border);
        // texto ou hint
        Paint tp=new Paint(); tp.setTextSize(textSize);
        String display = text.isEmpty() ? hint : (password ? "*".repeat(text.length()) : text);
        tp.setColor(text.isEmpty() ? hintColor : textColor);
        canvas.drawText(display, rx+10, ry+(int)(height/2f+textSize/3f), tp);
        // cursor
        if(!text.isEmpty()){ Paint cp=new Paint(); cp.setColor(Paint.rgb(100,180,255)); canvas.drawRect(rx+10+(int)(text.length()*textSize*0.55f),ry+8,2,height-16,cp); }
    }
}
JAVA
echo "✔ EditText.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/CheckBox.java" << 'JAVA'
package framework;
public class CheckBox extends View {
    private boolean checked=false; private String text=""; private int textColor=Paint.rgb(220,220,220);
    private float textSize=15; private int checkColor=Paint.rgb(80,140,255); private Runnable onChanged;
    public CheckBox(){ super(); }
    public CheckBox(int x,int y,String text){ super(x,y,200,28); this.text=text; }
    public void setChecked(boolean c)       { this.checked=c; }
    public boolean isChecked()              { return checked; }
    public void toggle()                    { checked=!checked; if(onChanged!=null) onChanged.run(); }
    public void setText(String t)           { this.text=t; }
    public void setTextColor(int c)         { this.textColor=c; }
    public void setCheckColor(int c)        { this.checkColor=c; }
    public void setOnChanged(Runnable r)    { this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":       text=value; break;
            case "checked":    checked=parseBool(value); break;
            case "textColor":  textColor=Paint.parseColor(value); break;
            case "checkColor": checkColor=Paint.parseColor(value); break;
            case "textSize":   textSize=parseFloat(value,textSize); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy; int box=20;
        // caixa
        Paint border=new Paint(); border.setColor(Paint.rgb(120,120,120)); border.setStyle(Paint.Style.STROKE);
        canvas.drawRoundRect(rx,ry+(height-box)/2,box,box,4,4,border);
        // check
        if(checked){ Paint fill=new Paint(); fill.setColor(checkColor); canvas.drawRoundRect(rx+3,ry+(height-box)/2+3,box-6,box-6,3,3,fill); }
        // texto
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(text, rx+box+8, ry+(int)(height/2f+textSize/3f), tp);
    }
}
JAVA
echo "✔ CheckBox.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/RadioButton.java" << 'JAVA'
package framework;
public class RadioButton extends View {
    private boolean checked=false; private String text=""; private int textColor=Paint.rgb(220,220,220);
    private float textSize=15; private int checkColor=Paint.rgb(80,140,255);
    private String groupId=""; private Runnable onChanged;
    public RadioButton(){ super(); }
    public RadioButton(int x,int y,String text){ super(x,y,200,28); this.text=text; }
    public void setChecked(boolean c)    { this.checked=c; }
    public boolean isChecked()           { return checked; }
    public void setText(String t)        { this.text=t; }
    public void setTextColor(int c)      { this.textColor=c; }
    public void setCheckColor(int c)     { this.checkColor=c; }
    public void setGroupId(String g)     { this.groupId=g; }
    public String getGroupId()           { return groupId; }
    public void setOnChanged(Runnable r) { this.onChanged=r; }
    public void select()                 { checked=true; if(onChanged!=null) onChanged.run(); }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":       text=value; break;
            case "checked":    checked=parseBool(value); break;
            case "textColor":  textColor=Paint.parseColor(value); break;
            case "checkColor": checkColor=Paint.parseColor(value); break;
            case "textSize":   textSize=parseFloat(value,textSize); break;
            case "groupId":    groupId=value; break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy; int r=10;
        int cx2=rx+r, cy2=ry+height/2;
        // círculo externo
        Paint border=new Paint(); border.setColor(Paint.rgb(120,120,120)); border.setStyle(Paint.Style.STROKE);
        canvas.drawCircle(cx2,cy2,r,border);
        // círculo interno
        if(checked){ Paint fill=new Paint(); fill.setColor(checkColor); canvas.drawCircle(cx2,cy2,r-4,fill); }
        // texto
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(text, rx+r*2+8, ry+(int)(height/2f+textSize/3f), tp);
    }
}
JAVA
echo "✔ RadioButton.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Switch.java" << 'JAVA'
package framework;
public class Switch extends View {
    private boolean on=false; private String text=""; private int textColor=Paint.rgb(220,220,220);
    private float textSize=15; private int onColor=Paint.rgb(80,140,255); private int offColor=Paint.rgb(80,80,80);
    private Runnable onChanged;
    public Switch(){ super(); }
    public Switch(int x,int y,String text){ super(x,y,240,32); this.text=text; }
    public void setOn(boolean o)         { this.on=o; }
    public boolean isOn()                { return on; }
    public void toggle()                 { on=!on; if(onChanged!=null) onChanged.run(); }
    public void setText(String t)        { this.text=t; }
    public void setOnColor(int c)        { this.onColor=c; }
    public void setOffColor(int c)       { this.offColor=c; }
    public void setOnChanged(Runnable r) { this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":      text=value; break;
            case "on":        on=parseBool(value); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "onColor":   onColor=Paint.parseColor(value); break;
            case "offColor":  offColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        int tw=44, th=24, ty=ry+(height-th)/2;
        // trilha
        Paint track=new Paint(); track.setColor(on?onColor:offColor);
        canvas.drawRoundRect(rx,ty,tw,th,th/2,th/2,track);
        // polegar
        Paint thumb=new Paint(); thumb.setColor(Paint.rgb(255,255,255));
        int tx2=on?(rx+tw-th+2):(rx+2);
        canvas.drawCircle(tx2+th/2-2, ty+th/2, th/2-3, thumb);
        // texto
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(text, rx+tw+10, ry+(int)(height/2f+textSize/3f), tp);
    }
}
JAVA
echo "✔ Switch.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/SeekBar.java" << 'JAVA'
package framework;
public class SeekBar extends View {
    private int value=50; private int min=0; private int max=100;
    private int trackColor=Paint.rgb(60,60,70); private int fillColor=Paint.rgb(80,140,255);
    private int thumbColor=Paint.rgb(255,255,255); private boolean showValue=true;
    private Runnable onChanged;
    public SeekBar(){ super(); }
    public SeekBar(int x,int y,int w){ super(x,y,w,36); }
    public void setValue(int v)          { this.value=Math.max(min,Math.min(max,v)); }
    public int  getValue()               { return value; }
    public void setMin(int m)            { this.min=m; }
    public void setMax(int m)            { this.max=m; }
    public void setFillColor(int c)      { this.fillColor=c; }
    public void setThumbColor(int c)     { this.thumbColor=c; }
    public void setShowValue(boolean s)  { this.showValue=s; }
    public void setOnChanged(Runnable r) { this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "value":      this.value=parseInt(value,this.value); break;
            case "min":        min=parseInt(value,min); break;
            case "max":        max=parseInt(value,max); break;
            case "fillColor":  fillColor=Paint.parseColor(value); break;
            case "thumbColor": thumbColor=Paint.parseColor(value); break;
            case "showValue":  showValue=parseBool(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy; int th=6; int ty=ry+(height-th)/2;
        // trilha
        Paint track=new Paint(); track.setColor(trackColor); canvas.drawRoundRect(rx,ty,width,th,3,3,track);
        // preenchimento
        float pct=(float)(value-min)/(max-min);
        int fw=(int)(width*pct);
        if(fw>0){ Paint fill=new Paint(); fill.setColor(fillColor); canvas.drawRoundRect(rx,ty,fw,th,3,3,fill); }
        // polegar
        int tx2=rx+fw; int tr=10;
        Paint thumb=new Paint(); thumb.setColor(thumbColor); canvas.drawCircle(tx2,ry+height/2,tr,thumb);
        // valor
        if(showValue){ Paint vp=new Paint(); vp.setColor(Paint.rgb(180,180,180)); vp.setTextSize(12);
            canvas.drawText(String.valueOf(value),rx+width+6,ry+height/2+5,vp); }
    }
}
JAVA
echo "✔ SeekBar.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/ProgressBar.java" << 'JAVA'
package framework;
public class ProgressBar extends View {
    private int progress=0; private int max=100; private boolean indeterminate=false;
    private int fillColor=Paint.rgb(80,140,255); private int trackColor=Paint.rgb(50,50,60);
    private int _anim=0;
    public ProgressBar(){ super(); }
    public ProgressBar(int x,int y,int w,int h){ super(x,y,w,h); }
    public void setProgress(int p)         { this.progress=Math.max(0,Math.min(max,p)); }
    public int  getProgress()              { return progress; }
    public void setMax(int m)              { this.max=m; }
    public void setIndeterminate(boolean i){ this.indeterminate=i; }
    public void setFillColor(int c)        { this.fillColor=c; }
    public void setTrackColor(int c)       { this.trackColor=c; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "progress":      progress=parseInt(value,progress); break;
            case "max":           max=parseInt(value,max); break;
            case "indeterminate": indeterminate=parseBool(value); break;
            case "fillColor":     fillColor=Paint.parseColor(value); break;
            case "trackColor":    trackColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint track=new Paint(); track.setColor(trackColor); canvas.drawRoundRect(rx,ry,width,height,height/2,height/2,track);
        if(indeterminate){
            // barra animada (posição fixa no render estático)
            int bw=width/3;
            Paint fill=new Paint(); fill.setColor(fillColor);
            canvas.drawRoundRect(rx+width/4,ry,bw,height,height/2,height/2,fill);
        } else {
            float pct=(float)progress/max;
            int fw=Math.max(height,(int)(width*pct));
            Paint fill=new Paint(); fill.setColor(fillColor);
            canvas.drawRoundRect(rx,ry,fw,height,height/2,height/2,fill);
            // texto %
            Paint tp=new Paint(); tp.setColor(Paint.rgb(255,255,255)); tp.setTextSize(height*0.65f);
            canvas.drawText(progress+"%", rx+fw/2-8, ry+(int)(height/2f+height*0.25f), tp);
        }
    }
}
JAVA
echo "✔ ProgressBar.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Divider.java" << 'JAVA'
package framework;
public class Divider extends View {
    private int color=Paint.rgb(60,60,70); private boolean vertical=false;
    public Divider(){ super(); }
    public Divider(int x,int y,int length,boolean vertical){
        super(x,y, vertical?2:length, vertical?length:2);
        this.vertical=vertical;
    }
    public void setColor(int c)      { this.color=c; }
    public void setVertical(boolean v){ this.vertical=v; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "color":    color=Paint.parseColor(value); break;
            case "vertical": vertical=parseBool(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        Paint p=new Paint(); p.setColor(color); canvas.drawRect(x-wx,y-wy,width,height,p);
    }
}
JAVA
echo "✔ Divider.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/CardView.java" << 'JAVA'
package framework;
public class CardView extends View {
    private int borderColor=Paint.rgb(60,60,75); private int radius=12; private int elevation=4;
    public CardView(){ super(); this.backgroundColor=Paint.rgb(38,38,48); }
    public CardView(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(38,38,48); }
    public void setBorderColor(int c) { this.borderColor=c; }
    public void setRadius(int r)      { this.radius=r; }
    public void setElevation(int e)   { this.elevation=e; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "borderColor": borderColor=Paint.parseColor(value); break;
            case "radius":      radius=parseInt(value,radius); break;
            case "elevation":   elevation=parseInt(value,elevation); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        // sombra
        if(elevation>0){
            Paint shadow=new Paint(); shadow.setColor(Paint.argb(60,0,0,0));
            canvas.drawRoundRect(rx+elevation,ry+elevation,width,height,radius,radius,shadow);
        }
        // fundo
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,radius,radius,bg);
        // borda
        Paint border=new Paint(); border.setColor(borderColor); border.setStyle(Paint.Style.STROKE);
        canvas.drawRoundRect(rx,ry,width,height,radius,radius,border);
    }
}
JAVA
echo "✔ CardView.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/CircleView.java" << 'JAVA'
package framework;
public class CircleView extends View {
    private String text=""; private int textColor=Paint.rgb(255,255,255); private float textSize=16;
    private int borderColor=0; private int borderWidth=0;
    public CircleView(){ super(); this.backgroundColor=Paint.rgb(80,100,200); }
    public CircleView(int x,int y,int diameter){ super(x,y,diameter,diameter); this.backgroundColor=Paint.rgb(80,100,200); }
    public void setText(String t)       { this.text=t; }
    public void setTextColor(int c)     { this.textColor=c; }
    public void setTextSize(float s)    { this.textSize=s; }
    public void setBorderColor(int c)   { this.borderColor=c; }
    public void setBorderWidth(int w)   { this.borderWidth=w; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":        text=value; break;
            case "textColor":   textColor=Paint.parseColor(value); break;
            case "textSize":    textSize=parseFloat(value,textSize); break;
            case "borderColor": borderColor=Paint.parseColor(value); break;
            case "borderWidth": borderWidth=parseInt(value,borderWidth); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int cx=(x-wx)+width/2, cy=(y-wy)+height/2, r=Math.min(width,height)/2;
        Paint fill=new Paint(); fill.setColor(backgroundColor); canvas.drawCircle(cx,cy,r,fill);
        if(borderWidth>0){ Paint border=new Paint(); border.setColor(borderColor); border.setStyle(Paint.Style.STROKE); canvas.drawCircle(cx,cy,r,border); }
        if(!text.isEmpty()){ Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
            canvas.drawText(text, cx-(int)(text.length()*textSize*0.28f), cy+(int)(textSize/3f), tp); }
    }
}
JAVA
echo "✔ CircleView.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Badge.java" << 'JAVA'
package framework;
public class Badge extends View {
    private String text=""; private int textColor=Paint.rgb(255,255,255); private float textSize=12;
    public Badge(){ super(); this.backgroundColor=Paint.rgb(220,50,50); }
    public Badge(int x,int y,String text){ super(x,y,24,24); this.text=text; this.backgroundColor=Paint.rgb(220,50,50); }
    public void setText(String t)     { this.text=t; }
    public void setTextColor(int c)   { this.textColor=c; }
    public void setTextSize(float s)  { this.textSize=s; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":      text=value; break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy, r=Math.min(width,height)/2;
        int cx=rx+width/2, cy=ry+height/2;
        Paint fill=new Paint(); fill.setColor(backgroundColor); canvas.drawCircle(cx,cy,r,fill);
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(text, cx-(int)(text.length()*textSize*0.28f), cy+(int)(textSize/3f), tp);
    }
}
JAVA
echo "✔ Badge.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Spinner.java" << 'JAVA'
package framework;
import java.util.ArrayList;
import java.util.List;
public class Spinner extends View {
    private List<String> items=new ArrayList<>(); private int selected=0;
    private int textColor=Paint.rgb(220,220,220); private float textSize=15;
    private int borderColor=Paint.rgb(80,80,100); private Runnable onSelected;
    public Spinner(){ super(); this.backgroundColor=Paint.rgb(40,40,50); }
    public Spinner(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(40,40,50); }
    public void addItem(String item)       { items.add(item); }
    public void setSelected(int i)         { if(i>=0&&i<items.size()) selected=i; }
    public int  getSelected()              { return selected; }
    public String getSelectedItem()        { return items.isEmpty()?"":items.get(selected); }
    public void setOnSelected(Runnable r)  { this.onSelected=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "textColor":   textColor=Paint.parseColor(value); break;
            case "textSize":    textSize=parseFloat(value,textSize); break;
            case "borderColor": borderColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
        Paint border=new Paint(); border.setColor(borderColor); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,8,8,border);
        String label=items.isEmpty()?"(vazio)":items.get(selected);
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(label, rx+10, ry+(int)(height/2f+textSize/3f), tp);
        // seta
        Paint arrow=new Paint(); arrow.setColor(Paint.rgb(160,160,160)); arrow.setTextSize(14);
        canvas.drawText("▼", rx+width-22, ry+(int)(height/2f+5f), arrow);
    }
}
JAVA
echo "✔ Spinner.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Toast.java" << 'JAVA'
package framework;
public class Toast {
    private String message; private int duration; private Window window;
    public static final int SHORT=2000, LONG=4000;
    private Toast(Window w,String msg,int dur){ this.window=w; this.message=msg; this.duration=dur; }
    public static Toast makeText(Window w,String msg,int dur){ return new Toast(w,msg,dur); }
    public void show(){
        // cria uma View de toast e adiciona à janela temporariamente
        ToastView tv=new ToastView(message);
        tv.setPosition(40,window.getHeight()-100);
        tv.setSize(window.getWidth()-80,50);
        window.add(tv);
        window.render();
        try{ Thread.sleep(duration); }catch(Exception ignored){}
        // remove — requer suporte futuro de removeView na Window
    }
    private static class ToastView extends View {
        private String text;
        public ToastView(String text){ super(); this.text=text; this.backgroundColor=Paint.argb(200,30,30,30); }
        @Override public void drawRelative(Canvas canvas,int wx,int wy){
            int rx=x-wx, ry=y-wy;
            Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,25,25,bg);
            Paint tp=new Paint(); tp.setColor(Paint.rgb(255,255,255)); tp.setTextSize(15);
            canvas.drawText(text,rx+16,ry+(int)(height/2f+6f),tp);
        }
    }
}
JAVA
echo "✔ Toast.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/RatingBar.java" << 'JAVA'
package framework;
public class RatingBar extends View {
    private int stars=5; private float rating=0; private int starColor=Paint.rgb(255,200,0);
    private int emptyColor=Paint.rgb(80,80,80); private int starSize=28; private Runnable onChanged;
    public RatingBar(){ super(); }
    public RatingBar(int x,int y,int stars){ super(x,y,stars*32,32); this.stars=stars; }
    public void setRating(float r)      { this.rating=Math.max(0,Math.min(stars,r)); }
    public float getRating()            { return rating; }
    public void setStars(int s)         { this.stars=s; }
    public void setStarColor(int c)     { this.starColor=c; }
    public void setOnChanged(Runnable r){ this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "rating":     rating=parseFloat(value,rating); break;
            case "stars":      stars=parseInt(value,stars); break;
            case "starColor":  starColor=Paint.parseColor(value); break;
            case "emptyColor": emptyColor=Paint.parseColor(value); break;
            case "starSize":   starSize=parseInt(value,starSize); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        for(int i=0;i<stars;i++){
            Paint p=new Paint(); p.setColor(i<(int)rating?starColor:emptyColor); p.setTextSize(starSize);
            canvas.drawText("★", rx+i*(starSize+4), ry+starSize, p);
        }
    }
}
JAVA
echo "✔ RatingBar.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/SearchView.java" << 'JAVA'
package framework;
public class SearchView extends View {
    private String query=""; private String hint="Pesquisar...";
    private int textColor=Paint.rgb(220,220,220); private int hintColor=Paint.rgb(120,120,120);
    private int iconColor=Paint.rgb(150,150,150); private float textSize=15;
    private Runnable onSearch;
    public SearchView(){ super(); this.backgroundColor=Paint.rgb(40,40,50); }
    public SearchView(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(40,40,50); }
    public void setQuery(String q)     { this.query=q; }
    public String getQuery()           { return query; }
    public void setHint(String h)      { this.hint=h; }
    public void setOnSearch(Runnable r){ this.onSearch=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "hint":      hint=value; break;
            case "query":     query=value; break;
            case "textColor": textColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,height/2,height/2,bg);
        // ícone lupa
        Paint icon=new Paint(); icon.setColor(iconColor); icon.setTextSize(height*0.55f);
        canvas.drawText("⌕", rx+10, ry+(int)(height/2f+height*0.2f), icon);
        // texto
        Paint tp=new Paint(); tp.setTextSize(textSize);
        tp.setColor(query.isEmpty()?hintColor:textColor);
        canvas.drawText(query.isEmpty()?hint:query, rx+height+4, ry+(int)(height/2f+textSize/3f), tp);
    }
}
JAVA
echo "✔ SearchView.java"

# ═══════════════════════════════════════════════════════════
# Atualiza LayoutInflater para incluir todos os novos componentes
# ═══════════════════════════════════════════════════════════
cat > "$DEST/LayoutInflater.java" << 'JAVA'
package framework;
import java.io.*;
import java.util.*;
import javax.xml.parsers.*;
import org.w3c.dom.*;

public class LayoutInflater {

    public static class InflatedLayout {
        public int width=480, height=800, backgroundColor;
        public List<View> views=new ArrayList<>();
    }

    public static InflatedLayout inflate(String xmlPath) throws Exception {
        File f=new File(xmlPath);
        if(!f.exists()) throw new FileNotFoundException("Layout não encontrado: "+xmlPath);
        DocumentBuilderFactory dbf=DocumentBuilderFactory.newInstance();
        DocumentBuilder db=dbf.newDocumentBuilder();
        Document doc=db.parse(f);
        doc.getDocumentElement().normalize();
        Element root=doc.getDocumentElement();
        InflatedLayout result=new InflatedLayout();
        result.width=attrInt(root,"width",480);
        result.height=attrInt(root,"height",800);
        result.backgroundColor=Paint.parseColor(root.getAttribute("backgroundColor"));
        if(result.backgroundColor==0) result.backgroundColor=Paint.rgb(30,30,30);
        NodeList children=root.getChildNodes();
        for(int i=0;i<children.getLength();i++){
            Node node=children.item(i);
            if(node.getNodeType()!=Node.ELEMENT_NODE) continue;
            Element el=(Element)node;
            View view=createView(el.getTagName());
            if(view==null) continue;
            NamedNodeMap attrs=el.getAttributes();
            for(int j=0;j<attrs.getLength();j++){
                Attr attr=(Attr)attrs.item(j);
                view.applyAttr(attr.getName(),attr.getValue());
            }
            result.views.add(view);
        }
        return result;
    }

    public static void inflate(String xmlPath,Window window) throws Exception {
        InflatedLayout layout=inflate(xmlPath);
        window.setSize(layout.width,layout.height);
        window.setBackgroundColor(layout.backgroundColor);
        for(View v:layout.views) window.add(v);
    }

    private static View createView(String tag){
        switch(tag){
            case "TextView":   return new TextView();
            case "Button":     return new Button();
            case "ImageView":  return new ImageView();
            case "EditText":   return new EditText();
            case "CheckBox":   return new CheckBox();
            case "RadioButton":return new RadioButton();
            case "Switch":     return new Switch();
            case "SeekBar":    return new SeekBar();
            case "ProgressBar":return new ProgressBar();
            case "Divider":    return new Divider();
            case "CardView":   return new CardView();
            case "CircleView": return new CircleView();
            case "Badge":      return new Badge();
            case "Spinner":    return new Spinner();
            case "RatingBar":  return new RatingBar();
            case "SearchView": return new SearchView();
            case "View":       return new View();
            default:
                System.err.println("LayoutInflater: tag desconhecida <"+tag+">");
                return null;
        }
    }

    private static int attrInt(Element el,String name,int def){
        String v=el.getAttribute(name); if(v.isEmpty()) return def;
        try{ return Integer.parseInt(v.trim()); }catch(Exception e){ return def; }
    }
}
JAVA
echo "✔ LayoutInflater.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Window.java" << 'JAVA'
package framework;
import java.util.*;
public class Window {
    private int x=0,y=0,width=480,height=800,zOrder=0;
    private int backgroundColor=Paint.rgb(30,30,30);
    private List<View> views=new ArrayList<>();
    private DDSClient dds=new DDSClient();

    public Window(int x,int y,int w,int h){ this.x=x;this.y=y;this.width=w;this.height=h; }
    public Window(){ }

    public void setZOrder(int z)          { this.zOrder=z; }
    public void setBackgroundColor(int c) { this.backgroundColor=c; }
    public void setSize(int w,int h)      { this.width=w;this.height=h; }
    public int  getWidth()                { return width; }
    public int  getHeight()               { return height; }
    public void add(View v)               { views.add(v); }
    public void removeView(View v)        { views.remove(v); }
    public void clearViews()              { views.clear(); }

    public void setContentView(String xmlPath){
        views.clear();
        try{ LayoutInflater.inflate(xmlPath,this); }
        catch(Exception e){ System.err.println("setContentView erro: "+e.getMessage()); }
    }

    public View findViewById(String id){
        for(View v:views) if(id.equals(v.getId())) return v;
        return null;
    }

    public void show(){
        if(!dds.connect()){ System.err.println("Window: nao conectou ao DDS"); return; }
        render(); dds.disconnect();
    }

    public void render(){
        Canvas canvas=new Canvas(width,height);
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(0,0,width,height,bg);
        for(View v:views) v.drawRelative(canvas,x,y);
        dds.sendFrame(x,y,zOrder,width,height,canvas.getPixels());
        canvas.dispose();
    }
}
JAVA
echo "✔ Window.java"

echo ""
echo "════════════════════════════════════════════════"
echo "✅  $(ls $DEST/*.java | wc -l) arquivos gerados em: $DEST"
ls "$DEST"/*.java | xargs -I{} basename {}
echo "════════════════════════════════════════════════"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/ListView.java" << 'JAVA'
package framework;
import java.util.*;
public class ListView extends View {
    private List<String> items=new ArrayList<>(); private int selected=-1;
    private int textColor=Paint.rgb(220,220,220); private float textSize=15;
    private int itemHeight=44; private int dividerColor=Paint.rgb(50,50,60);
    private int selectedColor=Paint.rgb(40,80,140); private Runnable onItemClick;
    private int scrollOffset=0;
    public ListView(){ super(); this.backgroundColor=Paint.rgb(28,28,35); }
    public ListView(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(28,28,35); }
    public void addItem(String item)        { items.add(item); }
    public void setItems(List<String> list) { items=new ArrayList<>(list); }
    public void clearItems()                { items.clear(); }
    public int  getSelected()               { return selected; }
    public String getSelectedItem()         { return (selected>=0&&selected<items.size())?items.get(selected):""; }
    public void setOnItemClick(Runnable r)  { this.onItemClick=r; }
    public void setTextColor(int c)         { this.textColor=c; }
    public void setTextSize(float s)        { this.textSize=s; }
    public void setItemHeight(int h)        { this.itemHeight=h; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "textColor":    textColor=Paint.parseColor(value); break;
            case "textSize":     textSize=parseFloat(value,textSize); break;
            case "itemHeight":   itemHeight=parseInt(value,itemHeight); break;
            case "dividerColor": dividerColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        int visibleItems=height/itemHeight;
        for(int i=0;i<Math.min(items.size(),visibleItems+1);i++){
            int iy=ry+i*itemHeight;
            if(iy>ry+height) break;
            if(i==selected){ Paint sel=new Paint(); sel.setColor(selectedColor); canvas.drawRect(rx,iy,width,itemHeight,sel); }
            Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
            canvas.drawText(items.get(i),rx+12,iy+(int)(itemHeight/2f+textSize/3f),tp);
            if(i<items.size()-1){ Paint div=new Paint(); div.setColor(dividerColor); canvas.drawRect(rx,iy+itemHeight-1,width,1,div); }
        }
        // scrollbar
        if(items.size()>visibleItems){
            int sbh=(int)((float)visibleItems/items.size()*height);
            int sby=ry+(int)((float)scrollOffset/items.size()*height);
            Paint sb=new Paint(); sb.setColor(Paint.rgb(80,80,100)); canvas.drawRect(rx+width-4,sby,4,sbh,sb);
        }
    }
}
JAVA
echo "✔ ListView.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/GridView.java" << 'JAVA'
package framework;
import java.util.*;
public class GridView extends View {
    private List<String> items=new ArrayList<>(); private int columns=3;
    private int textColor=Paint.rgb(220,220,220); private float textSize=13;
    private int cellColor=Paint.rgb(38,38,48); private int selectedColor=Paint.rgb(40,80,140);
    private int gap=4; private int selected=-1; private Runnable onItemClick;
    public GridView(){ super(); this.backgroundColor=Paint.rgb(28,28,35); }
    public GridView(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(28,28,35); }
    public void addItem(String item)       { items.add(item); }
    public void setColumns(int c)          { this.columns=c; }
    public int  getSelected()              { return selected; }
    public void setOnItemClick(Runnable r) { this.onItemClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "columns":   columns=parseInt(value,columns); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            case "cellColor": cellColor=Paint.parseColor(value); break;
            case "gap":       gap=parseInt(value,gap); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        int cellW=(width-(columns+1)*gap)/columns;
        int cellH=cellW;
        for(int i=0;i<items.size();i++){
            int col=i%columns, row=i/columns;
            int cx=rx+gap+col*(cellW+gap), cy=ry+gap+row*(cellH+gap);
            if(cy>ry+height) break;
            Paint cell=new Paint(); cell.setColor(i==selected?selectedColor:cellColor);
            canvas.drawRoundRect(cx,cy,cellW,cellH,8,8,cell);
            Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
            canvas.drawText(items.get(i),cx+6,cy+cellH/2+(int)(textSize/3f),tp);
        }
    }
}
JAVA
echo "✔ GridView.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/ScrollView.java" << 'JAVA'
package framework;
import java.util.*;
public class ScrollView extends View {
    private List<View> children=new ArrayList<>(); private int scrollY=0;
    private int contentHeight=0;
    public ScrollView(){ super(); this.backgroundColor=Paint.argb(0,0,0,0); }
    public ScrollView(int x,int y,int w,int h){ super(x,y,w,h); }
    public void addChild(View v){ children.add(v); contentHeight=Math.max(contentHeight,v.getY()+v.getHeight()); }
    public void scrollTo(int y){ this.scrollY=Math.max(0,Math.min(contentHeight-height,y)); }
    @Override public void applyAttr(String name,String value){ super.applyAttr(name,value); }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        for(View v:children) v.drawRelative(canvas,wx,wy-scrollY);
        // scrollbar
        if(contentHeight>height){
            int sbh=(int)((float)height/contentHeight*height);
            int sby=(y-wy)+(int)((float)scrollY/contentHeight*height);
            Paint sb=new Paint(); sb.setColor(Paint.rgb(80,80,100)); canvas.drawRect(x-wx+width-4,sby,4,sbh,sb);
        }
    }
}
JAVA
echo "✔ ScrollView.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/HorizontalScrollView.java" << 'JAVA'
package framework;
import java.util.*;
public class HorizontalScrollView extends View {
    private List<View> children=new ArrayList<>(); private int scrollX=0; private int contentWidth=0;
    public HorizontalScrollView(){ super(); }
    public HorizontalScrollView(int x,int y,int w,int h){ super(x,y,w,h); }
    public void addChild(View v){ children.add(v); contentWidth=Math.max(contentWidth,v.getX()+v.getWidth()); }
    public void scrollTo(int x){ this.scrollX=Math.max(0,Math.min(contentWidth-width,x)); }
    @Override public void applyAttr(String name,String value){ super.applyAttr(name,value); }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        for(View v:children) v.drawRelative(canvas,wx-scrollX,wy);
    }
}
JAVA
echo "✔ HorizontalScrollView.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/NumberPicker.java" << 'JAVA'
package framework;
public class NumberPicker extends View {
    private int value=0; private int min=0; private int max=100; private int step=1;
    private int textColor=Paint.rgb(220,220,220); private float textSize=18;
    private int btnColor=Paint.rgb(55,55,70); private Runnable onChanged;
    public NumberPicker(){ super(); this.backgroundColor=Paint.rgb(35,35,45); }
    public NumberPicker(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(35,35,45); }
    public void setValue(int v)         { this.value=Math.max(min,Math.min(max,v)); }
    public int  getValue()              { return value; }
    public void setMin(int m)           { this.min=m; }
    public void setMax(int m)           { this.max=m; }
    public void setStep(int s)          { this.step=s; }
    public void increment()             { setValue(value+step); if(onChanged!=null)onChanged.run(); }
    public void decrement()             { setValue(value-step); if(onChanged!=null)onChanged.run(); }
    public void setOnChanged(Runnable r){ this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "value":     this.value=parseInt(value,this.value); break;
            case "min":       min=parseInt(value,min); break;
            case "max":       max=parseInt(value,max); break;
            case "step":      step=parseInt(value,step); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy; int bw=40;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
        // botão -
        Paint btn=new Paint(); btn.setColor(btnColor); canvas.drawRoundRect(rx+2,ry+2,bw,height-4,6,6,btn);
        Paint tp=new Paint(); tp.setColor(Paint.rgb(200,200,200)); tp.setTextSize(22);
        canvas.drawText("-",rx+12,ry+(int)(height/2f+8f),tp);
        // valor
        Paint vp=new Paint(); vp.setColor(textColor); vp.setTextSize(textSize);
        String sv=String.valueOf(value); canvas.drawText(sv,rx+width/2-(int)(sv.length()*textSize*0.28f),ry+(int)(height/2f+textSize/3f),vp);
        // botão +
        canvas.drawRoundRect(rx+width-bw-2,ry+2,bw,height-4,6,6,btn);
        canvas.drawText("+",rx+width-bw+6,ry+(int)(height/2f+8f),tp);
    }
}
JAVA
echo "✔ NumberPicker.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/TimePicker.java" << 'JAVA'
package framework;
public class TimePicker extends View {
    private int hour=12; private int minute=0; private boolean is24h=true;
    private int textColor=Paint.rgb(220,220,220); private float textSize=28;
    private int accentColor=Paint.rgb(80,140,255); private Runnable onChanged;
    public TimePicker(){ super(); this.backgroundColor=Paint.rgb(35,35,45); }
    public TimePicker(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(35,35,45); }
    public void setHour(int h)          { this.hour=Math.max(0,Math.min(is24h?23:12,h)); }
    public void setMinute(int m)        { this.minute=Math.max(0,Math.min(59,m)); }
    public int  getHour()               { return hour; }
    public int  getMinute()             { return minute; }
    public void set24h(boolean b)       { this.is24h=b; }
    public void setOnChanged(Runnable r){ this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "hour":    hour=parseInt(value,hour); break;
            case "minute":  minute=parseInt(value,minute); break;
            case "is24h":   is24h=parseBool(value); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,12,12,bg);
        String time=String.format("%02d:%02d",hour,minute)+(is24h?"":(hour<12?" AM":" PM"));
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        int tw=(int)(time.length()*textSize*0.55f);
        canvas.drawText(time,rx+width/2-tw/2,ry+(int)(height/2f+textSize/3f),tp);
        // setas
        Paint ap=new Paint(); ap.setColor(accentColor); ap.setTextSize(14);
        canvas.drawText("▲",rx+width/2-tw/2-2,ry+20,ap);
        canvas.drawText("▼",rx+width/2-tw/2-2,ry+height-6,ap);
    }
}
JAVA
echo "✔ TimePicker.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/DatePicker.java" << 'JAVA'
package framework;
public class DatePicker extends View {
    private int day=1; private int month=1; private int year=2025;
    private int textColor=Paint.rgb(220,220,220); private float textSize=16;
    private int headerColor=Paint.rgb(40,80,140); private int accentColor=Paint.rgb(80,140,255);
    private Runnable onChanged;
    private static final String[] MONTHS={"Jan","Fev","Mar","Abr","Mai","Jun","Jul","Ago","Set","Out","Nov","Dez"};
    public DatePicker(){ super(); this.backgroundColor=Paint.rgb(35,35,45); }
    public DatePicker(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(35,35,45); }
    public void setDay(int d)           { this.day=Math.max(1,Math.min(31,d)); }
    public void setMonth(int m)         { this.month=Math.max(1,Math.min(12,m)); }
    public void setYear(int y)          { this.year=y; }
    public int  getDay()                { return day; }
    public int  getMonth()              { return month; }
    public int  getYear()               { return year; }
    public void setOnChanged(Runnable r){ this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "day":   day=parseInt(value,day); break;
            case "month": month=parseInt(value,month); break;
            case "year":  year=parseInt(value,year); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,12,12,bg);
        // header
        Paint hdr=new Paint(); hdr.setColor(headerColor); canvas.drawRoundRect(rx,ry,width,40,12,12,hdr);
        Paint hp=new Paint(); hp.setColor(Paint.rgb(255,255,255)); hp.setTextSize(15);
        String header=MONTHS[month-1]+" "+year;
        canvas.drawText(header,rx+width/2-(int)(header.length()*8f),ry+26,hp);
        // setas header
        canvas.drawText("◀",rx+8,ry+26,hp); canvas.drawText("▶",rx+width-22,ry+26,hp);
        // dias da semana
        String[] days={"D","S","T","Q","Q","S","S"};
        int cw=width/7;
        Paint dp=new Paint(); dp.setColor(Paint.rgb(150,150,170)); dp.setTextSize(12);
        for(int i=0;i<7;i++) canvas.drawText(days[i],rx+i*cw+cw/2-5,ry+58,dp);
        // grid dias
        Paint tp2=new Paint(); tp2.setColor(textColor); tp2.setTextSize(13);
        Paint sel=new Paint(); sel.setColor(accentColor);
        for(int d=1;d<=28;d++){
            int col=(d-1)%7, row=(d-1)/7;
            int dx=rx+col*cw+cw/2-7, dy=ry+70+row*24;
            if(d==day){ canvas.drawCircle(dx+7,dy-5,12,sel); Paint wp=new Paint(); wp.setColor(0xFFFFFFFF); wp.setTextSize(13); canvas.drawText(String.valueOf(d),dx,dy,wp); }
            else canvas.drawText(String.valueOf(d),dx,dy,tp2);
        }
    }
}
JAVA
echo "✔ DatePicker.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/TextClock.java" << 'JAVA'
package framework;
import java.util.*;
public class TextClock extends View {
    private String format="HH:mm:ss"; private int textColor=Paint.rgb(220,220,220);
    private float textSize=24; private boolean showDate=false;
    public TextClock(){ super(); }
    public TextClock(int x,int y,int w,int h){ super(x,y,w,h); }
    public void setFormat(String f)    { this.format=f; }
    public void setTextColor(int c)    { this.textColor=c; }
    public void setTextSize(float s)   { this.textSize=s; }
    public void setShowDate(boolean s) { this.showDate=s; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "format":    format=value; break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            case "showDate":  showDate=parseBool(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        Calendar cal=Calendar.getInstance();
        String time=String.format("%02d:%02d:%02d",cal.get(Calendar.HOUR_OF_DAY),cal.get(Calendar.MINUTE),cal.get(Calendar.SECOND));
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(time,x-wx,y-wy+(int)textSize,tp);
        if(showDate){
            String date=String.format("%02d/%02d/%04d",cal.get(Calendar.DAY_OF_MONTH),cal.get(Calendar.MONTH)+1,cal.get(Calendar.YEAR));
            Paint dp=new Paint(); dp.setColor(Paint.rgb(160,160,180)); dp.setTextSize(textSize*0.6f);
            canvas.drawText(date,x-wx,y-wy+(int)(textSize*1.8f),dp);
        }
    }
}
JAVA
echo "✔ TextClock.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/ToggleButton.java" << 'JAVA'
package framework;
public class ToggleButton extends View {
    private boolean on=false; private String textOn="ON"; private String textOff="OFF";
    private int textColor=Paint.rgb(255,255,255); private float textSize=15;
    private int onColor=Paint.rgb(40,120,40); private int offColor=Paint.rgb(80,40,40);
    private Runnable onChanged;
    public ToggleButton(){ super(); }
    public ToggleButton(int x,int y,int w,int h){ super(x,y,w,h); }
    public void setOn(boolean o)         { this.on=o; }
    public boolean isOn()                { return on; }
    public void toggle()                 { on=!on; if(onChanged!=null)onChanged.run(); }
    public void setTextOn(String t)      { this.textOn=t; }
    public void setTextOff(String t)     { this.textOff=t; }
    public void setOnColor(int c)        { this.onColor=c; }
    public void setOffColor(int c)       { this.offColor=c; }
    public void setOnChanged(Runnable r) { this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "on":        on=parseBool(value); break;
            case "textOn":    textOn=value; break;
            case "textOff":   textOff=value; break;
            case "onColor":   onColor=Paint.parseColor(value); break;
            case "offColor":  offColor=Paint.parseColor(value); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(on?onColor:offColor); canvas.drawRoundRect(rx,ry,width,height,10,10,bg);
        Paint border=new Paint(); border.setColor(Paint.rgb(100,100,100)); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,10,10,border);
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        String txt=on?textOn:textOff; canvas.drawText(txt,rx+width/2-(int)(txt.length()*textSize*0.28f),ry+(int)(height/2f+textSize/3f),tp);
    }
}
JAVA
echo "✔ ToggleButton.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/AutoCompleteTextView.java" << 'JAVA'
package framework;
import java.util.*;
public class AutoCompleteTextView extends View {
    private String text=""; private String hint=""; private List<String> suggestions=new ArrayList<>();
    private int textColor=Paint.rgb(220,220,220); private int hintColor=Paint.rgb(120,120,120);
    private float textSize=15; private boolean dropdownVisible=false;
    public AutoCompleteTextView(){ super(); this.backgroundColor=Paint.rgb(35,35,40); }
    public AutoCompleteTextView(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(35,35,40); }
    public void setText(String t)            { this.text=t; }
    public void setHint(String h)            { this.hint=h; }
    public void setSuggestions(List<String> s){ this.suggestions=s; }
    public String getText()                  { return text; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":      text=value; break;
            case "hint":      hint=value; break;
            case "textColor": textColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
        Paint border=new Paint(); border.setColor(Paint.rgb(80,80,100)); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,8,8,border);
        Paint tp=new Paint(); tp.setTextSize(textSize); tp.setColor(text.isEmpty()?hintColor:textColor);
        canvas.drawText(text.isEmpty()?hint:text,rx+10,ry+(int)(height/2f+textSize/3f),tp);
        // ícone dropdown
        Paint ap=new Paint(); ap.setColor(Paint.rgb(150,150,150)); ap.setTextSize(14);
        canvas.drawText("▼",rx+width-20,ry+(int)(height/2f+5f),ap);
    }
}
JAVA
echo "✔ AutoCompleteTextView.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/ImageButton.java" << 'JAVA'
package framework;
public class ImageButton extends View {
    private String src=""; private int tint=0; private int borderColor=Paint.rgb(80,80,100);
    private Runnable onClick;
    public ImageButton(){ super(); this.backgroundColor=Paint.rgb(50,50,65); }
    public ImageButton(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(50,50,65); }
    public void setSrc(String s)       { this.src=s; }
    public void setTint(int c)         { this.tint=c; }
    public void setOnClick(Runnable r) { this.onClick=r; }
    public void click()                { if(onClick!=null)onClick.run(); }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "src":         src=value; break;
            case "tint":        tint=Paint.parseColor(value); break;
            case "borderColor": borderColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,10,10,bg);
        Paint border=new Paint(); border.setColor(borderColor); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,10,10,border);
        // ícone placeholder
        Paint ip=new Paint(); ip.setColor(Paint.rgb(160,160,180)); ip.setTextSize(Math.min(width,height)*0.5f);
        canvas.drawText(src.isEmpty()?"🖼":src.substring(0,1),rx+width/2-8,ry+(int)(height/2f+ip.getTextSize()/3f),ip);
    }
}
JAVA
echo "✔ ImageButton.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Space.java" << 'JAVA'
package framework;
public class Space extends View {
    public Space(){ super(); }
    public Space(int x,int y,int w,int h){ super(x,y,w,h); }
    @Override public void applyAttr(String name,String value){ super.applyAttr(name,value); }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){} // invisível
}
JAVA
echo "✔ Space.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Chip.java" << 'JAVA'
package framework;
public class Chip extends View {
    private String text=""; private int textColor=Paint.rgb(220,220,220);
    private float textSize=13; private boolean selected=false;
    private int selectedColor=Paint.rgb(40,80,180); private int borderColor=Paint.rgb(80,80,100);
    private boolean closeable=false; private Runnable onClick;
    public Chip(){ super(); this.backgroundColor=Paint.rgb(45,45,58); }
    public Chip(int x,int y,String text){ super(x,y,(int)(text.length()*9+32),30); this.text=text; this.backgroundColor=Paint.rgb(45,45,58); }
    public void setText(String t)       { this.text=t; }
    public void setSelected(boolean s)  { this.selected=s; }
    public boolean isSelected()         { return selected; }
    public void setCloseable(boolean c) { this.closeable=c; }
    public void setOnClick(Runnable r)  { this.onClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":          text=value; break;
            case "selected":      selected=parseBool(value); break;
            case "textColor":     textColor=Paint.parseColor(value); break;
            case "selectedColor": selectedColor=Paint.parseColor(value); break;
            case "closeable":     closeable=parseBool(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(selected?selectedColor:backgroundColor); canvas.drawRoundRect(rx,ry,width,height,height/2,height/2,bg);
        Paint border=new Paint(); border.setColor(borderColor); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,height/2,height/2,border);
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(text,rx+12,ry+(int)(height/2f+textSize/3f),tp);
        if(closeable){ Paint cp=new Paint(); cp.setColor(Paint.rgb(160,160,160)); cp.setTextSize(12); canvas.drawText("✕",rx+width-18,ry+(int)(height/2f+4f),cp); }
    }
}
JAVA
echo "✔ Chip.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/TabView.java" << 'JAVA'
package framework;
import java.util.*;
public class TabView extends View {
    private List<String> tabs=new ArrayList<>(); private int selected=0;
    private int activeColor=Paint.rgb(80,140,255); private int inactiveColor=Paint.rgb(60,60,75);
    private int textColor=Paint.rgb(220,220,220); private float textSize=14;
    private int indicatorColor=Paint.rgb(80,140,255); private Runnable onTabChanged;
    public TabView(){ super(); this.backgroundColor=Paint.rgb(28,28,38); }
    public TabView(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(28,28,38); }
    public void addTab(String label)       { tabs.add(label); }
    public int  getSelected()              { return selected; }
    public String getSelectedTab()         { return tabs.isEmpty()?"":tabs.get(selected); }
    public void setSelected(int i)         { if(i>=0&&i<tabs.size()) selected=i; }
    public void setOnTabChanged(Runnable r){ this.onTabChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "activeColor":    activeColor=Paint.parseColor(value); break;
            case "inactiveColor":  inactiveColor=Paint.parseColor(value); break;
            case "textColor":      textColor=Paint.parseColor(value); break;
            case "indicatorColor": indicatorColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        if(tabs.isEmpty()) return;
        int tw=width/tabs.size();
        for(int i=0;i<tabs.size();i++){
            int tx=rx+i*tw;
            if(i==selected){ Paint act=new Paint(); act.setColor(activeColor); canvas.drawRect(tx,ry,tw,height,act); }
            Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
            canvas.drawText(tabs.get(i),tx+tw/2-(int)(tabs.get(i).length()*textSize*0.28f),ry+(int)(height/2f+textSize/3f),tp);
            if(i==selected){ Paint ind=new Paint(); ind.setColor(indicatorColor); canvas.drawRect(tx,ry+height-3,tw,3,ind); }
        }
    }
}
JAVA
echo "✔ TabView.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Tooltip.java" << 'JAVA'
package framework;
public class Tooltip extends View {
    private String text=""; private int textColor=Paint.rgb(255,255,255); private float textSize=13;
    private int arrowDir=0; // 0=cima 1=baixo 2=esq 3=dir
    public Tooltip(){ super(); this.backgroundColor=Paint.rgb(30,30,45); }
    public Tooltip(int x,int y,String text){ super(x,y,(int)(text.length()*9+20),34); this.text=text; this.backgroundColor=Paint.rgb(30,30,45); }
    public void setText(String t)      { this.text=t; }
    public void setArrowDir(int d)     { this.arrowDir=d; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":      text=value; break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            case "arrowDir":  arrowDir=parseInt(value,arrowDir); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,6,6,bg);
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(text,rx+10,ry+(int)(height/2f+textSize/3f),tp);
    }
}
JAVA
echo "✔ Tooltip.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Snackbar.java" << 'JAVA'
package framework;
public class Snackbar {
    private String message; private String action; private Runnable onAction; private Window window;
    public static final int SHORT=3000, LONG=6000;
    private Snackbar(Window w,String msg){ this.window=w; this.message=msg; }
    public static Snackbar make(Window w,String msg){ return new Snackbar(w,msg); }
    public Snackbar setAction(String label,Runnable r){ this.action=label; this.onAction=r; return this; }
    public void show(){
        SnackView sv=new SnackView(message,action);
        sv.setPosition(16,window.getHeight()-70);
        sv.setSize(window.getWidth()-32,54);
        window.add(sv);
        window.render();
        try{ Thread.sleep(SHORT); }catch(Exception ignored){}
    }
    private static class SnackView extends View {
        private String text,action;
        public SnackView(String t,String a){ super(); this.text=t; this.action=a; this.backgroundColor=Paint.rgb(50,50,60); }
        @Override public void drawRelative(Canvas canvas,int wx,int wy){
            int rx=x-wx, ry=y-wy;
            Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
            Paint tp=new Paint(); tp.setColor(Paint.rgb(255,255,255)); tp.setTextSize(14);
            canvas.drawText(text,rx+16,ry+(int)(height/2f+5f),tp);
            if(action!=null){ Paint ap=new Paint(); ap.setColor(Paint.rgb(100,180,255)); ap.setTextSize(14); canvas.drawText(action,rx+width-action.length()*9-16,ry+(int)(height/2f+5f),ap); }
        }
    }
}
JAVA
echo "✔ Snackbar.java"

# ═══════════════════════════════════════════════════════════
# Atualiza LayoutInflater com TODOS os novos componentes
# ═══════════════════════════════════════════════════════════
cat > "$DEST/LayoutInflater.java" << 'JAVA'
package framework;
import java.io.*;
import java.util.*;
import javax.xml.parsers.*;
import org.w3c.dom.*;

public class LayoutInflater {
    public static class InflatedLayout {
        public int width=480, height=800, backgroundColor;
        public List<View> views=new ArrayList<>();
    }

    public static InflatedLayout inflate(String xmlPath) throws Exception {
        File f=new File(xmlPath);
        if(!f.exists()) throw new FileNotFoundException("Layout não encontrado: "+xmlPath);
        DocumentBuilderFactory dbf=DocumentBuilderFactory.newInstance();
        DocumentBuilder db=dbf.newDocumentBuilder();
        Document doc=db.parse(f);
        doc.getDocumentElement().normalize();
        Element root=doc.getDocumentElement();
        InflatedLayout result=new InflatedLayout();
        result.width=attrInt(root,"width",480);
        result.height=attrInt(root,"height",800);
        result.backgroundColor=Paint.parseColor(root.getAttribute("backgroundColor"));
        if(result.backgroundColor==0) result.backgroundColor=Paint.rgb(30,30,30);
        NodeList children=root.getChildNodes();
        for(int i=0;i<children.getLength();i++){
            Node node=children.item(i);
            if(node.getNodeType()!=Node.ELEMENT_NODE) continue;
            Element el=(Element)node;
            View view=createView(el.getTagName());
            if(view==null) continue;
            NamedNodeMap attrs=el.getAttributes();
            for(int j=0;j<attrs.getLength();j++){
                Attr attr=(Attr)attrs.item(j);
                view.applyAttr(attr.getName(),attr.getValue());
            }
            result.views.add(view);
        }
        return result;
    }

    public static void inflate(String xmlPath,Window window) throws Exception {
        InflatedLayout layout=inflate(xmlPath);
        window.setSize(layout.width,layout.height);
        window.setBackgroundColor(layout.backgroundColor);
        for(View v:layout.views) window.add(v);
    }

    private static View createView(String tag){
        switch(tag){
            // básicos
            case "View":                   return new View();
            case "TextView":               return new TextView();
            case "Button":                 return new Button();
            case "ImageView":              return new ImageView();
            case "ImageButton":            return new ImageButton();
            case "EditText":               return new EditText();
            case "AutoCompleteTextView":   return new AutoCompleteTextView();
            // seleção
            case "CheckBox":               return new CheckBox();
            case "RadioButton":            return new RadioButton();
            case "Switch":                 return new Switch();
            case "ToggleButton":           return new ToggleButton();
            // entrada numérica / tempo
            case "SeekBar":                return new SeekBar();
            case "NumberPicker":           return new NumberPicker();
            case "TimePicker":             return new TimePicker();
            case "DatePicker":             return new DatePicker();
            case "RatingBar":              return new RatingBar();
            // progresso
            case "ProgressBar":            return new ProgressBar();
            // listas e grades
            case "ListView":               return new ListView();
            case "GridView":               return new GridView();
            case "Spinner":                return new Spinner();
            // scroll
            case "ScrollView":             return new ScrollView();
            case "HorizontalScrollView":   return new HorizontalScrollView();
            // layout / decoração
            case "CardView":               return new CardView();
            case "CircleView":             return new CircleView();
            case "Divider":                return new Divider();
            case "Space":                  return new Space();
            case "Badge":                  return new Badge();
            case "Chip":                   return new Chip();
            // navegação
            case "TabView":                return new TabView();
            // tempo
            case "TextClock":              return new TextClock();
            // busca
            case "SearchView":             return new SearchView();
            // feedback
            case "Tooltip":                return new Tooltip();
            default:
                System.err.println("LayoutInflater: tag desconhecida <"+tag+">");
                return null;
        }
    }

    private static int attrInt(Element el,String name,int def){
        String v=el.getAttribute(name); if(v.isEmpty()) return def;
        try{ return Integer.parseInt(v.trim()); }catch(Exception e){ return def; }
    }
}
JAVA
echo "✔ LayoutInflater.java (atualizado)"

echo ""
echo "════════════════════════════════════════════════"
echo "✅  $(ls $DEST/*.java | wc -l) arquivos gerados em: $DEST"
ls "$DEST"/*.java | xargs -I{} basename {} | paste - - - - -
echo "════════════════════════════════════════════════"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/FloatingActionButton.java" << 'JAVA'
package framework;
public class FloatingActionButton extends View {
    private String icon="+"; private int iconColor=Paint.rgb(255,255,255);
    private float iconSize=24; private int elevation=6; private Runnable onClick;
    public FloatingActionButton(){ super(); this.backgroundColor=Paint.rgb(80,140,255); width=56; height=56; }
    public FloatingActionButton(int x,int y){ super(x,y,56,56); this.backgroundColor=Paint.rgb(80,140,255); }
    public void setIcon(String i)      { this.icon=i; }
    public void setIconColor(int c)    { this.iconColor=c; }
    public void setElevation(int e)    { this.elevation=e; }
    public void setOnClick(Runnable r) { this.onClick=r; }
    public void click()                { if(onClick!=null)onClick.run(); }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "icon":      icon=value; break;
            case "iconColor": iconColor=Paint.parseColor(value); break;
            case "iconSize":  iconSize=parseFloat(value,iconSize); break;
            case "elevation": elevation=parseInt(value,elevation); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int cx=x-wx+width/2, cy=y-wy+height/2, r=width/2;
        if(elevation>0){Paint sh=new Paint();sh.setColor(Paint.argb(70,0,0,0));canvas.drawCircle(cx+elevation/2,cy+elevation,r,sh);}
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawCircle(cx,cy,r,bg);
        Paint ip=new Paint(); ip.setColor(iconColor); ip.setTextSize(iconSize);
        canvas.drawText(icon,cx-(int)(iconSize*0.28f),cy+(int)(iconSize/3f),ip);
    }
}
JAVA
echo "✔ FloatingActionButton.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/AlertDialog.java" << 'JAVA'
package framework;
import java.util.*;
public class AlertDialog extends View {
    private String title=""; private String message=""; private String positiveText="OK";
    private String negativeText=""; private String neutralText="";
    private Runnable onPositive, onNegative, onNeutral;
    private int titleColor=Paint.rgb(255,255,255); private int messageColor=Paint.rgb(180,180,200);
    private int buttonColor=Paint.rgb(80,140,255);
    private boolean visible=false;

    public AlertDialog(){ super(); this.backgroundColor=Paint.rgb(38,38,52); width=320; height=200; }
    public AlertDialog(int x,int y){ super(x,y,320,200); this.backgroundColor=Paint.rgb(38,38,52); }

    public void setTitle(String t)           { this.title=t; }
    public void setMessage(String m)         { this.message=m; }
    public void setPositiveButton(String t,Runnable r){ positiveText=t; onPositive=r; }
    public void setNegativeButton(String t,Runnable r){ negativeText=t; onNegative=r; }
    public void setNeutralButton(String t,Runnable r) { neutralText=t;  onNeutral=r; }
    public void show()                       { visible=true; }
    public void dismiss()                    { visible=false; }
    public boolean isVisible()               { return visible; }

    @Override public void applyAttr(String name,String value){
        switch(name){
            case "title":        title=value; break;
            case "message":      message=value; break;
            case "positiveText": positiveText=value; break;
            case "negativeText": negativeText=value; break;
            case "buttonColor":  buttonColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        if(!visible) return;
        int rx=x-wx, ry=y-wy;
        // overlay escuro
        Paint overlay=new Paint(); overlay.setColor(Paint.argb(160,0,0,0));
        canvas.drawRect(0,0,480,800,overlay);
        // card
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,16,16,bg);
        // título
        Paint tp=new Paint(); tp.setColor(titleColor); tp.setTextSize(18);
        canvas.drawText(title, rx+20, ry+32, tp);
        // separador
        Paint div=new Paint(); div.setColor(Paint.rgb(55,55,70)); canvas.drawRect(rx,ry+44,width,1,div);
        // mensagem
        Paint mp=new Paint(); mp.setColor(messageColor); mp.setTextSize(14);
        canvas.drawText(message, rx+20, ry+70, mp);
        // botões
        int bx=rx+width-20, btnW=90, btnH=34;
        if(!positiveText.isEmpty()){
            Paint bp=new Paint(); bp.setColor(buttonColor); canvas.drawRoundRect(bx-btnW,ry+height-50,btnW,btnH,8,8,bp);
            Paint btp=new Paint(); btp.setColor(Paint.rgb(255,255,255)); btp.setTextSize(13);
            canvas.drawText(positiveText,bx-btnW+10,ry+height-28,btp);
            bx-=btnW+8;
        }
        if(!negativeText.isEmpty()){
            Paint bp=new Paint(); bp.setColor(Paint.rgb(80,80,100)); canvas.drawRoundRect(bx-btnW,ry+height-50,btnW,btnH,8,8,bp);
            Paint btp=new Paint(); btp.setColor(Paint.rgb(220,220,220)); btp.setTextSize(13);
            canvas.drawText(negativeText,bx-btnW+10,ry+height-28,btp);
        }
    }
}
JAVA
echo "✔ AlertDialog.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/BottomNavigationBar.java" << 'JAVA'
package framework;
import java.util.*;
public class BottomNavigationBar extends View {
    public static class NavItem { String icon; String label; public NavItem(String i,String l){icon=i;label=l;} }
    private List<NavItem> items=new ArrayList<>(); private int selected=0;
    private int activeColor=Paint.rgb(80,140,255); private int inactiveColor=Paint.rgb(120,120,140);
    private float labelSize=11; private Runnable onChanged;
    public BottomNavigationBar(){ super(); this.backgroundColor=Paint.rgb(22,22,32); }
    public BottomNavigationBar(int x,int y,int w){ super(x,y,w,60); this.backgroundColor=Paint.rgb(22,22,32); }
    public void addItem(String icon,String label)  { items.add(new NavItem(icon,label)); }
    public int  getSelected()                      { return selected; }
    public void setSelected(int i)                 { if(i>=0&&i<items.size()) selected=i; }
    public void setActiveColor(int c)              { this.activeColor=c; }
    public void setOnChanged(Runnable r)            { this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "activeColor":   activeColor=Paint.parseColor(value); break;
            case "inactiveColor": inactiveColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        // fundo + linha superior
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        Paint line=new Paint(); line.setColor(Paint.rgb(45,45,60)); canvas.drawRect(rx,ry,width,1,line);
        if(items.isEmpty()) return;
        int iw=width/items.size();
        for(int i=0;i<items.size();i++){
            int ix=rx+i*iw; NavItem item=items.get(i);
            boolean active=i==selected;
            // indicador ativo
            if(active){ Paint ind=new Paint(); ind.setColor(activeColor); canvas.drawRect(ix+iw/2-16,ry,32,3,ind); }
            // ícone
            Paint ip=new Paint(); ip.setColor(active?activeColor:inactiveColor); ip.setTextSize(20);
            canvas.drawText(item.icon, ix+iw/2-10, ry+26, ip);
            // label
            Paint lp=new Paint(); lp.setColor(active?activeColor:inactiveColor); lp.setTextSize(labelSize);
            canvas.drawText(item.label, ix+iw/2-(int)(item.label.length()*labelSize*0.28f), ry+46, lp);
        }
    }
}
JAVA
echo "✔ BottomNavigationBar.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/NavigationDrawer.java" << 'JAVA'
package framework;
import java.util.*;
public class NavigationDrawer extends View {
    private String header=""; private String subtitle=""; private List<String> menuItems=new ArrayList<>();
    private int selected=-1; private int headerBg=Paint.rgb(30,60,120);
    private int itemTextColor=Paint.rgb(220,220,220); private int selectedItemColor=Paint.rgb(40,80,160);
    private int itemHeight=48; private Runnable onItemClick;
    public NavigationDrawer(){ super(); this.backgroundColor=Paint.rgb(22,22,32); width=280; }
    public NavigationDrawer(int y,int h){ super(0,y,280,h); this.backgroundColor=Paint.rgb(22,22,32); }
    public void setHeader(String h)        { this.header=h; }
    public void setSubtitle(String s)      { this.subtitle=s; }
    public void addMenuItem(String item)   { menuItems.add(item); }
    public int  getSelected()              { return selected; }
    public void setSelected(int i)         { selected=i; }
    public void setOnItemClick(Runnable r) { this.onItemClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "header":    header=value; break;
            case "subtitle":  subtitle=value; break;
            case "headerBg":  headerBg=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        // header
        int hh=100;
        Paint hbg=new Paint(); hbg.setColor(headerBg); canvas.drawRect(rx,ry,width,hh,hbg);
        Paint ht=new Paint(); ht.setColor(Paint.rgb(255,255,255)); ht.setTextSize(18);
        canvas.drawText(header,rx+16,ry+60,ht);
        if(!subtitle.isEmpty()){ Paint st=new Paint(); st.setColor(Paint.rgb(180,200,230)); st.setTextSize(13); canvas.drawText(subtitle,rx+16,ry+82,st); }
        // itens
        for(int i=0;i<menuItems.size();i++){
            int iy=ry+hh+i*itemHeight;
            if(i==selected){ Paint sel=new Paint(); sel.setColor(selectedItemColor); canvas.drawRect(rx,iy,width,itemHeight,sel); }
            Paint tp=new Paint(); tp.setColor(itemTextColor); tp.setTextSize(15);
            canvas.drawText(menuItems.get(i),rx+20,iy+(int)(itemHeight/2f+5f),tp);
            Paint div=new Paint(); div.setColor(Paint.rgb(40,40,55)); canvas.drawRect(rx,iy+itemHeight-1,width,1,div);
        }
    }
}
JAVA
echo "✔ NavigationDrawer.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Toolbar.java" << 'JAVA'
package framework;
import java.util.*;
public class Toolbar extends View {
    private String title=""; private String subtitle=""; private boolean showBack=false;
    private List<String> actionIcons=new ArrayList<>();
    private int titleColor=Paint.rgb(255,255,255); private int subtitleColor=Paint.rgb(180,200,220);
    private int iconColor=Paint.rgb(255,255,255); private Runnable onBackClick;
    public Toolbar(){ super(); this.backgroundColor=Paint.rgb(28,45,100); height=56; }
    public Toolbar(int x,int y,int w){ super(x,y,w,56); this.backgroundColor=Paint.rgb(28,45,100); }
    public void setTitle(String t)         { this.title=t; }
    public void setSubtitle(String s)      { this.subtitle=s; }
    public void setShowBack(boolean b)     { this.showBack=b; }
    public void addAction(String icon)     { actionIcons.add(icon); }
    public void setOnBackClick(Runnable r) { this.onBackClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "title":       title=value; break;
            case "subtitle":    subtitle=value; break;
            case "showBack":    showBack=parseBool(value); break;
            case "titleColor":  titleColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        // sombra inferior
        Paint shadow=new Paint(); shadow.setColor(Paint.argb(60,0,0,0)); canvas.drawRect(rx,ry+height,width,3,shadow);
        int tx=rx+16;
        if(showBack){
            Paint bp=new Paint(); bp.setColor(iconColor); bp.setTextSize(22);
            canvas.drawText("←",rx+8,ry+36,bp); tx=rx+48;
        }
        Paint tp=new Paint(); tp.setColor(titleColor); tp.setTextSize(18);
        canvas.drawText(title,tx,ry+(subtitle.isEmpty()?36:26),tp);
        if(!subtitle.isEmpty()){
            Paint sp=new Paint(); sp.setColor(subtitleColor); sp.setTextSize(12);
            canvas.drawText(subtitle,tx,ry+44,sp);
        }
        // ações
        int ax=rx+width-8;
        for(int i=actionIcons.size()-1;i>=0;i--){
            ax-=40;
            Paint ap=new Paint(); ap.setColor(iconColor); ap.setTextSize(20);
            canvas.drawText(actionIcons.get(i),ax,ry+36,ap);
        }
    }
}
JAVA
echo "✔ Toolbar.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/PopupMenu.java" << 'JAVA'
package framework;
import java.util.*;
public class PopupMenu extends View {
    private List<String> items=new ArrayList<>(); private int hovered=-1;
    private int itemHeight=40; private int textColor=Paint.rgb(220,220,220);
    private float textSize=14; private int dividerColor=Paint.rgb(50,50,65);
    private int hoverColor=Paint.rgb(40,80,140); private Runnable onItemClick;
    private int selectedIndex=-1;
    public PopupMenu(){ super(); this.backgroundColor=Paint.rgb(35,35,48); width=180; }
    public PopupMenu(int x,int y){ super(x,y,180,0); this.backgroundColor=Paint.rgb(35,35,48); }
    public void addItem(String item)       { items.add(item); height=items.size()*itemHeight+8; }
    public void clearItems()               { items.clear(); height=0; }
    public int  getSelectedIndex()         { return selectedIndex; }
    public String getSelectedItem()        { return selectedIndex>=0?items.get(selectedIndex):""; }
    public void setOnItemClick(Runnable r) { this.onItemClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "textColor":    textColor=Paint.parseColor(value); break;
            case "textSize":     textSize=parseFloat(value,textSize); break;
            case "itemHeight":   itemHeight=parseInt(value,itemHeight); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        // sombra
        Paint shadow=new Paint(); shadow.setColor(Paint.argb(80,0,0,0)); canvas.drawRoundRect(rx+4,ry+4,width,height,8,8,shadow);
        // fundo
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
        for(int i=0;i<items.size();i++){
            int iy=ry+4+i*itemHeight;
            if(i==hovered){ Paint hov=new Paint(); hov.setColor(hoverColor); canvas.drawRect(rx+2,iy,width-4,itemHeight,hov); }
            Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
            canvas.drawText(items.get(i),rx+16,iy+(int)(itemHeight/2f+textSize/3f),tp);
            if(i<items.size()-1){ Paint div=new Paint(); div.setColor(dividerColor); canvas.drawRect(rx+8,iy+itemHeight-1,width-16,1,div); }
        }
    }
}
JAVA
echo "✔ PopupMenu.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/BottomSheet.java" << 'JAVA'
package framework;
import java.util.*;
public class BottomSheet extends View {
    private String title=""; private List<String> items=new ArrayList<>();
    private int titleColor=Paint.rgb(255,255,255); private int itemTextColor=Paint.rgb(220,220,220);
    private int itemHeight=52; private int handleColor=Paint.rgb(80,80,100);
    private boolean visible=false; private Runnable onItemClick; private int clickedIndex=-1;
    public BottomSheet(){ super(); this.backgroundColor=Paint.rgb(28,28,40); }
    public BottomSheet(int screenW,int screenH){ super(0,screenH/2,screenW,screenH/2); this.backgroundColor=Paint.rgb(28,28,40); }
    public void setTitle(String t)        { this.title=t; }
    public void addItem(String item)      { items.add(item); height=80+items.size()*itemHeight; }
    public void show()                    { visible=true; }
    public void dismiss()                 { visible=false; }
    public boolean isVisible()            { return visible; }
    public int getClickedIndex()          { return clickedIndex; }
    public void setOnItemClick(Runnable r){ this.onItemClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "title":      title=value; break;
            case "titleColor": titleColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        if(!visible) return;
        int rx=x-wx, ry=y-wy;
        Paint overlay=new Paint(); overlay.setColor(Paint.argb(140,0,0,0)); canvas.drawRect(0,0,480,ry,overlay);
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,20,20,bg);
        // handle
        Paint handle=new Paint(); handle.setColor(handleColor); canvas.drawRoundRect(rx+width/2-20,ry+10,40,4,2,2,handle);
        // título
        if(!title.isEmpty()){ Paint tp=new Paint(); tp.setColor(titleColor); tp.setTextSize(16); canvas.drawText(title,rx+20,ry+46,tp); }
        // itens
        for(int i=0;i<items.size();i++){
            int iy=ry+64+i*itemHeight;
            Paint div=new Paint(); div.setColor(Paint.rgb(40,40,55)); canvas.drawRect(rx,iy-1,width,1,div);
            Paint ip=new Paint(); ip.setColor(itemTextColor); ip.setTextSize(15);
            canvas.drawText(items.get(i),rx+20,iy+(int)(itemHeight/2f+5f),ip);
        }
    }
}
JAVA
echo "✔ BottomSheet.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/ViewPager.java" << 'JAVA'
package framework;
import java.util.*;
public class ViewPager extends View {
    private List<String> pageTitles=new ArrayList<>(); private int currentPage=0;
    private int indicatorColor=Paint.rgb(80,140,255); private int inactiveColor=Paint.rgb(60,60,80);
    private int titleColor=Paint.rgb(220,220,220); private Runnable onPageChanged;
    public ViewPager(){ super(); this.backgroundColor=Paint.rgb(25,25,35); }
    public ViewPager(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(25,25,35); }
    public void addPage(String title)       { pageTitles.add(title); }
    public int  getCurrentPage()            { return currentPage; }
    public void setPage(int p)              { if(p>=0&&p<pageTitles.size()) currentPage=p; }
    public void nextPage()                  { if(currentPage<pageTitles.size()-1){ currentPage++; if(onPageChanged!=null)onPageChanged.run(); } }
    public void prevPage()                  { if(currentPage>0){ currentPage--; if(onPageChanged!=null)onPageChanged.run(); } }
    public void setOnPageChanged(Runnable r){ this.onPageChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "indicatorColor": indicatorColor=Paint.parseColor(value); break;
            case "currentPage":    currentPage=parseInt(value,currentPage); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        // área de conteúdo (placeholder)
        Paint area=new Paint(); area.setColor(Paint.rgb(35,35,48)); canvas.drawRect(rx,ry,width,height-30,area);
        if(!pageTitles.isEmpty()){
            Paint tp=new Paint(); tp.setColor(titleColor); tp.setTextSize(16);
            String title=pageTitles.get(currentPage);
            canvas.drawText("Página: "+title, rx+20, ry+height/2, tp);
        }
        // indicadores
        if(!pageTitles.isEmpty()){
            int total=pageTitles.size(), dotR=5, spacing=16;
            int startX=rx+width/2-(total*spacing)/2;
            for(int i=0;i<total;i++){
                Paint dp=new Paint(); dp.setColor(i==currentPage?indicatorColor:inactiveColor);
                canvas.drawCircle(startX+i*spacing,ry+height-12,i==currentPage?dotR:dotR-2,dp);
            }
        }
    }
}
JAVA
echo "✔ ViewPager.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/LinearLayout.java" << 'JAVA'
package framework;
import java.util.*;
public class LinearLayout extends View {
    private List<View> children=new ArrayList<>();
    private boolean horizontal=false; private int gap=0; private int padding=0;
    public LinearLayout(){ super(); backgroundColor=Paint.argb(0,0,0,0); }
    public LinearLayout(int x,int y,int w,int h){ super(x,y,w,h); backgroundColor=Paint.argb(0,0,0,0); }
    public void addChild(View v)         { children.add(v); layoutChildren(); }
    public void setHorizontal(boolean h) { this.horizontal=h; layoutChildren(); }
    public void setGap(int g)            { this.gap=g; layoutChildren(); }
    public void setPadding(int p)        { this.padding=p; layoutChildren(); }
    private void layoutChildren(){
        int cur=padding;
        for(View v:children){
            if(horizontal){ v.setPosition(x+cur,y+padding); cur+=v.getWidth()+gap; }
            else           { v.setPosition(x+padding,y+cur); cur+=v.getHeight()+gap; }
        }
    }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "horizontal": horizontal=parseBool(value); break;
            case "gap":        gap=parseInt(value,gap); break;
            case "padding":    padding=parseInt(value,padding); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        for(View v:children) v.drawRelative(canvas,wx,wy);
    }
}
JAVA
echo "✔ LinearLayout.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/FrameLayout.java" << 'JAVA'
package framework;
import java.util.*;
public class FrameLayout extends View {
    private List<View> children=new ArrayList<>();
    public FrameLayout(){ super(); backgroundColor=Paint.argb(0,0,0,0); }
    public FrameLayout(int x,int y,int w,int h){ super(x,y,w,h); backgroundColor=Paint.argb(0,0,0,0); }
    public void addChild(View v)  { children.add(v); }
    public void removeChild(View v){ children.remove(v); }
    @Override public void applyAttr(String name,String value){ super.applyAttr(name,value); }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        for(View v:children) v.drawRelative(canvas,wx,wy);
    }
}
JAVA
echo "✔ FrameLayout.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/StatusBar.java" << 'JAVA'
package framework;
import java.util.*;
public class StatusBar extends View {
    private String time="12:00"; private int battery=80; private boolean wifi=true;
    private boolean signal=true; private int textColor=Paint.rgb(255,255,255);
    public StatusBar(){ super(); this.backgroundColor=Paint.rgb(15,15,22); height=28; }
    public StatusBar(int screenW){ super(0,0,screenW,28); this.backgroundColor=Paint.rgb(15,15,22); }
    public void setTime(String t)    { this.time=t; }
    public void setBattery(int b)    { this.battery=Math.max(0,Math.min(100,b)); }
    public void setWifi(boolean w)   { this.wifi=w; }
    public void setSignal(boolean s) { this.signal=s; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "time":      time=value; break;
            case "battery":   battery=parseInt(value,battery); break;
            case "wifi":      wifi=parseBool(value); break;
            case "signal":    signal=parseBool(value); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        // hora no centro
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(12);
        canvas.drawText(time, rx+width/2-(int)(time.length()*6.5f), ry+19, tp);
        // ícones direita
        int ix=rx+width-8;
        // bateria
        String bat=battery+"%";
        canvas.drawText(bat, ix-(int)(bat.length()*7f), ry+19, tp); ix-=(int)(bat.length()*7f)+4;
        if(wifi)   { canvas.drawText("▲", ix-16, ry+19, tp); ix-=20; }
        if(signal) { canvas.drawText("▐", ix-14, ry+19, tp); ix-=18; }
    }
}
JAVA
echo "✔ StatusBar.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/Accordion.java" << 'JAVA'
package framework;
import java.util.*;
public class Accordion extends View {
    public static class AccordionItem { String title; String content; boolean expanded=false; }
    private List<AccordionItem> items=new ArrayList<>();
    private int headerColor=Paint.rgb(38,38,55); private int contentColor=Paint.rgb(28,28,42);
    private int textColor=Paint.rgb(220,220,220); private int headerH=44; private int contentH=80;
    public Accordion(){ super(); this.backgroundColor=Paint.rgb(28,28,40); }
    public Accordion(int x,int y,int w){ super(x,y,w,0); this.backgroundColor=Paint.rgb(28,28,40); }
    public void addItem(String title,String content){
        AccordionItem it=new AccordionItem(); it.title=title; it.content=content;
        items.add(it); recalcHeight();
    }
    public void toggle(int i){ if(i>=0&&i<items.size()){ items.get(i).expanded=!items.get(i).expanded; recalcHeight(); } }
    private void recalcHeight(){ int h=0; for(AccordionItem it:items){ h+=headerH; if(it.expanded) h+=contentH; } height=h; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "headerColor":  headerColor=Paint.parseColor(value); break;
            case "contentColor": contentColor=Paint.parseColor(value); break;
            case "textColor":    textColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy, cy=ry;
        for(AccordionItem it:items){
            Paint hbg=new Paint(); hbg.setColor(headerColor); canvas.drawRect(rx,cy,width,headerH,hbg);
            Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(14);
            canvas.drawText((it.expanded?"▼ ":"▶ ")+it.title, rx+14, cy+(int)(headerH/2f+5f), tp);
            Paint div=new Paint(); div.setColor(Paint.rgb(50,50,68)); canvas.drawRect(rx,cy+headerH-1,width,1,div);
            cy+=headerH;
            if(it.expanded){
                Paint cbg=new Paint(); cbg.setColor(contentColor); canvas.drawRect(rx,cy,width,contentH,cbg);
                Paint ct=new Paint(); ct.setColor(Paint.rgb(180,180,200)); ct.setTextSize(13);
                canvas.drawText(it.content,rx+20,cy+(int)(contentH/2f+5f),ct);
                cy+=contentH;
            }
        }
    }
}
JAVA
echo "✔ Accordion.java"

# ═══════════════════════════════════════════════════════════
# Atualizar LayoutInflater final com TODOS os componentes
# ═══════════════════════════════════════════════════════════
cat > "$DEST/LayoutInflater.java" << 'JAVA'
package framework;
import java.io.*;
import java.util.*;
import javax.xml.parsers.*;
import org.w3c.dom.*;

public class LayoutInflater {
    public static class InflatedLayout {
        public int width=480, height=800, backgroundColor;
        public List<View> views=new ArrayList<>();
    }

    public static InflatedLayout inflate(String xmlPath) throws Exception {
        File f=new File(xmlPath);
        if(!f.exists()) throw new FileNotFoundException("Layout não encontrado: "+xmlPath);
        DocumentBuilderFactory dbf=DocumentBuilderFactory.newInstance();
        DocumentBuilder db=dbf.newDocumentBuilder();
        Document doc=db.parse(f);
        doc.getDocumentElement().normalize();
        Element root=doc.getDocumentElement();
        InflatedLayout result=new InflatedLayout();
        result.width=attrInt(root,"width",480);
        result.height=attrInt(root,"height",800);
        result.backgroundColor=Paint.parseColor(root.getAttribute("backgroundColor"));
        if(result.backgroundColor==0) result.backgroundColor=Paint.rgb(30,30,30);
        NodeList children=root.getChildNodes();
        for(int i=0;i<children.getLength();i++){
            Node node=children.item(i);
            if(node.getNodeType()!=Node.ELEMENT_NODE) continue;
            Element el=(Element)node;
            View view=createView(el.getTagName());
            if(view==null) continue;
            NamedNodeMap attrs=el.getAttributes();
            for(int j=0;j<attrs.getLength();j++){
                Attr attr=(Attr)attrs.item(j);
                view.applyAttr(attr.getName(),attr.getValue());
            }
            result.views.add(view);
        }
        return result;
    }

    public static void inflate(String xmlPath,Window window) throws Exception {
        InflatedLayout layout=inflate(xmlPath);
        window.setSize(layout.width,layout.height);
        window.setBackgroundColor(layout.backgroundColor);
        for(View v:layout.views) window.add(v);
    }

    private static View createView(String tag){
        switch(tag){
            // básicos
            case "View":                 return new View();
            case "TextView":             return new TextView();
            case "Button":               return new Button();
            case "ImageView":            return new ImageView();
            case "ImageButton":          return new ImageButton();
            case "EditText":             return new EditText();
            case "AutoCompleteTextView": return new AutoCompleteTextView();
            // seleção
            case "CheckBox":             return new CheckBox();
            case "RadioButton":          return new RadioButton();
            case "Switch":               return new Switch();
            case "ToggleButton":         return new ToggleButton();
            // entrada numérica / tempo
            case "SeekBar":              return new SeekBar();
            case "NumberPicker":         return new NumberPicker();
            case "TimePicker":           return new TimePicker();
            case "DatePicker":           return new DatePicker();
            case "RatingBar":            return new RatingBar();
            // progresso
            case "ProgressBar":          return new ProgressBar();
            // listas e grades
            case "ListView":             return new ListView();
            case "GridView":             return new GridView();
            case "Spinner":              return new Spinner();
            // scroll
            case "ScrollView":           return new ScrollView();
            case "HorizontalScrollView": return new HorizontalScrollView();
            // layouts
            case "LinearLayout":         return new LinearLayout();
            case "FrameLayout":          return new FrameLayout();
            // cards / decoração
            case "CardView":             return new CardView();
            case "CircleView":           return new CircleView();
            case "Divider":              return new Divider();
            case "Space":                return new Space();
            case "Badge":                return new Badge();
            case "Chip":                 return new Chip();
            // navegação
            case "TabView":              return new TabView();
            case "Toolbar":              return new Toolbar();
            case "BottomNavigationBar":  return new BottomNavigationBar();
            case "NavigationDrawer":     return new NavigationDrawer();
            case "ViewPager":            return new ViewPager();
            case "StatusBar":            return new StatusBar();
            // dialogs / overlays
            case "AlertDialog":          return new AlertDialog();
            case "BottomSheet":          return new BottomSheet();
            case "PopupMenu":            return new PopupMenu();
            case "Tooltip":              return new Tooltip();
            // tempo / relógio
            case "TextClock":            return new TextClock();
            // busca
            case "SearchView":           return new SearchView();
            // ações flutuantes
            case "FloatingActionButton": return new FloatingActionButton();
            // conteúdo expansível
            case "Accordion":            return new Accordion();
            default:
                System.err.println("LayoutInflater: tag desconhecida <"+tag+">");
                return null;
        }
    }

    private static int attrInt(Element el,String name,int def){
        String v=el.getAttribute(name); if(v.isEmpty()) return def;
        try{ return Integer.parseInt(v.trim()); }catch(Exception e){ return def; }
    }
}
JAVA
echo "✔ LayoutInflater.java (final)"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/MotionEvent.java" << 'JAVA'
package framework;
public class MotionEvent {
    public static final int ACTION_DOWN  = 0;
    public static final int ACTION_UP    = 1;
    public static final int ACTION_MOVE  = 2;
    public static final int ACTION_CANCEL= 3;

    private int action, x, y, rawX, rawY;
    private long downTime, eventTime;

    public MotionEvent(int action, int x, int y){
        this.action=action; this.x=x; this.y=y;
        this.rawX=x; this.rawY=y;
        this.eventTime=System.currentTimeMillis();
        if(action==ACTION_DOWN) this.downTime=this.eventTime;
    }

    public int   getAction()    { return action; }
    public int   getX()         { return x; }
    public int   getY()         { return y; }
    public int   getRawX()      { return rawX; }
    public int   getRawY()      { return rawY; }
    public long  getDownTime()  { return downTime; }
    public long  getEventTime() { return eventTime; }

    public boolean isDown()   { return action==ACTION_DOWN; }
    public boolean isUp()     { return action==ACTION_UP; }
    public boolean isMove()   { return action==ACTION_MOVE; }

    @Override public String toString(){
        String[] names={"DOWN","UP","MOVE","CANCEL"};
        return "MotionEvent("+names[Math.min(action,3)]+" x="+x+" y="+y+")";
    }
}
JAVA
echo "✔ MotionEvent.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/OnClickListener.java" << 'JAVA'
package framework;
public interface OnClickListener {
    void onClick(View v);
}
JAVA
echo "✔ OnClickListener.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/OnTouchListener.java" << 'JAVA'
package framework;
public interface OnTouchListener {
    /** Retorna true para consumir o evento (não propaga) */
    boolean onTouch(View v, MotionEvent event);
}
JAVA
echo "✔ OnTouchListener.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/OnLongClickListener.java" << 'JAVA'
package framework;
public interface OnLongClickListener {
    /** Retorna true para consumir */
    boolean onLongClick(View v);
}
JAVA
echo "✔ OnLongClickListener.java"

# ═══════════════════════════════════════════════════════════
cat > "$DEST/OnChangeListener.java" << 'JAVA'
package framework;
public interface OnChangeListener<T> {
    void onChange(View v, T oldValue, T newValue);
}
JAVA
echo "✔ OnChangeListener.java"


# ═══════════════════════════════════════════════════════════
# View.java — reescrito com sistema de eventos
# ═══════════════════════════════════════════════════════════
cat > "$DEST/View.java" << 'JAVA'
package framework;
public class View {
    // ── geometria ──────────────────────────────────────────
    protected int x,y,width,height;
    protected int backgroundColor;
    protected String id="";

    // ── estado ─────────────────────────────────────────────
    protected boolean enabled=true;
    protected boolean visible=true;
    protected boolean pressed=false;
    protected boolean focused=false;
    protected float alpha=1.0f;

    // ── listeners ──────────────────────────────────────────
    private OnClickListener     onClickListener;
    private OnLongClickListener onLongClickListener;
    private OnTouchListener     onTouchListener;

    // ── touch state interno ────────────────────────────────
    private long    pressStartTime=0;
    private boolean longClickFired=false;
    private static final long LONG_CLICK_MS = 500;

    // ── construtores ───────────────────────────────────────
    public View(int x,int y,int w,int h){
        this.x=x; this.y=y; this.width=w; this.height=h;
        this.backgroundColor=Paint.argb(0,0,0,0);
    }
    public View(){ this(0,0,0,0); }

    // ── getters/setters ────────────────────────────────────
    public void setId(String id)              { this.id=id; }
    public String getId()                     { return id; }
    public void setPosition(int x,int y)      { this.x=x; this.y=y; }
    public void setSize(int w,int h)          { this.width=w; this.height=h; }
    public void setBackgroundColor(int c)     { this.backgroundColor=c; }
    public void setEnabled(boolean e)         { this.enabled=e; }
    public void setVisible(boolean v)         { this.visible=v; }
    public void setAlpha(float a)             { this.alpha=Math.max(0,Math.min(1,a)); }
    public int   getX()                       { return x; }
    public int   getY()                       { return y; }
    public int   getWidth()                   { return width; }
    public int   getHeight()                  { return height; }
    public boolean isEnabled()                { return enabled; }
    public boolean isVisible()                { return visible; }
    public boolean isPressed()                { return pressed; }
    public boolean isFocused()                { return focused; }

    // ── listeners ──────────────────────────────────────────
    public void setOnClickListener(OnClickListener l)         { this.onClickListener=l; }
    public void setOnLongClickListener(OnLongClickListener l) { this.onLongClickListener=l; }
    public void setOnTouchListener(OnTouchListener l)         { this.onTouchListener=l; }

    // ── hit test ───────────────────────────────────────────
    public boolean contains(int px, int py){
        return px>=x && px<=x+width && py>=y && py<=y+height;
    }

    // ── despacho de eventos ────────────────────────────────
    public boolean dispatchTouchEvent(MotionEvent event){
        if(!enabled || !visible) return false;
        // listener externo tem prioridade
        if(onTouchListener!=null && onTouchListener.onTouch(this,event)) return true;
        return onTouchEvent(event);
    }

    public boolean onTouchEvent(MotionEvent event){
        switch(event.getAction()){
            case MotionEvent.ACTION_DOWN:
                pressed=true;
                pressStartTime=event.getEventTime();
                longClickFired=false;
                return true;

            case MotionEvent.ACTION_MOVE:
                // cancela press se saiu do bounds
                if(!contains(event.getX(), event.getY())) pressed=false;
                // long click por tempo
                if(pressed && !longClickFired){
                    long held=System.currentTimeMillis()-pressStartTime;
                    if(held>=LONG_CLICK_MS){
                        longClickFired=true;
                        if(onLongClickListener!=null) onLongClickListener.onLongClick(this);
                    }
                }
                return true;

            case MotionEvent.ACTION_UP:
                if(pressed && contains(event.getX(), event.getY())){
                    if(!longClickFired && onClickListener!=null) onClickListener.onClick(this);
                }
                pressed=false;
                longClickFired=false;
                return true;

            case MotionEvent.ACTION_CANCEL:
                pressed=false;
                longClickFired=false;
                return true;
        }
        return false;
    }

    public void performClick(){
        if(onClickListener!=null) onClickListener.onClick(this);
    }

    // ── draw ───────────────────────────────────────────────
    public void draw(Canvas canvas){
        if(!visible) return;
        if((backgroundColor>>24&0xFF)>0){
            Paint p=new Paint(); p.setColor(backgroundColor); canvas.drawRect(x,y,width,height,p);
        }
    }

    public void drawRelative(Canvas canvas, int wx, int wy){
        if(!visible) return;
        int rx=x-wx, ry=y-wy;
        if((backgroundColor>>24&0xFF)>0){
            Paint p=new Paint(); p.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,p);
        }
    }

    // ── XML attrs ──────────────────────────────────────────
    public void applyAttr(String name, String value){
        switch(name){
            case "x":               x=parseInt(value,x); break;
            case "y":               y=parseInt(value,y); break;
            case "width":           width=parseInt(value,width); break;
            case "height":          height=parseInt(value,height); break;
            case "id":              id=value; break;
            case "backgroundColor": backgroundColor=Paint.parseColor(value); break;
            case "enabled":         enabled=parseBool(value); break;
            case "visible":         visible=parseBool(value); break;
            case "alpha":           alpha=parseFloat(value,alpha); break;
        }
    }

    // ── helpers ────────────────────────────────────────────
    protected int     parseInt(String v,int def)  { try{return Integer.parseInt(v.trim());}catch(Exception e){return def;} }
    protected float   parseFloat(String v,float d){ try{return Float.parseFloat(v.trim());}catch(Exception e){return d;} }
    protected boolean parseBool(String v)          { return "true".equalsIgnoreCase(v.trim()); }
}
JAVA
echo "✔ View.java (com eventos)"


# ═══════════════════════════════════════════════════════════
# Window.java — reescrito com event loop e despacho
# ═══════════════════════════════════════════════════════════
cat > "$DEST/Window.java" << 'JAVA'
package framework;
import java.util.*;
public class Window {
    private int x=0,y=0,width=480,height=800,zOrder=0;
    private int backgroundColor=Paint.rgb(30,30,30);
    private List<View> views=new ArrayList<>();
    private DDSClient dds=new DDSClient();
    private boolean running=false;
    private View focusedView=null;
    private View pressedView=null;

    // ── construtores ───────────────────────────────────────
    public Window(int x,int y,int w,int h){ this.x=x;this.y=y;this.width=w;this.height=h; }
    public Window(){}

    // ── configuração ───────────────────────────────────────
    public void setZOrder(int z)          { this.zOrder=z; }
    public void setBackgroundColor(int c) { this.backgroundColor=c; }
    public void setSize(int w,int h)      { this.width=w; this.height=h; }
    public int  getWidth()                { return width; }
    public int  getHeight()               { return height; }

    // ── views ──────────────────────────────────────────────
    public void add(View v)        { views.add(v); }
    public void removeView(View v) { views.remove(v); }
    public void clearViews()       { views.clear(); }

    public View findViewById(String id){
        for(View v:views) if(id.equals(v.getId())) return v;
        return null;
    }

    public void setContentView(String xmlPath){
        views.clear();
        try{ LayoutInflater.inflate(xmlPath,this); }
        catch(Exception e){ System.err.println("setContentView: "+e.getMessage()); }
    }

    // ── lifecycle ──────────────────────────────────────────
    public void onCreate() {}
    public void onResume() {}
    public void onPause()  {}
    public void onDestroy(){ running=false; }

    // ── event loop principal ───────────────────────────────
    public void show(){
        if(!dds.connect()){ System.err.println("Window: falhou conexão DDS"); return; }
        running=true;
        onCreate();
        onResume();
        render();
        // loop: recebe eventos via DDS e redesenha
        while(running){
            int[] event=dds.pollEvent(); // retorna [type, x, y] ou null
            if(event!=null){
                MotionEvent me=new MotionEvent(event[0], event[1]+x, event[2]+y);
                dispatchTouchEvent(me);
                render();
            }
            try{ Thread.sleep(16); }catch(Exception ignored){} // ~60fps
        }
        onPause();
        onDestroy();
        dds.disconnect();
    }

    // ── despacho de toque ──────────────────────────────────
    public void dispatchTouchEvent(MotionEvent event){
        int ex=event.getX(), ey=event.getY();

        if(event.isDown()){
            // encontra a view mais ao topo que contém o ponto
            pressedView=null;
            for(int i=views.size()-1;i>=0;i--){
                View v=views.get(i);
                if(v.isVisible() && v.isEnabled() && v.contains(ex,ey)){
                    pressedView=v;
                    break;
                }
            }
            if(pressedView!=null){
                setFocus(pressedView);
                pressedView.dispatchTouchEvent(event);
            }
        } else if(event.isMove()){
            if(pressedView!=null) pressedView.dispatchTouchEvent(event);
        } else if(event.isUp()){
            if(pressedView!=null){
                pressedView.dispatchTouchEvent(event);
                pressedView=null;
            }
        }
    }

    // ── foco ───────────────────────────────────────────────
    public void setFocus(View v){
        if(focusedView!=null && focusedView!=v){
            focusedView.focused=false;
        }
        focusedView=v;
        if(v!=null) v.focused=true;
    }

    // ── render ─────────────────────────────────────────────
    public void render(){
        Canvas canvas=new Canvas(width,height);
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(0,0,width,height,bg);
        for(View v:views) v.drawRelative(canvas,x,y);
        dds.sendFrame(x,y,zOrder,width,height,canvas.getPixels());
        canvas.dispose();
    }

    public void stop(){ running=false; }
}
JAVA
echo "✔ Window.java (com event loop)"


echo ""
echo "════════════════════════════════════════════════"
echo "✅  $(ls $DEST/*.java | wc -l) arquivos em: $DEST"
ls "$DEST"/*.java | xargs -I{} basename {} | paste - - - - -
echo "════════════════════════════════════════════════"
