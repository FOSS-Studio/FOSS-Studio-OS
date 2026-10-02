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
