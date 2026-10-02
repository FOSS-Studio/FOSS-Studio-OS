package framework;
public class ToggleButton extends View {
    private boolean on=false; private String textOn="ON"; private String textOff="OFF";
    private int textColor=Paint.rgb(255,255,255); private float textSize=15;
    private int onColor=Paint.rgb(40,120,40); private int offColor=Paint.rgb(80,40,40);
    private Runnable onChanged;
    public ToggleButton(){ super(); }
    public ToggleButton(int x,int y,int w,int h){ super(x,y,w,h); }
    public void setOn(boolean o)         { this.on=o; }
    public boolean isOn()                { return on; }
    public void toggle()                 { on=!on; if(onChanged!=null)onChanged.run(); }
    public void setTextOn(String t)      { this.textOn=t; }
    public void setTextOff(String t)     { this.textOff=t; }
    public void setOnColor(int c)        { this.onColor=c; }
    public void setOffColor(int c)       { this.offColor=c; }
    public void setOnChanged(Runnable r) { this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "on":        on=parseBool(value); break;
            case "textOn":    textOn=value; break;
            case "textOff":   textOff=value; break;
            case "onColor":   onColor=Paint.parseColor(value); break;
            case "offColor":  offColor=Paint.parseColor(value); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(on?onColor:offColor); canvas.drawRoundRect(rx,ry,width,height,10,10,bg);
        Paint border=new Paint(); border.setColor(Paint.rgb(100,100,100)); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,10,10,border);
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        String txt=on?textOn:textOff; canvas.drawText(txt,rx+width/2-(int)(txt.length()*textSize*0.28f),ry+(int)(height/2f+textSize/3f),tp);
    }
}
