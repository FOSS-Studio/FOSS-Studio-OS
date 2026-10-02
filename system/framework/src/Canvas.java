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
