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
