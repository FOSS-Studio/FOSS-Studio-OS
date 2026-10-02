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
