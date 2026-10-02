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
