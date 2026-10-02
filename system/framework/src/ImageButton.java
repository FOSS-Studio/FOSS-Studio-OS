package framework;
public class ImageButton extends View {
    private String src=""; private int tint=0; private int borderColor=Paint.rgb(80,80,100);
    private Runnable onClick;
    public ImageButton(){ super(); this.backgroundColor=Paint.rgb(50,50,65); }
    public ImageButton(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(50,50,65); }
    public void setSrc(String s)       { this.src=s; }
    public void setTint(int c)         { this.tint=c; }
    public void setOnClick(Runnable r) { this.onClick=r; }
    public void click()                { if(onClick!=null)onClick.run(); }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "src":         src=value; break;
            case "tint":        tint=Paint.parseColor(value); break;
            case "borderColor": borderColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,10,10,bg);
        Paint border=new Paint(); border.setColor(borderColor); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,10,10,border);
        // ícone placeholder
        Paint ip=new Paint(); ip.setColor(Paint.rgb(160,160,180)); ip.setTextSize(Math.min(width,height)*0.5f);
        canvas.drawText(src.isEmpty()?"🖼":src.substring(0,1),rx+width/2-8,ry+(int)(height/2f+ip.getTextSize()/3f),ip);
    }
}
