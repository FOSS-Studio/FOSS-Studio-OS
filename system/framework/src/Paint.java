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
