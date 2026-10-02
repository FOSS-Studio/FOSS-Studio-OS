package framework;
public class EditText extends View {
    private String text=""; private String hint=""; private int textColor=Paint.rgb(255,255,255);
    private int hintColor=Paint.rgb(120,120,120); private int borderColor=Paint.rgb(80,80,80);
    private float textSize=16; private boolean password=false;
    public EditText(){ super(); this.backgroundColor=Paint.rgb(35,35,40); }
    public EditText(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(35,35,40); }
    public void setText(String t)      { this.text=t; }
    public void setHint(String h)      { this.hint=h; }
    public void setTextColor(int c)    { this.textColor=c; }
    public void setHintColor(int c)    { this.hintColor=c; }
    public void setTextSize(float s)   { this.textSize=s; }
    public void setPassword(boolean p) { this.password=p; }
    public String getText()            { return text; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":        text=value; break;
            case "hint":        hint=value; break;
            case "textColor":   textColor=Paint.parseColor(value); break;
            case "hintColor":   hintColor=Paint.parseColor(value); break;
            case "textSize":    textSize=parseFloat(value,textSize); break;
            case "password":    password=parseBool(value); break;
            case "borderColor": borderColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        // fundo
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
        // borda
        Paint border=new Paint(); border.setColor(borderColor); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,8,8,border);
        // texto ou hint
        Paint tp=new Paint(); tp.setTextSize(textSize);
        String display = text.isEmpty() ? hint : (password ? "*".repeat(text.length()) : text);
        tp.setColor(text.isEmpty() ? hintColor : textColor);
        canvas.drawText(display, rx+10, ry+(int)(height/2f+textSize/3f), tp);
        // cursor
        if(!text.isEmpty()){ Paint cp=new Paint(); cp.setColor(Paint.rgb(100,180,255)); canvas.drawRect(rx+10+(int)(text.length()*textSize*0.55f),ry+8,2,height-16,cp); }
    }
}
