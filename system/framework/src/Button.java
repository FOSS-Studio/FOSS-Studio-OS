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
