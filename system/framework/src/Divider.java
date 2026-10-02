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
