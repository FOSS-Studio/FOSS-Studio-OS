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
