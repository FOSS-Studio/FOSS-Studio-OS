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
