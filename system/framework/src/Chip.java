package framework;
public class Chip extends View {
    private String text=""; private int textColor=Paint.rgb(220,220,220);
    private float textSize=13; private boolean selected=false;
    private int selectedColor=Paint.rgb(40,80,180); private int borderColor=Paint.rgb(80,80,100);
    private boolean closeable=false; private Runnable onClick;
    public Chip(){ super(); this.backgroundColor=Paint.rgb(45,45,58); }
    public Chip(int x,int y,String text){ super(x,y,(int)(text.length()*9+32),30); this.text=text; this.backgroundColor=Paint.rgb(45,45,58); }
    public void setText(String t)       { this.text=t; }
    public void setSelected(boolean s)  { this.selected=s; }
    public boolean isSelected()         { return selected; }
    public void setCloseable(boolean c) { this.closeable=c; }
    public void setOnClick(Runnable r)  { this.onClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":          text=value; break;
            case "selected":      selected=parseBool(value); break;
            case "textColor":     textColor=Paint.parseColor(value); break;
            case "selectedColor": selectedColor=Paint.parseColor(value); break;
            case "closeable":     closeable=parseBool(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(selected?selectedColor:backgroundColor); canvas.drawRoundRect(rx,ry,width,height,height/2,height/2,bg);
        Paint border=new Paint(); border.setColor(borderColor); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,height/2,height/2,border);
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(text,rx+12,ry+(int)(height/2f+textSize/3f),tp);
        if(closeable){ Paint cp=new Paint(); cp.setColor(Paint.rgb(160,160,160)); cp.setTextSize(12); canvas.drawText("✕",rx+width-18,ry+(int)(height/2f+4f),cp); }
    }
}
