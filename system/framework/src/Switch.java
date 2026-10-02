package framework;
public class Switch extends View {
    private boolean on=false; private String text=""; private int textColor=Paint.rgb(220,220,220);
    private float textSize=15; private int onColor=Paint.rgb(80,140,255); private int offColor=Paint.rgb(80,80,80);
    private Runnable onChanged;
    public Switch(){ super(); }
    public Switch(int x,int y,String text){ super(x,y,240,32); this.text=text; }
    public void setOn(boolean o)         { this.on=o; }
    public boolean isOn()                { return on; }
    public void toggle()                 { on=!on; if(onChanged!=null) onChanged.run(); }
    public void setText(String t)        { this.text=t; }
    public void setOnColor(int c)        { this.onColor=c; }
    public void setOffColor(int c)       { this.offColor=c; }
    public void setOnChanged(Runnable r) { this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":      text=value; break;
            case "on":        on=parseBool(value); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "onColor":   onColor=Paint.parseColor(value); break;
            case "offColor":  offColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        int tw=44, th=24, ty=ry+(height-th)/2;
        // trilha
        Paint track=new Paint(); track.setColor(on?onColor:offColor);
        canvas.drawRoundRect(rx,ty,tw,th,th/2,th/2,track);
        // polegar
        Paint thumb=new Paint(); thumb.setColor(Paint.rgb(255,255,255));
        int tx2=on?(rx+tw-th+2):(rx+2);
        canvas.drawCircle(tx2+th/2-2, ty+th/2, th/2-3, thumb);
        // texto
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(text, rx+tw+10, ry+(int)(height/2f+textSize/3f), tp);
    }
}
