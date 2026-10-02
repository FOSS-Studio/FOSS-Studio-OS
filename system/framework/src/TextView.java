package framework;
public class TextView extends View {
    private String text=""; private int textColor=Paint.rgb(255,255,255); private float textSize=16;
    private boolean bold=false; private String gravity="left";
    public TextView(){ super(); }
    public TextView(int x,int y,int w,int h,String text){ super(x,y,w,h); this.text=text; }
    public void setText(String t)    { this.text=t; }
    public void setTextColor(int c)  { this.textColor=c; }
    public void setTextSize(float s) { this.textSize=s; }
    public void setBold(boolean b)   { this.bold=b; }
    public void setGravity(String g) { this.gravity=g; }
    public String getText()          { return text; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":      text=value; break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            case "bold":      bold=parseBool(value); break;
            case "gravity":   gravity=value; break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        Paint p=new Paint(); p.setColor(textColor); p.setTextSize(textSize);
        int tx=x-wx, ty=y-wy+(int)textSize;
        canvas.drawText(text,tx,ty,p);
    }
}
